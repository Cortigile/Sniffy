"""Bus client and MCP tool tests with a scripted fake bridge (no app or board needed).

Run from packages/sniffy_mcp:  python -m unittest discover -s tests -v
"""

from __future__ import annotations

import asyncio
import importlib
import json
import sys
import unittest
from types import ModuleType
from unittest import mock

from sniffy_mcp import SniffyClient, SniffyRpcError
from sniffy_mcp import __main__ as cli
from sniffy_mcp import bus_tools
from sniffy_mcp.bus_tools import BUS_HANDLERS, BUS_TOOLS
from sniffy_mcp.client import bus_hex


class ScriptedClient(SniffyClient):
    """Records every JSON-RPC call and answers from a per-method script."""

    def __init__(self, script: dict | None = None):
        super().__init__()
        self.calls: list[tuple[str, dict]] = []
        self.script = script or {}

    def _call(self, method: str, params: dict | None = None) -> dict:
        self.calls.append((method, dict(params or {})))
        answer = self.script.get(method, {})
        if isinstance(answer, list):
            answer = answer.pop(0) if len(answer) > 1 else answer[0]
        if isinstance(answer, Exception):
            raise answer
        return dict(answer)

    def methods(self) -> list[str]:
        return [method for method, _ in self.calls]


def pending(op_id: int = 7, **extra) -> dict:
    return {"operation_id": op_id, "state": "pending", **extra}


class HexTests(unittest.TestCase):
    def test_accepts_bytes_and_spaced_hex(self):
        self.assertEqual(bus_hex(b"\x0a\xff"), "0aff")
        self.assertEqual(bus_hex("0A ff\n12"), "0aff12")
        self.assertEqual(bus_hex(""), "")

    def test_rejects_instead_of_guessing(self):
        for bad in ("abc", "0x01", "zz", "1g", 5):
            with self.subTest(bad=bad), self.assertRaises(ValueError):
                bus_hex(bad)


class RpcErrorTests(unittest.TestCase):
    def test_bridge_error_keeps_message_and_exposes_typed_name(self):
        client = SniffyClient()
        reply = {"jsonrpc": "2.0", "id": 1,
                 "error": {"code": -32005, "message": "I2C is busy", "data": {"name": "BUSY"}}}
        with mock.patch.object(client, "_send"), \
                mock.patch.object(client, "_recv", return_value=json.dumps(reply).encode()):
            with self.assertRaises(SniffyRpcError) as caught:
                client.bus_i2c_scan()
        error = caught.exception
        self.assertIsInstance(error, RuntimeError)
        self.assertEqual(str(error), "RPC error -32005: I2C is busy")
        self.assertEqual((error.code, error.name), (-32005, "BUSY"))

    def test_untyped_errors_still_work(self):
        error = SniffyRpcError(-32002, "Not connected")
        self.assertIsNone(error.name)
        self.assertEqual(str(error), "RPC error -32002: Not connected")


class ClientTests(unittest.TestCase):
    def test_wait_polls_until_the_board_answers(self):
        done = {"operation_id": 7, "state": "succeeded", "result": {"data_hex": "1234"}}
        client = ScriptedClient({"bus_i2c_read": pending(), "bus_get_operation": [pending(), done]})
        with mock.patch("sniffy_mcp.client.time.sleep"):
            op = client.bus_i2c_read(0x48, 2, reg_size=1, reg=0x0F, wait=True)
        self.assertEqual(op["state"], "succeeded")
        self.assertEqual(client.calls[0], ("bus_i2c_read", {"addr": 0x48, "length": 2, "reg_size": 1, "reg": 0x0F}))
        self.assertEqual(client.methods().count("bus_get_operation"), 2)

    def test_wait_timeout_raises(self):
        client = ScriptedClient({"bus_get_operation": pending()})
        with mock.patch("sniffy_mcp.client.time.sleep"), \
                mock.patch("sniffy_mcp.client.time.monotonic", side_effect=[0.0, 0.0, 10.0]):
            with self.assertRaises(TimeoutError):
                client.bus_wait_operation(7, timeout=1.0)

    def test_periodic_needs_acknowledgement_before_sending(self):
        client = ScriptedClient()
        with self.assertRaises(ValueError):
            client.bus_i2c_periodic(0x48, 2, 100, acknowledge_unattended=False)
        with self.assertRaises(ValueError):
            client.bus_spi_periodic(0, 100, "00", acknowledge_unattended=False)
        self.assertEqual(client.calls, [])

    def test_bad_hex_is_never_sent(self):
        client = ScriptedClient()
        with self.assertRaises(ValueError):
            client.bus_spi_transfer(0, "abc")
        self.assertEqual(client.calls, [])

    def test_view_clear_is_not_tracked_but_device_clear_is(self):
        client = ScriptedClient({"bus_clear": pending(), "bus_get_operation": {"operation_id": 7, "state": "succeeded"}})
        with mock.patch("sniffy_mcp.client.time.sleep"):
            client.bus_clear("view")
            client.bus_clear("device", "spi", wait=True)
        self.assertEqual(client.calls[0], ("bus_clear", {"target": "view"}))
        self.assertEqual(client.calls[1], ("bus_clear", {"target": "device", "bus": "spi"}))
        self.assertEqual(client.methods()[2:], ["bus_get_operation"])

    def test_cli_keeps_numeric_looking_hex_payloads(self):
        client = ScriptedClient({"bus_i2c_write": pending()})
        client.connect = lambda: None
        client.assert_bridge_compatibility = lambda: None
        client.close = lambda: None
        with mock.patch("sniffy_mcp.client.SniffyClient", return_value=client), \
                mock.patch("builtins.print"):
            cli._cli_call(["bus_i2c_write", "80", "data=0012", "reg_size=1", "reg=16"])
        self.assertEqual(client.calls, [("bus_i2c_write", {"addr": 80, "reg_size": 1, "reg": 16, "data_hex": "0012"})])


