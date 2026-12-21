# Regression Tests

## Linux ST-Link flashing

The [Linux release workflow](../.github/workflows/release.yml) compiles `stlink_flash_test.c`
with Sniffy's bundled headers and the actual release archive. It simulates register reads to
check busy and idle detection for each supported flash family without connecting a board.

## Browser firmware flashing (WebUSB ST-Link)

```powershell
node --test tests/web/stlink/stlink.test.js
# or, through CTest:
cmake -S sniffy -B build-tests -DSNIFFY_BUILD_WEBSTLINK_TESTS=ON
ctest --test-dir build-tests --output-on-failure -R webstlink_tests
```

Needs Node.js 20 or newer and nothing else. `sniffy/platform/web/webstlink.js` (the ST-Link driver
that ships in the WebAssembly build) runs against a simulated ST-Link and simulated STM32 flash
controllers (`tests/web/stlink/sim.js`) for all seven supported Nucleo targets. The tests cover
connection and chip detection, erase/program/verify with odd image sizes, bank and sector maths, the
SRAM loader and direct-write paths, retries, write protection, unlock failures, corrupted writes,
read-protected mass erase and device selection. The simulation checks sequencing and addressing; it
cannot replace a test on real hardware.

`spikes/wasm-webusb/mock-usb.js` installs the same simulator as `navigator.usb` in the browser build.

## Authentication

```powershell
cmake -S sniffy -B build-tests -DSNIFFY_BUILD_AUTH_TESTS=ON
cmake --build build-tests --target authenticator_tests devicemediator_tests
ctest --test-dir build-tests --output-on-failure -R "^(authenticator|devicemediator)_tests$"
```

Use the application's Qt/toolchain settings and put Qt and compiler-runtime DLL
directories on `PATH` on Windows. The tests inject network replies, use temporary
settings and run the device handshake offscreen with a simulated transport; they
never contact the website or change the user's saved settings. They check renewal
before the first token, late grants, tier changes, stale connection replies, queued
manual login and reconnect handling. The firmware remains responsible for module
authorization; a valid login alone is not a paid license.
The request tests also inspect optional app/platform and connected-board FW/protocol
fields, verify board metadata is cleared on disconnect or board replacement, and keep
the existing User-Agent byte-for-byte unchanged. These diagnostic POST fields work with
older servers and do not change firmware compatibility or the token format.
Metadata-only updates preserve in-flight request contexts, and the initial board
renewal includes versions from the parsed specification.
Demo firmware (a board reporting `FLAV:DEMO` in its specification) is checked to skip the token,
the server enrollment and every reopen, with or without a cached login, and to be forgotten on disconnect.
A token rejected by licensed firmware (`ERR_` such as `0xF012`, firmware licensed for another MCU UID) is checked
to open the board in demo mode and show one popup that names the reason.
The demo flash path of `FirmwareManager` (public `sniffy_fw_demo.php`, no UID in the request, a manifest
without `flavor: "demo"` rejected, a binary without `X-Sniffy-Firmware-Flavor: demo` rejected and never cached)
runs against a fake network in the same test.
The firmware UI tests check that the Device shortcut selects the right install and that login,
expiry, renewal and logout update the controls without enabling them during a pending flash.

The browser start screen is covered without a browser: `node --test tests/web/startup.test.js`
includes the "Continue in demo" button (offered only after a failed sign-in and only once C++ has
registered its handler).

## Oscilloscope

Configure with the same Qt/toolchain settings as the application:

```powershell
cmake -S sniffy -B build-tests -DSNIFFY_BUILD_SCOPE_TESTS=ON
cmake --build build-tests --target scope_tests
ctest --test-dir build-tests --output-on-failure -R scope_tests
```

