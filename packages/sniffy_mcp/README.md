# sniffy-mcp

Python client & MCP server for the Sniffy Agent Bridge.

## Quick Start

Zero setup. Just pass the AGENT_INSTRUCTIONS.md file as context to the agent (or register the MCP server in your MCP config).

## Install

Stable website entry points:

- Release page: `https://sniffylab.com/scripts/sniffy_mcp_latest.php`
- Wheel asset: `https://sniffylab.com/scripts/sniffy_mcp_latest.php?format=wheel`
- Source archive: `https://sniffylab.com/scripts/sniffy_mcp_latest.php?format=sdist`
- JSON metadata: `https://sniffylab.com/scripts/sniffy_mcp_latest.php?format=json`

Install the published MCP package directly from the stable wheel URL:

```bash
pip install "sniffy-mcp[mcp] @ https://sniffylab.com/scripts/sniffy_mcp_latest.php?format=wheel"
```

```powershell
$meta = Invoke-RestMethod https://sniffylab.com/scripts/sniffy_mcp_latest.php?format=json
pip install "sniffy-mcp[mcp] @ $($meta.wheel_url)"
```

For local development or source checkouts:

```bash
cd packages/sniffy_mcp

pip install -e .             # client only (zero dependencies)
pip install -e ".[mcp]"      # with MCP server (needs 'mcp' package)
```

## Compatibility

`sniffy-mcp` now requires AgentBridge compatibility metadata from the desktop
app. On first connection it checks the app's `bridge_api_version` and fails
early with a clear error if the installed desktop app is too old or does not
expose bridge metadata yet.

## Release Flow

- App release (`desktop-v*`) checks whether anything under `packages/sniffy_mcp/`
    changed since the last `mcp-v*` release.
- If nothing changed, the app release skips MCP packaging entirely.
- If MCP changed, the app release builds MCP, publishes a new standalone
    `mcp-v*` release.
- For routine MCP changes, the workflows automatically choose the next
    available MCP patch version from the existing `mcp-v*` tags, so a manual
    version-file edit is not required before releasing.
- Standalone MCP publishing is still supported via `.github/workflows/publish-mcp.yml`
    for MCP-only fixes between desktop app releases.
- The website keeps the stable MCP latest endpoint and also exposes dedicated
    JSON catalog and download endpoints for the custom desktop/MCP dropdown UI.

This keeps MCP independently releasable while the client-side compatibility
check guards older desktop app versions at runtime.

## Usage — Quick CLI

> **Important**: Run from the `packages/sniffy_mcp/` directory,
> which now contains the standard `sniffy_mcp/` Python package subfolder.

Call any `SniffyClient` method from the command line (no MCP package needed):

