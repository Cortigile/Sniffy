"""Bus instrument (I2C / SPI) tools for the Sniffy MCP server.

This module does not import ``mcp`` so the schemas and the argument handling
can be tested with the standard library alone.  ``mcp_server`` turns
``BUS_TOOLS`` into ``Tool`` objects and routes calls through ``BUS_HANDLERS``.

Arguments are checked before anything is sent: unknown keys, non-integers,
out-of-range values and malformed hex are rejected rather than coerced.
Board commands return a tracked operation; ``wait_ms`` (bounded) polls it
until the board answers, otherwise the pending operation is returned with
its ``operation_id`` for ``sniffy_bus_get_operation``.
"""

from __future__ import annotations

import time
from typing import Any, Callable

from .client import bus_hex

DEFAULT_WAIT_MS = 2000
MAX_WAIT_MS = 30000
POLL_S = 0.05

_REQUIRED = object()
_HEX_PATTERN = r"^(\s*[0-9A-Fa-f]{2})*\s*$"


def _integer(description: str, minimum: int | None = None, maximum: int | None = None) -> dict:
    schema: dict[str, Any] = {"type": "integer", "description": description}
    if minimum is not None:
        schema["minimum"] = minimum
    if maximum is not None:
        schema["maximum"] = maximum
    return schema


def _hex(description: str) -> dict:
    return {"type": "string", "pattern": _HEX_PATTERN, "description": description}


_BUS = {"type": "string", "enum": ["i2c", "spi"], "description": "Bus: i2c or spi."}
_WAIT = _integer(
    f"Milliseconds to wait for the board's answer (default {DEFAULT_WAIT_MS}, 0 = return the "
    "pending operation immediately).",
    0, MAX_WAIT_MS,
)
_UNATTENDED = {
    "type": "boolean",
    "const": True,
    "description": "Must be true: the task keeps running on the board after this client "
                   "disconnects. Stop it with sniffy_bus_stop.",
}
_SPI_MODE = _integer("SPI mode 0-3 (CPOL/CPHA). Default 0.", 0, 3)
_BIT_ORDER = {"type": "string", "enum": ["msb", "lsb"], "description": "Bit order. Default msb."}
_ADDR = _integer("7-bit I2C address (for example 72 for 0x48).", 0, 0x7F)
_REG_SIZE = _integer("Register address width in bytes written before the data: 0 (none), 1 or 2.", 0, 2)
_REG = _integer("Register address (used when reg_size > 0).", 0, 0xFFFF)
_PERIOD = _integer("Period in milliseconds (see period_ms limits in sniffy_bus_get_capabilities).", 1)
_CS = _integer("Chip-select index (0 = CS0; see spi.cs in capabilities).", 0, 7)


def _schema(properties: dict | None = None, required: list[str] | None = None) -> dict:
    schema: dict[str, Any] = {
        "type": "object",
        "properties": properties or {},
        "additionalProperties": False,
    }
    if required:
        schema["required"] = required
    return schema


