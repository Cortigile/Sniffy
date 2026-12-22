# Sniffy Agent Bridge

IPC bridge enabling external AI agents to control the Sniffy instrument app.

## Architecture

```
Sniffy App (Qt)                  AI Agent (Python / any language)
┌─────────────────┐             ┌─────────────────────────┐
│ Scope, Gen, ... │             │ LLM orchestrator        │
│       ↕         │  named pipe │   ↕                     │
│  AgentBridge    │◄═══════════►│ sniffy-mcp client       │
│  (JSON-RPC 2.0) │ "sniffy-   │ (MCP tools / direct)    │
│       ↕         │  agent"     └─────────────────────────┘
│ DeviceMediator  │
│       ↕         │
│  Serial / MCU   │
└─────────────────┘
```

The bridge runs inside the Qt app as a `QLocalServer`.  Every command the
agent sends flows through the same code path as the GUI — the user sees
every change in real time.

## Components

| Component | Path | Language |
|-----------|------|----------|
| Bridge server | `sniffy/agentbridge/` | C++ / Qt |
| Python client + MCP server | `packages/sniffy_mcp/` | Python 3.10+ |
| Agent instructions | `packages/sniffy_mcp/AGENT_INSTRUCTIONS.md` | Markdown |

## Quick Start

### 1. Build & run the Sniffy app

The bridge starts automatically — no configuration needed.
Look for `[AgentBridge] Listening on ...` in the debug output.

### 2. Install the Python client

```bash
cd packages/sniffy_mcp
pip install -e .            # core client (no dependencies)
pip install -e ".[mcp]"     # with MCP server support
```

### 3. Use directly from Python

```python
from sniffy_mcp import SniffyClient

with SniffyClient() as s:
    print(s.get_status())
    s.module_start("Oscilloscope")
    data = s.wait_for_scope_data()
    print(f"Ch1: {len(data['channels'][0]['y'])} samples")
    s.module_stop("Oscilloscope")
```

### 4. Use as an MCP server (for Claude, Copilot, etc.)

```bash
python -m sniffy_mcp            # stdio transport
# or
sniffy-mcp                      # installed entry point
```

MCP client configuration (e.g. `claude_desktop_config.json`):

```json
{
  "mcpServers": {
    "sniffy": {
      "command": "python",
      "args": ["-m", "sniffy_mcp"]
    }
  }
}
```

## Wire Protocol

Length-prefixed JSON-RPC 2.0 over named pipe (`sniffy-agent`):

```
[4 bytes big-endian length][JSON payload]
```

### Methods

#### Core / Status

| Method | Params | Description |
|--------|--------|-------------|
| `ping` | — | Health check → `{pong: true}` |
| `get_status` | — | Connection state, device info, module list, and `bridge` metadata (`app_version`, `bridge_api_version`, `supported_methods`) |
| `get_system_config` | — | Full HW config: device info, per-module capabilities, pins, resource conflicts, and `bridge` metadata |

`bridge_api_version` is the compatibility contract between the desktop app and
`sniffy-mcp`. The MCP package uses it to fail early on older desktop app builds
instead of advertising tools that would only fail later with `Unknown method`.

#### Device Management

| Method | Params | Description |
|--------|--------|-------------|
| `scan_devices` | — | Probe COM ports for Sniffy boards |
| `list_devices` | — | Return last scan result (no re-scan) |
| `connect_device` | `{index}` or `{name}` | Connect by index or name substring |
| `disconnect_device` | — | Disconnect current device |

#### Module Lifecycle

| Method | Params | Description |
|--------|--------|-------------|
| `list_modules` | — | List all modules with status |
| `module_start` | `{module}` | Open & initialise a module (checks resource conflicts) |
| `module_stop` | `{module}` | Stop and close a module |
| `module_run` | `{module}` | Start signal generation (generators only) |
| `module_halt` | `{module}` | Stop signal generation without closing |
| `get_module_state` | `{module}` | Read current GUI state of a running module |
| `module_get_config` | `{module}` | Serialized config (base64) |

#### Raw Commands

| Method | Params | Description |
|--------|--------|-------------|
| `write_command` | `{command}` | Send raw ASCII protocol command |
| `write_command_int` | `{prefix, feature, value}` | Send MODULE:FEATURE + 32-bit int |

#### Oscilloscope — Data

| Method | Params | Description |
|--------|--------|-------------|
| `scope_read_data` | — | Last scope snapshot as JSON arrays |
| `scope_read_data_compact` | — | Last scope snapshot with base64-packed floats |

#### Oscilloscope — Configuration