```bash
cd packages/sniffy_mcp

# ── Core / Status ──────────────────────────────────────────────
python -m sniffy_mcp call ping
python -m sniffy_mcp call get_status
python -m sniffy_mcp call get_system_config

# ── Device Management ─────────────────────────────────────────
python -m sniffy_mcp call scan_devices
python -m sniffy_mcp call list_devices
python -m sniffy_mcp call connect_device 0                  # by index
python -m sniffy_mcp call connect_device "F303RE"           # by name substring
python -m sniffy_mcp call disconnect_device

# ── Module Lifecycle ──────────────────────────────────────────
python -m sniffy_mcp call list_modules
python -m sniffy_mcp call module_start "Sync PWM"
python -m sniffy_mcp call module_stop "Sync PWM"
python -m sniffy_mcp call module_run "Sync PWM"             # start signal generation
python -m sniffy_mcp call module_halt "Sync PWM"            # stop signal, keep module open
python -m sniffy_mcp call get_module_state "Sync PWM"
python -m sniffy_mcp call module_get_config "Sync PWM"

# ── Raw Commands ──────────────────────────────────────────────
python -m sniffy_mcp call write_command "OSCP:TRIG:AUTO"
python -m sniffy_mcp call write_command_int OSCP TRIG 1

# ── Oscilloscope — Configuration ─────────────────────────────
python -m sniffy_mcp call scope_set_timebase Oscilloscope 0.001
python -m sniffy_mcp call scope_set_sampling_freq Oscilloscope 1000000
python -m sniffy_mcp call scope_set_data_length Oscilloscope 4096
python -m sniffy_mcp call scope_set_channels Oscilloscope 3           # bitmask: CH1+CH2
python -m sniffy_mcp call scope_set_resolution Oscilloscope 12        # 8 or 12 bits
python -m sniffy_mcp call scope_set_pretrigger Oscilloscope 50        # percent
python -m sniffy_mcp call scope_set_trigger_mode Oscilloscope auto    # auto|normal|single|stop
python -m sniffy_mcp call scope_set_trigger_edge Oscilloscope rising  # rising|falling
python -m sniffy_mcp call scope_set_trigger_channel Oscilloscope 0
python -m sniffy_mcp call scope_set_trigger_level Oscilloscope 50     # percent

# ── Oscilloscope — Data & Measurements ───────────────────────
python -m sniffy_mcp call scope_read_data
python -m sniffy_mcp call scope_read_data_compact
python -m sniffy_mcp call scope_add_measurement Oscilloscope frequency 0
python -m sniffy_mcp call scope_add_measurement Oscilloscope phase 0 channel_b=1
python -m sniffy_mcp call scope_get_measurements Oscilloscope
python -m sniffy_mcp call scope_clear_measurements Oscilloscope

# ── Oscilloscope — Display Widgets ───────────────────────────
python -m sniffy_mcp call list_displays Oscilloscope
python -m sniffy_mcp call display_save_history Oscilloscope "Frequency"
python -m sniffy_mcp call display_clear_history Oscilloscope "Frequency"
python -m sniffy_mcp call display_set_history_size Oscilloscope "Frequency" 500

# ── Sync PWM ─────────────────────────────────────────────────
python -m sniffy_mcp call spwm_set_frequency "Sync PWM" 0 5000
python -m sniffy_mcp call spwm_set_duty "Sync PWM" 0 50
python -m sniffy_mcp call spwm_set_phase "Sync PWM" 1 90
python -m sniffy_mcp call spwm_set_channel_enable "Sync PWM" 0 1     # enable CH1
python -m sniffy_mcp call spwm_set_step_mode "Sync PWM" 1
python -m sniffy_mcp call spwm_set_equidistant "Sync PWM" 1
python -m sniffy_mcp call spwm_set_invert "Sync PWM" 0 1

# ── Counter ───────────────────────────────────────────────────
python -m sniffy_mcp call counter_set_mode Counter 0                  # 0=HF 1=LF 2=Ratio 3=Intervals
python -m sniffy_mcp call counter_set_gate_time Counter 2             # 0=100ms..4=10s
python -m sniffy_mcp call counter_hf_config Counter quantity=1 gate_time=2
python -m sniffy_mcp call counter_lf_config Counter channel=0 quantity=0 sample_count=100
python -m sniffy_mcp call counter_rat_set_sample_count Counter 1000
python -m sniffy_mcp call counter_int_config Counter event_sequence=0 edge_a=0 timeout=1000

# ── Arb / PWM Generator ──────────────────────────────────────
python -m sniffy_mcp call arbgen_set_frequency "Arb. generator" 0 1000
python -m sniffy_mcp call arbgen_set_shape "Arb. generator" 0 0      # 0=Sine 1=Saw 2=Rect 3=Arb
python -m sniffy_mcp call arbgen_set_amplitude "Arb. generator" 0 1.5
python -m sniffy_mcp call arbgen_set_offset "Arb. generator" 0 0.5
python -m sniffy_mcp call arbgen_set_duty "Arb. generator" 0 50
python -m sniffy_mcp call arbgen_set_phase "Arb. generator" 1 90
python -m sniffy_mcp call arbgen_set_channels "Arb. generator" 2
python -m sniffy_mcp call arbgen_set_memory "Arb. generator" 0       # 0=Best fit 1=Long 2=Custom
python -m sniffy_mcp call arbgen_set_sweep "Arb. generator" 1 100 10000 5.0
python -m sniffy_mcp call arbgen_set_freq_sync "Arb. generator" 1 false  # allow independent CH2 sweep
python -m sniffy_mcp call arbgen_set_sweep "Arb. generator" true 100 10000 5.0 channel=1 scale=exponential mode=symmetric
python -m sniffy_mcp call arbgen_set_sweep "Arb. generator" false channel=1
python -m sniffy_mcp call arbgen_set_freq_sync "Arb. generator" 1 1  # sync CH2 to CH1
python -m sniffy_mcp call arbgen_set_pwm_frequency "PWM generator" 0 20000
python -m sniffy_mcp call arbgen_set_pwm_freq_sync "PWM generator" 1 1

# ── Pattern Generator ────────────────────────────────────────
python -m sniffy_mcp call patgen_set_pattern "Pattern gen." 0        # pattern index 0–14
python -m sniffy_mcp call patgen_set_frequency "Pattern gen." 1000
python -m sniffy_mcp call patgen_set_channels "Pattern gen." 4
python -m sniffy_mcp call patgen_reset "Pattern gen."

# ── Voltage Source ────────────────────────────────────────────
python -m sniffy_mcp call vout_set_voltage "Voltage source" 0 1.5

# ── Voltmeter ────────────────────────────────────────────────
python -m sniffy_mcp call voltmeter_set_mode Voltmeter 0             # 0=Normal 1=Fast
python -m sniffy_mcp call voltmeter_set_averaging Voltmeter 16
python -m sniffy_mcp call voltmeter_set_calc_mode Voltmeter 0        # 0=Min/Max 1=Ripple 2=None
python -m sniffy_mcp call voltmeter_set_channels Voltmeter 3         # bitmask: CH1+CH2
python -m sniffy_mcp call voltmeter_get_readings Voltmeter
python -m sniffy_mcp call voltmeter_set_datalog_file Voltmeter ".\\logs\\voltmeter.log"
python -m sniffy_mcp call voltmeter_start_datalog Voltmeter
python -m sniffy_mcp call voltmeter_stop_datalog Voltmeter

# ── Bus (I2C / SPI) ──────────────────────────────────────────
python -m sniffy_mcp call bus_get_capabilities
python -m sniffy_mcp call bus_configure i2c controller speed_hz=400000 wait=true
python -m sniffy_mcp call bus_i2c_scan wait=true
python -m sniffy_mcp call bus_i2c_read 72 2 reg_size=1 reg=0 wait=true      # addr 0x48 = 72
python -m sniffy_mcp call bus_i2c_write 80 data=0012 wait=true              # payloads: use data=/tx=
python -m sniffy_mcp call bus_get_records after_cursor=0 limit=100
python -m sniffy_mcp call bus_release i2c wait=true

# ── Convenience Helpers ───────────────────────────────────────
python -m sniffy_mcp call wait_for_connection                        # blocks until app reachable
python -m sniffy_mcp call wait_for_device                            # blocks until device ready
python -m sniffy_mcp call wait_for_scope_data                        # blocks until fresh snapshot
```