BUS_TOOLS: list[dict] = [
    {
        "name": "sniffy_bus_get_capabilities",
        "description": (
            "Bus instrument limits reported by the board: access state, I2C speeds and "
            "address range, SPI clock list (exact rates only), chip selects and which one "
            "the listener can observe, read/write/transfer maxima, period limits, pins, "
            "and which I2C/SPI mode pairs may run together. Call this first."
        ),
        "inputSchema": _schema(),
    },
    {
        "name": "sniffy_bus_get_status",
        "description": (
            "Bus sessions (mode, settings, owned pins, periodic tasks), FIFO counters "
            "(dropped, missed deadlines, overruns), live/pull state and history cursors."
        ),
        "inputSchema": _schema(),
    },
    {
        "name": "sniffy_bus_configure",
        "description": (
            "Start an I2C or SPI session as controller or listener. Opens the Bus "
            "instrument if needed and claims only that session's pins. I2C controller: "
            "speed_hz (default 100000), timeout_ms. SPI controller: sck_hz (required, "
            "an advertised rate), spi_mode, bit_order, cs_mask. SPI listener: spi_mode, "
            "bit_order, word_bits, cs_input (omit/null = no chip select), gap_us. I2C needs "
            "external pull-ups. Returns the tracked operation."
        ),
        "inputSchema": _schema({
            "bus": _BUS,
            "mode": {"type": "string", "enum": ["controller", "listener"]},
            "speed_hz": _integer("I2C controller bus speed in Hz (an advertised speed).", 1),
            "timeout_ms": _integer("I2C controller transaction timeout in ms.", 0, 0xFFFF),
            "spi_mode": _SPI_MODE,
            "bit_order": _BIT_ORDER,
            "sck_hz": _integer("SPI controller SCK in Hz; must be one of capabilities spi.sck_hz.", 1),
            "cs_mask": _integer("SPI controller chip selects to drive, bit n = CSn. Default 1 (CS0).", 1, 0xFF),
            "cs_input": {"type": ["integer", "null"], "minimum": 0, "maximum": 7,
                         "description": "SPI listener chip-select input to observe, or null for none."},
            "gap_us": _integer("SPI listener idle gap that ends a frame when there is no chip select.", 0),
            "word_bits": _integer("SPI listener bits per word (default 8).", 4, 16),
            "wait_ms": _WAIT,
        }, ["bus", "mode"]),
    },
    {
        "name": "sniffy_bus_listen",
        "description": (
            "Start a passive listener (sniffer) on i2c or spi; same options as "
            "sniffy_bus_configure in listener mode. The listener never drives the bus."
        ),
        "inputSchema": _schema({
            "bus": _BUS,
            "spi_mode": _SPI_MODE,
            "bit_order": _BIT_ORDER,
            "cs_input": {"type": ["integer", "null"], "minimum": 0, "maximum": 7,
                         "description": "SPI chip-select input to observe, or null for none."},
            "gap_us": _integer("SPI idle gap that ends a frame when there is no chip select.", 0),
            "word_bits": _integer("SPI listener bits per word (default 8).", 4, 16),
            "wait_ms": _WAIT,
        }, ["bus"]),
    },
    {
        "name": "sniffy_bus_stop",
        "description": (
            "Stop periodic tasks on a bus (all of them, or only the one for key = I2C "
            "address / SPI chip select) or stop capture. The session stays configured."
        ),
        "inputSchema": _schema({
            "bus": _BUS,
            "key": _integer("Optional I2C address or SPI chip select of a single task.", 0, 0xFE),
            "wait_ms": _WAIT,
        }, ["bus"]),
    },
    {
        "name": "sniffy_bus_release",
        "description": "End the session on a bus and free its pins for other instruments.",
        "inputSchema": _schema({"bus": _BUS, "wait_ms": _WAIT}, ["bus"]),
    },
    {
        "name": "sniffy_bus_i2c_scan",
        "description": "Probe all 7-bit addresses on the I2C controller; the result lists the ones that ACK.",
        "inputSchema": _schema({"wait_ms": _WAIT}),
    },
    {
        "name": "sniffy_bus_i2c_read",
        "description": "Read bytes from an I2C device, optionally after writing a 1- or 2-byte register address.",
        "inputSchema": _schema({
            "addr": _ADDR,
            "length": _integer("Bytes to read (up to capabilities i2c.read_max).", 1, 0xFFFF),
            "reg_size": _REG_SIZE,
            "reg": _REG,
            "wait_ms": _WAIT,
        }, ["addr", "length"]),
    },
    {
        "name": "sniffy_bus_i2c_write",
        "description": "Write bytes to an I2C device, optionally after a register address.",
        "inputSchema": _schema({
            "addr": _ADDR,
            "data_hex": _hex("Bytes to write as even-length hex, e.g. \"0a ff\" (no 0x prefix)."),
            "reg_size": _REG_SIZE,
            "reg": _REG,
            "wait_ms": _WAIT,
        }, ["addr", "data_hex"]),
    },
    {
        "name": "sniffy_bus_i2c_periodic",
        "description": (
            "Schedule a repeating I2C read on the board. It keeps running after this "
            "client disconnects, so acknowledge_unattended must be true. Results arrive "
            "as records (sniffy_bus_get_records)."
        ),
        "inputSchema": _schema({
            "addr": _ADDR,
            "length": _integer("Bytes to read each period.", 1, 0xFFFF),
            "period_ms": _PERIOD,
            "reg_size": _REG_SIZE,
            "reg": _REG,
            "acknowledge_unattended": _UNATTENDED,
            "wait_ms": _WAIT,
        }, ["addr", "length", "period_ms", "acknowledge_unattended"]),
    },
    {
        "name": "sniffy_bus_spi_transfer",
        "description": "Full-duplex SPI transfer on one chip select; the result holds the received bytes.",
        "inputSchema": _schema({
            "cs": _CS,
            "tx_hex": _hex("Bytes to send as even-length hex; as many bytes are received."),
            "wait_ms": _WAIT,
        }, ["cs", "tx_hex"]),
    },
    {
        "name": "sniffy_bus_spi_periodic",
        "description": (
            "Schedule a repeating SPI transfer on the board. It keeps running after this "
            "client disconnects, so acknowledge_unattended must be true."
        ),
        "inputSchema": _schema({
            "cs": _CS,
            "period_ms": _PERIOD,
            "tx_hex": _hex("Bytes to send each period as even-length hex."),
            "acknowledge_unattended": _UNATTENDED,
            "wait_ms": _WAIT,
        }, ["cs", "period_ms", "tx_hex", "acknowledge_unattended"]),
    },
    {
        "name": "sniffy_bus_spi_resync",
        "description": "Re-align a no-chip-select SPI listener to the next idle gap.",
        "inputSchema": _schema({"wait_ms": _WAIT}),
    },
    {
        "name": "sniffy_bus_set_live",
        "description": (
            "Turn automatic record pulling on or off. This is the same switch as the "
            "window's Live/Pause; records stay queued on the board while paused."
        ),
        "inputSchema": _schema({"live": {"type": "boolean"}}, ["live"]),
    },
    {
        "name": "sniffy_bus_next",
        "description": "Pull one more record batch from the board through the shared limiter (manual Next).",
        "inputSchema": _schema({"bus": _BUS}),
    },
    {
        "name": "sniffy_bus_get_records",
        "description": (
            "Read the shared host history of captured and controller records, oldest "
            "first, without consuming them. Pass next_cursor back as after_cursor to "
            "continue. evicted/stale flag rows lost to the history limit or a restart."
        ),
        "inputSchema": _schema({
            "after_cursor": _integer("Return rows with a larger cursor (0 = from the oldest kept).", 0),
            "limit": _integer("Maximum rows (default 100).", 1, 1000),
            "bus": _BUS,
            "host_epoch": _integer("host_epoch from an earlier page; a mismatch sets stale.", 0),
        }),
    },
    {
        "name": "sniffy_bus_clear",
        "description": (
            "target=view empties the shared host history (window included; board records "
            "are kept). target=device discards records still queued on the board for one bus."
        ),
        "inputSchema": _schema({
            "target": {"type": "string", "enum": ["view", "device"]},
            "bus": _BUS,
            "wait_ms": _WAIT,
        }, ["target"]),
    },
    {
        "name": "sniffy_bus_get_operation",
        "description": "State of a tracked Bus operation: pending, succeeded (with result) or failed (with error).",
        "inputSchema": _schema({"operation_id": _integer("operation_id from an earlier Bus tool.", 1)}, ["operation_id"]),
    },
]