The Qt, compiler-runtime, libusb, and ST-Link DLL directories must be on `PATH` on
Windows. Tests run offscreen without a connected board and cover the 128-capture
limit, raw-data preservation, rolling averages and eviction, sampling/geometry
resets, complete-frame validation, history navigation, and acquisition pause/resume.
EX fixtures cover full eight-channel and sparse CH8 frames at both resolutions,
Math migration, C562RE grouped memory limits, pin conflicts, triggering, remapping
without clearing the displayed capture, CH5-CH8 measurement-button colors
and stop/timeout recovery. Closing and reopening the module keeps the extra-channel
selection, re-sends the paired data depth and length before `XCHN`, and drops an extra
channel whose pin another module took while the scope was closed. The frequency-analysis suite also exercises a six-channel
scope configuration and pin release on handoff with an injected transport, so
discovery waits cannot open a physically attached board.
History navigation also checks the top-slider arrow buttons, their placement and end-of-history
enabled states, and synchronization with the Adv tab controls.
The adjacent capture-position label is checked before the first capture, during live acquisition
and history browsing, after explicit stop/resume, and on single-capture completion.
The signal-position slider is checked against its 33-pixel background image to prevent
vertical cropping and keep the groove and zoom handle within the widget.
Frames include the firmware's trailing `S_OK` marker. The default live-acquisition
test checks startup with averaging off, unaveraged sample values, and the next-capture
command after each received frame.
Cursor tests cover chart hit-testing, both drag directions, plot-edge clamping,
control synchronization, voltage scale/offset conversion, and panning away from cursors.
They also check the extra significant
digit in difference/frequency readings, SI prefixes, and equal-cursor frequency handling.
Stable-trigger noise reduction and physical stop/resume timing still need board testing.

Run the OpenGL checks on a native desktop, not with the offscreen plugin. They verify that the
first accelerated chart preserves the native window handle and that collapsed charts wait for
a visible plot before enabling OpenGL. Use the command matching your session:

- Windows: `scope_tests.exe -platform windows firstChartKeepsNativeWindow openGLWaitsForVisiblePlotArea`
- Linux (X11): `./scope_tests -platform xcb firstChartKeepsNativeWindow openGLWaitsForVisiblePlotArea`
- Linux (Wayland): `./scope_tests -platform wayland firstChartKeepsNativeWindow openGLWaitsForVisiblePlotArea`
- macOS: `./scope_tests -platform cocoa firstChartKeepsNativeWindow openGLWaitsForVisiblePlotArea`

## Voltmeter

Configure with the optional Qt Test target, using the same Qt/toolchain settings as the application:

```powershell
cmake -S sniffy -B build-tests -DSNIFFY_BUILD_VOLTMETER_TESTS=ON
cmake --build build-tests --target voltmeter_tests
ctest --test-dir build-tests --output-on-failure -R voltmeter_tests
```

The Qt, compiler-runtime, libusb, and ST-Link DLL directories must be on `PATH` when running
on Windows. The tests use Qt's offscreen platform, require no connected board, and cover
configuration compatibility, session and mode restoration, input-selection limits, sampling
counts, memory-limited period options, and reference/multimode capture sequencing.
The shared Voltmeter/Counter history test changes the dial and selects a preset, checking
that neither opens a nested event loop and that shrinking the history keeps the newest samples.
They also check that the entire Sampling control (label, Normal and Multimode)
stays hidden without input capabilities, saved
Multimode sessions fall back to Normal until discovery succeeds, and reconnecting
clears the previous board's input catalog.
Voltage tests inject synthetic measurements; physical ADC settling and accuracy still need board testing.

## Signal / PWM generator

```powershell
cmake -S sniffy -B build-tests -DSNIFFY_BUILD_ARBGENERATOR_TESTS=ON
cmake --build build-tests --target arbgenerator_tests
ctest --test-dir build-tests --output-on-failure -R arbgenerator_tests
```

Use the application's Qt/toolchain settings and put Qt, compiler-runtime, libusb,
and ST-Link DLL directories on `PATH` on Windows. The offscreen tests cover linear
and exponential saw/up-down sweep values, endpoints and per-leg timing, independent
channel updates, CH1-master synchronization, the shared firmware sampling-frequency
command, timer shutdown, vertical Sweep-tab layout, and saved-session compatibility.
The three-channel DAC fixture checks a full 1,666-sample upload per channel,
independent CH3 rate updates, CH1 sync, and switching back to two channels.
Voltage-source fixtures check the legacy packed pair and optional `VOUT:DAC3` frame.
No connected board is required. Actual phase stability and DAC/PWM timing still
require hardware measurements.

## Pattern generator

Configure with the same Qt/toolchain settings as the application:

```powershell
cmake -S sniffy -B build-tests -DSNIFFY_BUILD_PATTERNGENERATOR_TESTS=ON
cmake --build build-tests --target patterngenerator_tests
ctest --test-dir build-tests --output-on-failure -R patterngenerator_tests
```