| Method | Params | Description |
|--------|--------|-------------|
| `scope_set_timebase` | `{module, value}` | Time/div in seconds |
| `scope_set_sampling_freq` | `{module, value}` | Sampling frequency (Hz) |
| `scope_set_data_length` | `{module, value}` | Data length (samples) |
| `scope_set_channels` | `{module, channel_mask}` | Enable channels by bitmask |
| `scope_set_resolution` | `{module, bits}` | ADC resolution (8 or 12) |
| `scope_set_pretrigger` | `{module, percent}` | Pre-trigger percentage |
| `scope_set_trigger_mode` | `{module, mode}` | auto / normal / single / stop |
| `scope_set_trigger_edge` | `{module, edge}` | rising / falling |
| `scope_set_trigger_channel` | `{module, channel}` | Trigger channel (0-based) |
| `scope_set_trigger_level` | `{module, percent}` | Trigger level percentage |

#### Oscilloscope — Measurements

| Method | Params | Description |
|--------|--------|-------------|
| `scope_add_measurement` | `{module, type, channel, channel_b?}` | Add measurement (frequency, phase, rms, ...) |
| `scope_get_measurements` | `{module}` | Get current results |
| `scope_clear_measurements` | `{module}` | Clear all measurements |

#### Display Widgets

| Method | Params | Description |
|--------|--------|-------------|
| `list_displays` | `{module}` | List WidgetDisplay names in a module |
| `display_save_history` | `{module, display}` | Save display history to file |
| `display_clear_history` | `{module, display}` | Clear display history |
| `display_set_history_size` | `{module, display, size}` | Set history depth (100–1000) |

#### Sync PWM

| Method | Params | Description |
|--------|--------|-------------|
| `spwm_set_frequency` | `{module, channel, value}` | Channel frequency (Hz) |
| `spwm_set_duty` | `{module, channel, value}` | Channel duty cycle (%) |
| `spwm_set_phase` | `{module, channel, value}` | Channel phase (degrees) |
| `spwm_set_channel_enable` | `{module, channel, enabled}` | Enable/disable a channel |
| `spwm_set_step_mode` | `{module, step}` | Continuous (false) / Step (true) |
| `spwm_set_equidistant` | `{module, enabled}` | Equidistant phase distribution |
| `spwm_set_invert` | `{module, channel, enabled}` | Channel inversion |

#### Counter

| Method | Params | Description |
|--------|--------|-------------|
| `counter_set_mode` | `{module, mode}` | 0=HF, 1=LF, 2=Ratio, 3=Intervals |
| `counter_set_gate_time` | `{module, index}` | HF gate time (0=100ms .. 4=10s) |
| `counter_hf_config` | `{module, ...}` | Keys: quantity, error_mode, averaging, gate_time |
| `counter_lf_config` | `{module, ...}` | Keys: channel, quantity, multiplier, duty_cycle, sample_count, sample_channel |
| `counter_rat_set_sample_count` | `{module, value}` | Ratio counter sample count |
| `counter_int_config` | `{module, ...}` | Keys: event_sequence, edge_a, edge_b, timeout |

#### Arb / PWM Generator

| Method | Params | Description |
|--------|--------|-------------|
| `arbgen_set_frequency` | `{module, channel, value}` | Frequency (Hz) |
| `arbgen_set_shape` | `{module, channel, index}` | 0=Sine, 1=Saw, 2=Rect, 3=Arb |
| `arbgen_set_amplitude` | `{module, channel, value}` | Amplitude (V) |
| `arbgen_set_offset` | `{module, channel, value}` | Offset (V) |
| `arbgen_set_duty` | `{module, channel, value}` | Duty cycle (%) |
| `arbgen_set_phase` | `{module, channel, value}` | Phase (degrees) |
| `arbgen_set_channels` | `{module, count}` | Number of active channels |
| `arbgen_set_memory` | `{module, mode, length?}` | 0=Best fit, 1=Long, 2=Custom |
| `arbgen_set_sweep` | `{module, enable, min_freq?, max_freq?, sweep_time?, channel?, scale?, mode?}` | Independent CH1/CH2 sweep (`channel`: 0/1, default 0); `scale`: `linear`/`exponential`; `mode`: `saw`/`symmetric`; time in seconds per leg. Disable CH1 frequency sync before editing CH2's sweep. |
| `arbgen_set_freq_sync` | `{module, channel, enabled}` | Sync frequency with CH1 |
| `arbgen_set_pwm_frequency` | `{module, channel, value}` | PWM carrier frequency |
| `arbgen_set_pwm_freq_sync` | `{module, channel, enabled}` | PWM freq sync with CH1 |