> **Connection timing**: After `connect_device`, wait 2–3 seconds before
> `module_start`.  The MCU needs time to enumerate modules.
> In PowerShell: `Start-Sleep -Seconds 3`.
>
> For automated test systems, use `wait_for_device()` which polls
> `get_status` until `connected == true`:
> ```python
> s.connect_device(name="F303RE")
> s.wait_for_device(timeout=15)   # blocks until ready
> s.module_start("Oscilloscope")
> ```

The CLI uses **SniffyClient method names** (e.g. `module_start`), not MCP
tool names (e.g. `sniffy_module_start`).  Arguments are auto-coerced to
bool/int/float where possible. Optional parameters can use `key=value`.
Integers are decimal. Bus hex payloads passed as `data=` / `tx=` stay text,
so `data=0012` is the two bytes `00 12`, not the number 12.

### Arbitrary / PWM generator sweeps

`arbgen_set_sweep(module, enable, min_freq=0, max_freq=0, sweep_time=0,
channel=0, scale=None, mode=None)` keeps the original positional arguments.
The appended options also work positionally in Python and the CLI.
`sniffy_arbgen_set_sweep` exposes the same options through MCP.

- `channel` is zero-based: **0=CH1** (default), **1=CH2**. Sweeps are
  independent per channel.
- `scale`: `"linear"` or `"exponential"`; `mode`: `"saw"` (reset after each
  upward leg) or `"symmetric"` (up then down). Omitted scale/mode keep the
  channel's current settings.
- When enabling, optional `min_freq`/`max_freq` are **0.01–1,000,000 Hz**
  with `min_freq <= max_freq`; `sweep_time` is **0.1–60 seconds per leg**.
  A symmetric complete cycle takes **2 × sweep_time**. Legacy zero numeric
  defaults are omitted; numeric options are not sent when disabling.
- The C++ bridge validates channel, enum values, numeric bounds, and ordering.
  It rejects sweep edits on a synced CH2: first call
  `arbgen_set_freq_sync(module, 1, False)`. Setting sync to `True` makes CH2
  follow CH1/master, including the sweep, and preserves the existing common
  firmware timer updates. No separate sweep-sync API is needed.

State from `get_module_state` retains top-level `sweep_enabled`,
`sweep_min_freq`, `sweep_max_freq`, and `sweep_time` as **CH1** aliases.
For `i < 2`, `channels[i].sweep` exposes `enabled`, `active`, `min_freq`,
`max_freq`, `sweep_time`, `scale`, and `mode`. The existing per-channel
`freq_sync_ch1` field reports synchronization.

## Usage — Direct Python

```python
from sniffy_mcp import SniffyClient

with SniffyClient() as s:
    print(s.get_status())
    s.scan_devices()
    s.connect_device(name="F303RE")
    s.module_start("Oscilloscope")
    s.scope_set_sampling_freq("Oscilloscope", 1000000)
    s.scope_add_measurement("Oscilloscope", "rms", 0)
    data = s.wait_for_scope_data()
    print(s.scope_get_measurements("Oscilloscope"))
    s.module_stop("Oscilloscope")

    s.module_start("Voltmeter")
    s.voltmeter_set_channels("Voltmeter", 3)    # CH1+CH2
    print(s.voltmeter_get_readings("Voltmeter"))
    # Data logging — create the file first if it doesn't exist
    s.voltmeter_set_datalog_file("Voltmeter", ".\\logs\\voltmeter.log")
    s.voltmeter_start_datalog("Voltmeter")
    import time; time.sleep(5)                   # collect 5 seconds of data
    s.voltmeter_stop_datalog("Voltmeter")
    s.module_stop("Voltmeter")
```