The Qt, compiler-runtime, libusb, and ST-Link DLL directories must be on `PATH` on
Windows. Tests run offscreen without a connected board and cover user-defined grid
edits across length changes, restoration of temporarily hidden ticks, pattern
switching, reset of visible and hidden edits without changing the tick count, and
unchanged regeneration of counter, binary, and Gray-code patterns. They also cover
live edits during upload and cancellation of queued edits when Live update is off.

## Frequency analysis

Configure with the same Qt/toolchain settings as the application:

```powershell
cmake -S sniffy -B build-tests -DSNIFFY_BUILD_FREQUENCY_ANALYSIS_TESTS=ON
cmake --build build-tests --target frequencyanalysis_engine_tests frequencyanalysis_tests
ctest --test-dir build-tests --output-on-failure -R frequencyanalysis
```

The numerical tests use synthetic signals, including off-bin tones, DC offsets,
positive and negative aliases, skew correction, and cross-spectrum averaging.
Coherence-derived one-sigma standard errors are checked analytically, against
seeded independent-noise scatter, and for unavailable or extreme inputs; the
actual averaging count is checked across captures and averager resets.
The combined band is checked against the white-quantization window-noise model,
seeded uniform-noise scatter, isolated-tone finite-record DFT bias bounds,
quantization/coherence floor selection without double counting, and propagation
through averaging, plot shading, CSV and agent state.
Planner tests cover automatic record geometry, safe captures below the planning
period target, memory/rate limits, and transport/observed-overhead timing estimates.
Generator tests cover two- and three-sample periods, their 90/15-degree phase shifts,
unchanged longer-period samples, short uploads and frequency readback, the inclusive
two-sample and 24-bit transport limits, and matching cached timing estimates.
Per-point DAC sample counts are checked in the Data table, CSV and agent state,
independently of ADC record length, including two- and three-sample periods.
The offscreen module tests exercise the upload/readback/acquisition sequence,
cancellation, malformed or clipped captures, versioned configuration persistence,
firmware-backed pin choices and conflicts, standard widget controls, linked plot
cursors with linear/log-frequency interpolation in separate and combined dual-axis
plots, SI frequency units with exactly three decimal places for A/B and zero/negative
differences, the View tab's display controls during idle and running sweeps, session persistence,
CH1 trace/cursor colors, minor grids, manual multi-digit editing, zero-decimal
integer controls matching the counter's sample-count dials, board-backed voltage limits, the 512-period and 10-second limits,
ms/s settling units and session compatibility, aliasing enabled by default, stable
timing labels during learned-overhead updates, and capability gating without a connected board.
Connection-time discovery tests cover shared response routing to the idle voltmeter
and analyzer, NACK, a 3-second timeout, malformed responses, response/specification
ordering, and reconnects without retaining licensed features from the previous board.
Uncertainty tests cover the View toggle and its session compatibility, CH1 shaded
three-sigma bands on linear/logarithmic and separate/combined plots, axis ranges and legends,
phase wrapping, unavailable-estimate gaps, measured averaging-count provenance,
the compact Data table, CSV standard errors and agent-state three-sigma half-widths.
The shared ADC input catalog is checked through both its parser and the voltmeter
consumer, including one to four acquisition slots, shared-ADC/default-pin mappings,
internal inputs, optional framing and transactional rejection of malformed responses.

Run the numerical target on its own for a fast DSP-only check. The module target
needs the same Qt, compiler-runtime, libusb, and ST-Link DLL directories on
`PATH` as the application. Physical loopback and DUT measurements are still
required to characterize DAC/ADC bandwidth, channel skew, settling, harmonic
aliasing, absolute voltage calibration, and behavior on each board/firmware.

## Updater

Run from the repository root in Windows PowerShell 5.1 with matching Qt/MinGW toolchains.
Set `$qtRoot` and `$mingwRoot` to their installation directories; optionally set `$bashExecutable`
to Git for Windows Bash to include Linux helper tests.

```powershell
& ./tests/test_app_update_handoff.ps1 -QtRoot $qtRoot -MinGWRoot $mingwRoot -PosixShell $bashExecutable
```

[test_app_update_handoff.ps1](test_app_update_handoff.ps1) compiles the production updater generator
and checks Windows helper behavior and process handoff. With `-PosixShell`, it also runs
[test_app_update_linux.sh](test_app_update_linux.sh) against the generated Linux helper.

Use trusted source and toolchains, without administrator rights. Installation, authorization, and relaunch
are mocked, not sandboxed. Real installations, Linux Qt process launching, and polkit dialogs require
separate platform testing.