class _Args:
    """Strict reader for one tool call's arguments."""

    def __init__(self, arguments: dict | None, tool: str):
        self._args = dict(arguments or {})
        allowed = set(_PROPERTIES[tool])
        unknown = sorted(set(self._args) - allowed)
        if unknown:
            raise ValueError(
                f"Unknown argument(s) {', '.join(unknown)}; accepted: {', '.join(sorted(allowed)) or 'none'}"
            )

    def integer(self, key: str, minimum: int, maximum: int | None = None, default: Any = _REQUIRED) -> Any:
        if key not in self._args or self._args[key] is None and default is not _REQUIRED:
            if default is _REQUIRED:
                raise ValueError(f"Missing integer argument '{key}'")
            return default
        value = self._args[key]
        if isinstance(value, bool) or not isinstance(value, (int, float)) or value != int(value):
            raise ValueError(f"'{key}' must be an integer")
        value = int(value)
        if value < minimum or (maximum is not None and value > maximum):
            limit = f"{minimum}..{maximum}" if maximum is not None else f">= {minimum}"
            raise ValueError(f"'{key}' must be {limit}")
        return value

    def choice(self, key: str, options: tuple[str, ...], default: Any = _REQUIRED) -> Any:
        if key not in self._args:
            if default is _REQUIRED:
                raise ValueError(f"Missing argument '{key}' ({' | '.join(options)})")
            return default
        value = self._args[key]
        if value not in options:
            raise ValueError(f"'{key}' must be one of: {', '.join(options)}")
        return value

    def boolean(self, key: str) -> bool:
        value = self._args.get(key)
        if not isinstance(value, bool):
            raise ValueError(f"'{key}' must be true or false")
        return value

    def hex(self, key: str) -> str:
        if key not in self._args:
            raise ValueError(f"Missing hex argument '{key}'")
        return bus_hex(self._args[key], key)

    def has(self, key: str) -> bool:
        return key in self._args

    def raw(self, key: str) -> Any:
        return self._args.get(key)