class McpToolTests(unittest.TestCase):
    def call(self, client, tool, arguments):
        return BUS_HANDLERS[tool](client, arguments)

    def test_every_tool_has_a_strict_schema_and_handler(self):
        names = [tool["name"] for tool in BUS_TOOLS]
        self.assertEqual(sorted(names), sorted(BUS_HANDLERS))
        for tool in BUS_TOOLS:
            self.assertFalse(tool["inputSchema"]["additionalProperties"], tool["name"])
            for required in tool["inputSchema"].get("required", []):
                self.assertIn(required, tool["inputSchema"]["properties"], tool["name"])

    def test_malformed_arguments_are_rejected_before_any_call(self):
        cases = [
            ("sniffy_bus_configure", {"bus": "i2c", "mode": "controller", "speed_hz": 100000.5}),
            ("sniffy_bus_configure", {"bus": "i2c", "mode": "controller", "speed": 100000}),
            ("sniffy_bus_configure", {"bus": "uart", "mode": "controller"}),
            ("sniffy_bus_i2c_read", {"addr": True, "length": 1}),
            ("sniffy_bus_i2c_read", {"addr": 0x80, "length": 1}),
            ("sniffy_bus_i2c_write", {"addr": 0x50, "data_hex": "0x01"}),
            ("sniffy_bus_spi_transfer", {"cs": 0, "tx_hex": "abc"}),
            ("sniffy_bus_i2c_periodic", {"addr": 0x48, "length": 2, "period_ms": 100}),
            ("sniffy_bus_spi_periodic", {"cs": 0, "period_ms": 100, "tx_hex": "00", "acknowledge_unattended": "yes"}),
            ("sniffy_bus_get_records", {"limit": 1001}),
            ("sniffy_bus_clear", {"target": "device"}),
            ("sniffy_bus_clear", {"target": "view", "bus": "i2c"}),
            ("sniffy_bus_i2c_scan", {"wait_ms": 60000}),
            ("sniffy_bus_listen", {"bus": "spi", "word_bits": 17}),
            ("sniffy_bus_listen", {"bus": "i2c", "word_bits": 8}),
            ("sniffy_bus_configure", {"bus": "spi", "mode": "controller", "word_bits": 12}),
        ]
        for tool, arguments in cases:
            client = ScriptedClient()
            with self.subTest(tool=tool, arguments=arguments):
                with self.assertRaises(ValueError):
                    self.call(client, tool, arguments)
                self.assertEqual(client.calls, [])

    def test_configure_passes_only_given_options(self):
        client = ScriptedClient({"bus_configure": {"operation_id": 3, "state": "succeeded"}})
        self.call(client, "sniffy_bus_configure",
                  {"bus": "spi", "mode": "controller", "sck_hz": 1312500, "spi_mode": 3, "bit_order": "lsb"})
        self.assertEqual(client.calls, [("bus_configure", {
            "bus": "spi", "mode": "controller", "sck_hz": 1312500, "spi_mode": 3, "bit_order": "lsb"})])

    def test_listener_null_cs_input_means_no_chip_select(self):
        client = ScriptedClient({"bus_listen": {"operation_id": 4, "state": "succeeded"}})
        self.call(client, "sniffy_bus_listen", {"bus": "spi", "cs_input": None, "gap_us": 500, "word_bits": 12})
        self.assertEqual(client.calls, [("bus_listen", {"bus": "spi", "gap_us": 500, "word_bits": 12})])

    def test_configure_passes_spi_word_width(self):
        client = ScriptedClient({"bus_configure": {"operation_id": 3, "state": "succeeded"}})
        params = {"bus": "spi", "mode": "listener", "word_bits": 16, "cs_input": 0}
        self.call(client, "sniffy_bus_configure", params)
        self.assertEqual(client.calls, [("bus_configure", params)])

    def test_wait_is_bounded_and_returns_the_pending_operation(self):
        client = ScriptedClient({"bus_i2c_scan": pending(9), "bus_get_operation": pending(9)})
        clock = iter([0.0, 0.01, 0.02, 0.5])
        with mock.patch.object(bus_tools.time, "sleep"), \
                mock.patch.object(bus_tools.time, "monotonic", side_effect=lambda: next(clock)):
            op = self.call(client, "sniffy_bus_i2c_scan", {"wait_ms": 100})
        self.assertEqual(op["state"], "pending")
        self.assertIn("sniffy_bus_get_operation", op["note"])

    def test_zero_wait_returns_immediately(self):
        client = ScriptedClient({"bus_i2c_scan": pending(9)})
        op = self.call(client, "sniffy_bus_i2c_scan", {"wait_ms": 0})
        self.assertEqual(op["state"], "pending")
        self.assertEqual(client.methods(), ["bus_i2c_scan"])

    def test_failed_operation_is_returned_not_raised(self):
        failed = {"operation_id": 5, "state": "failed", "error": {"name": "NACK_ADDR"}}
        client = ScriptedClient({"bus_i2c_write": pending(5), "bus_get_operation": failed})
        with mock.patch.object(bus_tools.time, "sleep"):
            op = self.call(client, "sniffy_bus_i2c_write", {"addr": 0x50, "data_hex": "aa55"})
        self.assertEqual(op["error"]["name"], "NACK_ADDR")
        self.assertEqual(client.calls[0][1]["data_hex"], "aa55")

    def test_periodic_marks_unattended_and_sends_intent(self):
        client = ScriptedClient({"bus_spi_periodic": {"operation_id": 6, "state": "pending",
                                                      "continues_without_client": True},
                                 "bus_get_operation": {"operation_id": 6, "state": "succeeded"}})
        with mock.patch.object(bus_tools.time, "sleep"):
            op = self.call(client, "sniffy_bus_spi_periodic",
                           {"cs": 0, "period_ms": 50, "tx_hex": "9f 00", "acknowledge_unattended": True})
        self.assertTrue(op["continues_without_client"])
        self.assertEqual(client.calls[0], ("bus_spi_periodic", {
            "cs": 0, "period_ms": 50, "tx_hex": "9f00", "acknowledge_unattended": True}))

    def test_records_are_paged_by_cursor(self):
        client = ScriptedClient({"bus_get_records": {"rows": [], "next_cursor": 40, "more": False}})
        page = self.call(client, "sniffy_bus_get_records", {"after_cursor": 39, "limit": 500, "bus": "i2c"})
        self.assertEqual(page["next_cursor"], 40)
        self.assertEqual(client.calls, [("bus_get_records", {"after_cursor": 39, "limit": 500, "bus": "i2c"})])