#### Pattern Generator

| Method | Params | Description |
|--------|--------|-------------|
| `patgen_set_pattern` | `{module, index}` | Select pattern type (0–14) |
| `patgen_set_frequency` | `{module, value}` | Frequency of current pattern |
| `patgen_set_channels` | `{module, value}` | Channel count / data length |
| `patgen_reset` | `{module}` | Reset pattern to defaults |

#### Voltage Source

| Method | Params | Description |
|--------|--------|-------------|
| `vout_set_voltage` | `{module, channel, voltage}` | Set DAC output voltage |

#### Voltmeter

| Method | Params | Description |
|--------|--------|-------------|
| `voltmeter_set_mode` | `{module, mode}` | 0=Normal, 1=Fast |
| `voltmeter_set_averaging` | `{module, value}` | Averaging samples (1–64) |
| `voltmeter_set_calc_mode` | `{module, mode}` | 0=Min/Max, 1=Ripple, 2=None |
| `voltmeter_set_channels` | `{module, channel_mask}` | Enable channels by bitmask |
| `voltmeter_get_readings` | `{module}` | Live physical-channel `readings` plus identity-bearing `logical_readings` (`slot`, `input`, voltage, min, max, ripple, frequency, percent) in Multimode |

Voltmeter entries in `get_system_config` include `available_inputs` after the
firmware `INP?` response has been received. Each entry identifies a 1-based
physical `slot`, its firmware `selected_index`, and the ordered candidate
`inputs`. Voltmeter module state adds `acquisition_mode` (`0` Normal, `1`
Multimode); `logical_readings` is additive, so existing physical-channel
`readings` retain their previous shape.
| `voltmeter_set_datalog_file` | `{module, path}` | Set data log file path |
| `voltmeter_start_datalog` | `{module}` | Start data logging |
| `voltmeter_stop_datalog` | `{module}` | Stop data logging |

#### Bus (I2C / SPI)

Implemented in `agentbridge_bus.cpp`; native builds only. Every method drives the
same `BusController` as the Bus window, so GUI and agent see one session, one
history and one operation list. Firmware wire format: `LEO_cube/Plans/Bus protocol contract.md`.
The app probes licensed G474RE firmware advertising `FEAT:BUS2:` after authentication.
Check `access: ready` and the effective limits first. `bus_get_status` is a snapshot:
active sessions refresh with `STAT` approximately once a second, even while pulls are paused.

| Method | Params | Description |
|--------|--------|-------------|
| `bus_get_capabilities` | — | Board limits, pins, SPI clock list, allowed I2C/SPI mode pairs, plus `module {available, open}` |
| `bus_get_status` | — | `access` (`probing`/`ready`/`denied`/`unsupported`), `live`, `pull_outstanding`, `history` counters/cursors, per-bus `i2c`/`spi` session, tasks and device FIFO |
| `bus_configure` | `{bus, mode, ...}` | `mode` `controller` or `listener`. I2C controller: `speed_hz` 100000/400000, `timeout_ms` 1–1000. SPI: `spi_mode` 0–3, `bit_order` `msb`/`lsb`; controller needs `sck_hz` from the capability list, `cs_mask` 1–7 (default 1); listener takes `cs_input` 0 or `null` (no CS), `gap_us` 10–1000000 and `word_bits` 4–16 (default 8) |
| `bus_listen` | `{bus, ...}` | Same as `bus_configure` with `mode` fixed to `listener` |
| `bus_stop` | `{bus, key?}` | Stop all periodic tasks / capture on `bus`, or one task (`key` = I2C address or SPI CS) |
| `bus_release` | `{bus}` | End the session and free its pins |
| `bus_i2c_scan` | — | Probe 0x08–0x77; result `addresses`, `addresses_hex` |
| `bus_i2c_read` | `{addr, length, reg_size?, reg?}` | Unshifted `addr` 0x08–0x77, `length` 1–256, `reg_size` 0–2; result `data_hex` |
| `bus_i2c_write` | `{addr, data_hex, reg_size?, reg?}` | Register or raw write, up to 256 bytes; zero bytes only with a register |
| `bus_i2c_periodic` | `{addr, length, period_ms, acknowledge_unattended, reg_size?, reg?}` | Board-scheduled read task |
| `bus_spi_transfer` | `{cs, tx_hex}` | Enabled CS 0–2, full duplex, 1–256 bytes; result `tx_hex`, `rx_hex` |
| `bus_spi_periodic` | `{cs, period_ms, tx_hex, acknowledge_unattended}` | Board-scheduled transfer task |
| `bus_spi_resync` | — | Begin a new no-CS grouping; alignment remains uncertain |
| `bus_set_live` | `{live}` | The shared automatic record pull (same switch as the window) |
| `bus_next` | `{bus?}` | One manual pull through the shared limiter |
| `bus_get_records` | `{after_cursor?, limit?, bus?, host_epoch?}` | Cursor page of the shared history (`limit` 1–1000, default 100) |
| `bus_clear` | `{target, bus?}` | `view`: clear host history (no `bus`); `device`: discard records queued on the board for `bus` |
| `bus_get_operation` | `{operation_id}` | Current state of a tracked operation (last 256 are kept) |