_PROPERTIES = {tool["name"]: tool["inputSchema"]["properties"] for tool in BUS_TOOLS}
_BUSES = ("i2c", "spi")


def _wait_ms(args: _Args) -> int:
    return args.integer("wait_ms", 0, MAX_WAIT_MS, DEFAULT_WAIT_MS)


def _settle(client: Any, op: dict, wait_ms: int) -> dict:
    """Poll a pending operation for at most ``wait_ms``; never raises on timeout."""
    if wait_ms <= 0 or op.get("state") != "pending" or "operation_id" not in op:
        return op
    extras = {k: op[k] for k in ("opened_instrument", "continues_without_client") if k in op}
    deadline = time.monotonic() + wait_ms / 1000.0
    while True:
        time.sleep(POLL_S)
        latest = client.bus_get_operation(op["operation_id"])
        latest.update(extras)
        if latest.get("state") != "pending":
            return latest
        if time.monotonic() >= deadline:
            latest["note"] = (
                f"Still pending after {wait_ms} ms; poll sniffy_bus_get_operation "
                f"with operation_id {op['operation_id']}."
            )
            return latest


def _session_options(args: _Args, listener_only: bool) -> dict:
    options: dict[str, Any] = {}
    for key in ("speed_hz", "sck_hz", "gap_us"):
        if args.has(key):
            options[key] = args.integer(key, 0 if key == "gap_us" else 1)
    if args.has("timeout_ms"):
        options["timeout_ms"] = args.integer("timeout_ms", 0, 0xFFFF)
    if args.has("spi_mode"):
        options["spi_mode"] = args.integer("spi_mode", 0, 3)
    if args.has("word_bits"):
        if args.raw("bus") != "spi" or (not listener_only and args.raw("mode") != "listener"):
            raise ValueError("word_bits is only valid for an SPI listener")
        options["word_bits"] = args.integer("word_bits", 4, 16)
    if args.has("bit_order"):
        options["bit_order"] = args.choice("bit_order", ("msb", "lsb"))
    if args.has("cs_mask") and not listener_only:
        options["cs_mask"] = args.integer("cs_mask", 1, 0xFF)
    if args.raw("cs_input") is not None:
        options["cs_input"] = args.integer("cs_input", 0, 7)
    return options