### Bus instrument (I2C / SPI)

Requires a connected G474RE with Bus schema 2 and an EX license. Use 3.3 V logic
and a common ground. Run this example only if the I2C lines have external pull-ups
and it is safe to read register 0 at 0x48. The SPI example observes an existing
mode 0, MSB-first bus with CS0. Leave live fetching enabled.

```python
import time
from sniffy_mcp import SniffyClient

def checked(op):
    if op["state"] != "succeeded":
        raise RuntimeError(op)
    return op["result"]

with SniffyClient() as s:
    caps = s.bus_get_capabilities()
    if caps["access"] != "ready":
        raise RuntimeError(caps)
    status = s.bus_get_status()
    if not status["live"] or any(status[b]["mode"] != "off" for b in ("i2c", "spi")):
        raise RuntimeError("Enable live fetching and release both sessions first")
    try:
        checked(s.bus_configure("i2c", "controller", speed_hz=100000, wait=True))
        op = s.bus_i2c_read(0x48, 2, reg_size=1, reg=0, wait=True)
        print(op["error"] if op["state"] == "failed" else checked(op)["data_hex"])
    finally:
        checked(s.bus_release("i2c", wait=True))

    history = s.bus_get_status()["history"]
    cursor = history["latest_cursor"]
    try:
        checked(s.bus_listen("spi", cs_input=0, word_bits=12, wait=True))
        for _ in range(5):
            time.sleep(0.25)
            page = s.bus_get_records(bus="spi", after_cursor=cursor, host_epoch=history["host_epoch"])
            if page["stale"] or page["evicted"]:
                raise RuntimeError("Connection changed or history was lost")
            print(page["rows"], page["device_counters"])
            cursor = page["next_cursor"]
    finally:
        checked(s.bus_release("spi", wait=True))
```

Each reader keeps its own cursor. Reading history does not pull from the board
or consume GUI rows. `device_counters` is the latest known MCU snapshot, not a
page total. Active session status refreshes about once per second even when
live fetching is paused. The example releases after sampling; to keep the tail,
stop acquisition and drain the board queue before releasing.

Use unshifted I2C addresses 0x08–0x77 and reads of 1–256 bytes. SPI controller
transfers use 1–256 bytes and one enabled CS (0–2). A listener takes `cs_input=0`
or `None` for heuristic gap grouping, and `word_bits=4..16` (default 8).
`mosi_hex` and `miso_hex` use two big-endian bytes per word above 8 bits.

Every board command returns an operation `{operation_id, state, ...}`.
`wait=True` polls `bus_get_operation` and raises `TimeoutError` if the board
has not answered within `timeout` seconds. Bridge errors (bad parameters,
busy, pins held elsewhere) raise `SniffyRpcError`; `exc.name` carries the
stable error name such as `BUSY` or `RESOURCE`. Payloads accept `bytes` or
hex text with optional whitespace; `0x` prefixes and odd digit counts are
rejected. Periodic tasks keep running on the board after the client or the
app goes away, so the periodic methods require `acknowledge_unattended=True`.
See `sniffy/agentbridge/README.md` for the full method and error tables.

## Usage — MCP Server

```bash
pip install -e ".[mcp]"     # needs 'mcp' package
python -m sniffy_mcp         # starts MCP stdio server
```

See [AGENT_INSTRUCTIONS.md](AGENT_INSTRUCTIONS.md) for the full protocol
reference and workflow examples.

## Sweep contract tests

From this package directory, run:

```powershell
python -m unittest discover -s tests -p test_arbgen_sweep.py -v
```

These tests cover client requests, CLI argument
handling, MCP registration/dispatch, state passthrough, and bridge-error
propagation without hardware. MCP tests require the optional `mcp` dependency;
they isolate the stdio entry point and do not test server startup.

## Bus tests

```powershell
python -m unittest discover -s tests -p test_bus.py -v
```

Standard library only (no board, no app, no `mcp` install: the server wiring
tests load `mcp_server` against a minimal stub of the `mcp` package). They
cover hex validation, typed `SniffyRpcError` names, operation waiting and
timeouts, the unattended-task acknowledgement, strict MCP argument checking,
bounded `wait_ms`, CLI payload handling, tool registration/dispatch and the
"update the desktop app" message for apps without the Bus API.