**Operations.** Everything that talks to the board returns immediately with an
operation: `{operation_id, bus, command, state, request, ...}` where `state` is
`pending`, `succeeded` (adds `result`) or `failed` (adds `error {name, message,
code?, detail?}`, with the firmware `0x….` code). Poll `bus_get_operation`. A
failed board command is a normal result, not a JSON-RPC error. `bus_configure`
and `bus_listen` open the Bus instrument if needed and report `opened_instrument`.

**Records.** `bus_get_records` returns `{rows, next_cursor, oldest_cursor,
latest_cursor, more, evicted, evicted_rows, cleared_rows, host_epoch, stale, device_counters}`.
`device_counters` contains the latest known per-bus MCU counters, not counts for this page.
Pass `next_cursor` back as `after_cursor`. Cursors only grow. `evicted: true`
means rows you had not read yet are gone (aged out of the bounded history or
removed by `bus_clear view`). `stale: true` (only when you pass `host_epoch`)
means the link was reset since that epoch, so MCU sequence numbers and
timestamps restarted. Rows are `type` `record` (decoded capture with
`kind`, `seq`, `t_us`, `status`, `flags` and kind-specific hex fields), `manual`
(a GUI/agent command and its answer) or `note`. Timestamps are decimal strings
because the 64-bit microsecond counter can exceed 2^53.
SPI listener rows include `word_bits`, `mosi_hex`, `miso_hex` (one byte per word up to
8 bits, two big-endian bytes above 8), `partial_bits`, `partial_mosi` and `partial_miso`.

**Strict parameters.** Unknown keys, booleans or fractions where integers are
expected, out-of-range values and malformed hex (`data_hex`/`tx_hex` must be an
even number of hex digits, whitespace allowed, no `0x`) are rejected before
anything is sent.

**Unattended tasks.** Periodic tasks run on the board's scheduler and keep
running if the client or the app disconnects. `bus_i2c_periodic` and
`bus_spi_periodic` therefore require `acknowledge_unattended: true` and add
`continues_without_client: true` to the result. Stop them with `bus_stop`.

**Errors** carry `data.name`:

| Code | `data.name` | When |
|------|-------------|------|
| -32602 | `INVALID_PARAM`, `UNATTENDED_NOT_ACKNOWLEDGED`, `UNKNOWN_OPERATION` | Bad or missing parameters |
| -32002 | `NOT_CONNECTED` | No device connected |
| -32001 | `NOT_READY`, `UNSUPPORTED` | Bus module absent, access still probing, or a request the board cannot do |
| -32004 | `RESOURCE` | Pins held by another open instrument |
| -32005 | `STATE`, `BUSY`, `TASK_LIMIT`, `NO_TASK`, `PERIOD` | Wrong session state or a host-side limit |

`write_command` and `write_command_int` refuse the binary `BUS_` prefix; use
the methods above. In `get_system_config` the Bus module entry adds
`capabilities` (same as `bus_get_capabilities`) and a `session_pins` note: Bus
claims pins per configured session, not when the instrument opens.

## Adding New Modules

The bridge auto-discovers modules from `DeviceMediator::getModulesList()`.
A new module is automatically:

- Listed by `list_modules`, `get_status`, and `get_system_config`
- Startable / stoppable via `module_start` / `module_stop`
- State-readable via `get_module_state`
- Configurable via `write_command` / `write_command_int`
- Config-readable via `module_get_config`

For GUI-synced control of module-specific widgets (dials, buttons, etc.),
add dedicated handlers in `AgentBridge::registerHandlers()`.  For scope-like
data streaming, add a data hook in `AgentBridge::onRawData()`.

## Security

- Binds to **localhost only** (named pipe — no network exposure)
- 4 MB frame-size limit prevents memory exhaustion
- Max 4 concurrent connections
- No authentication (local IPC between processes of the same user)