def _configure(client: Any, arguments: dict) -> dict:
    args = _Args(arguments, "sniffy_bus_configure")
    bus = args.choice("bus", _BUSES)
    mode = args.choice("mode", ("controller", "listener"))
    options = _session_options(args, listener_only=False)
    wait_ms = _wait_ms(args)
    return _settle(client, client.bus_configure(bus, mode, **options), wait_ms)


def _listen(client: Any, arguments: dict) -> dict:
    args = _Args(arguments, "sniffy_bus_listen")
    bus = args.choice("bus", _BUSES)
    options = _session_options(args, listener_only=True)
    wait_ms = _wait_ms(args)
    return _settle(client, client.bus_listen(bus, **options), wait_ms)


def _stop(client: Any, arguments: dict) -> dict:
    args = _Args(arguments, "sniffy_bus_stop")
    bus = args.choice("bus", _BUSES)
    key = args.integer("key", 0, 0xFE, None)
    wait_ms = _wait_ms(args)
    return _settle(client, client.bus_stop(bus, key), wait_ms)


def _release(client: Any, arguments: dict) -> dict:
    args = _Args(arguments, "sniffy_bus_release")
    bus = args.choice("bus", _BUSES)
    wait_ms = _wait_ms(args)
    return _settle(client, client.bus_release(bus), wait_ms)


def _i2c_scan(client: Any, arguments: dict) -> dict:
    args = _Args(arguments, "sniffy_bus_i2c_scan")
    wait_ms = _wait_ms(args)
    return _settle(client, client.bus_i2c_scan(), wait_ms)


def _register(args: _Args) -> dict:
    return {"reg_size": args.integer("reg_size", 0, 2, 0), "reg": args.integer("reg", 0, 0xFFFF, 0)}


def _i2c_read(client: Any, arguments: dict) -> dict:
    args = _Args(arguments, "sniffy_bus_i2c_read")
    addr = args.integer("addr", 0, 0x7F)
    length = args.integer("length", 1, 0xFFFF)
    register = _register(args)
    wait_ms = _wait_ms(args)
    return _settle(client, client.bus_i2c_read(addr, length, **register), wait_ms)


def _i2c_write(client: Any, arguments: dict) -> dict:
    args = _Args(arguments, "sniffy_bus_i2c_write")
    addr = args.integer("addr", 0, 0x7F)
    data = args.hex("data_hex")
    register = _register(args)
    wait_ms = _wait_ms(args)
    return _settle(client, client.bus_i2c_write(addr, data, **register), wait_ms)


def _unattended(args: _Args) -> bool:
    if args.raw("acknowledge_unattended") is not True:
        raise ValueError(
            "Periodic Bus tasks keep running on the board after this client disconnects; "
            "set acknowledge_unattended to true and stop them with sniffy_bus_stop"
        )
    return True


def _i2c_periodic(client: Any, arguments: dict) -> dict:
    args = _Args(arguments, "sniffy_bus_i2c_periodic")
    addr = args.integer("addr", 0, 0x7F)
    length = args.integer("length", 1, 0xFFFF)
    period = args.integer("period_ms", 1, 0xFFFFFFFF)
    register = _register(args)
    acknowledged = _unattended(args)
    wait_ms = _wait_ms(args)
    op = client.bus_i2c_periodic(addr, length, period, acknowledge_unattended=acknowledged, **register)
    return _settle(client, op, wait_ms)


def _spi_transfer(client: Any, arguments: dict) -> dict:
    args = _Args(arguments, "sniffy_bus_spi_transfer")
    cs = args.integer("cs", 0, 7)
    tx = args.hex("tx_hex")
    wait_ms = _wait_ms(args)
    return _settle(client, client.bus_spi_transfer(cs, tx), wait_ms)


def _spi_periodic(client: Any, arguments: dict) -> dict:
    args = _Args(arguments, "sniffy_bus_spi_periodic")
    cs = args.integer("cs", 0, 7)
    period = args.integer("period_ms", 1, 0xFFFFFFFF)
    tx = args.hex("tx_hex")
    acknowledged = _unattended(args)
    wait_ms = _wait_ms(args)
    return _settle(client, client.bus_spi_periodic(cs, period, tx, acknowledge_unattended=acknowledged), wait_ms)