def _stub_mcp_modules() -> dict:
    """Just enough of the optional ``mcp`` package to import ``mcp_server``."""
    class Server:
        def __init__(self, name):
            self.name = name

        def list_tools(self):
            return lambda fn: fn

        def call_tool(self):
            return lambda fn: fn

    class Item:
        def __init__(self, **fields):
            self.__dict__.update(fields)

    package, server, stdio, types = (ModuleType(n) for n in ("mcp", "mcp.server", "mcp.server.stdio", "mcp.types"))
    server.Server = Server
    stdio.stdio_server = None
    types.Tool = types.TextContent = Item
    return {"mcp": package, "mcp.server": server, "mcp.server.stdio": stdio, "mcp.types": types}


class McpServerWiringTests(unittest.TestCase):
    def setUp(self):
        modules = mock.patch.dict(sys.modules, _stub_mcp_modules())
        modules.start()
        self.addCleanup(modules.stop)
        sys.modules.pop("sniffy_mcp.mcp_server", None)
        self.server = importlib.import_module("sniffy_mcp.mcp_server")

    def run_tool(self, client, bridge, name, arguments):
        self.server._client, self.server._bridge_info = client, bridge
        return asyncio.run(self.server.call_tool(name, arguments))[0].text

    def test_bus_tools_are_listed_and_dispatched(self):
        listed = {tool.name for tool in asyncio.run(self.server.list_tools())}
        self.assertTrue(set(BUS_HANDLERS) <= listed)
        client = ScriptedClient({"bus_i2c_scan": pending(3)})
        text = self.run_tool(client, {"supported_methods": ["bus_get_status"]}, "sniffy_bus_i2c_scan", {"wait_ms": 0})
        self.assertEqual(json.loads(text)["operation_id"], 3)

    def test_errors_carry_the_bridge_error_name(self):
        client = ScriptedClient({"bus_i2c_scan": SniffyRpcError(-32005, "I2C is busy", {"name": "BUSY"})})
        text = self.run_tool(client, {"supported_methods": ["bus_get_status"]}, "sniffy_bus_i2c_scan", {"wait_ms": 0})
        self.assertEqual(text, "Error: RPC error -32005: I2C is busy [BUSY]")

    def test_older_app_is_told_to_update_before_any_bus_call(self):
        client = ScriptedClient()
        text = self.run_tool(client, {"supported_methods": ["ping"]}, "sniffy_bus_get_status", {})
        self.assertIn("no Bus instrument API", text)
        self.assertEqual(client.calls, [])


if __name__ == "__main__":
    unittest.main()