def _spi_resync(client: Any, arguments: dict) -> dict:
    args = _Args(arguments, "sniffy_bus_spi_resync")
    wait_ms = _wait_ms(args)
    return _settle(client, client.bus_spi_resync(), wait_ms)


def _set_live(client: Any, arguments: dict) -> dict:
    args = _Args(arguments, "sniffy_bus_set_live")
    return client.bus_set_live(args.boolean("live"))


def _next(client: Any, arguments: dict) -> dict:
    args = _Args(arguments, "sniffy_bus_next")
    return client.bus_next(args.choice("bus", _BUSES, None))


def _get_records(client: Any, arguments: dict) -> dict:
    args = _Args(arguments, "sniffy_bus_get_records")
    return client.bus_get_records(
        after_cursor=args.integer("after_cursor", 0, None, 0),
        limit=args.integer("limit", 1, 1000, 100),
        bus=args.choice("bus", _BUSES, None),
        host_epoch=args.integer("host_epoch", 0, 0xFFFFFFFF, None),
    )


def _clear(client: Any, arguments: dict) -> dict:
    args = _Args(arguments, "sniffy_bus_clear")
    target = args.choice("target", ("view", "device"))
    bus = args.choice("bus", _BUSES, None)
    if target == "device" and bus is None:
        raise ValueError("target 'device' needs bus (i2c or spi)")
    if target == "view" and bus is not None:
        raise ValueError("target 'view' clears the shared history of both buses; omit bus")
    wait_ms = _wait_ms(args)
    result = client.bus_clear(target, bus)
    return _settle(client, result, wait_ms) if target == "device" else result


def _get_operation(client: Any, arguments: dict) -> dict:
    args = _Args(arguments, "sniffy_bus_get_operation")
    return client.bus_get_operation(args.integer("operation_id", 1))


def _no_args(tool: str, call: Callable[[Any], dict]) -> Callable[[Any, dict], dict]:
    def handler(client: Any, arguments: dict) -> dict:
        _Args(arguments, tool)
        return call(client)
    return handler


BUS_HANDLERS: dict[str, Callable[[Any, dict], dict]] = {
    "sniffy_bus_get_capabilities": _no_args("sniffy_bus_get_capabilities", lambda c: c.bus_get_capabilities()),
    "sniffy_bus_get_status": _no_args("sniffy_bus_get_status", lambda c: c.bus_get_status()),
    "sniffy_bus_configure": _configure,
    "sniffy_bus_listen": _listen,
    "sniffy_bus_stop": _stop,
    "sniffy_bus_release": _release,
    "sniffy_bus_i2c_scan": _i2c_scan,
    "sniffy_bus_i2c_read": _i2c_read,
    "sniffy_bus_i2c_write": _i2c_write,
    "sniffy_bus_i2c_periodic": _i2c_periodic,
    "sniffy_bus_spi_transfer": _spi_transfer,
    "sniffy_bus_spi_periodic": _spi_periodic,
    "sniffy_bus_spi_resync": _spi_resync,
    "sniffy_bus_set_live": _set_live,
    "sniffy_bus_next": _next,
    "sniffy_bus_get_records": _get_records,
    "sniffy_bus_clear": _clear,
    "sniffy_bus_get_operation": _get_operation,
}


def require_bus_api(bridge: dict) -> None:
    """Desktop apps older than the Bus instrument lack ``bus_*``; say so instead of "Unknown method"."""
    methods = bridge.get("supported_methods")
    if isinstance(methods, list) and "bus_get_status" not in methods:
        raise RuntimeError(
            f"This Sniffy desktop app (version {bridge.get('app_version', 'unknown')}) has no Bus "
            "instrument API. Update the desktop application to use the sniffy_bus_* tools."
        )
