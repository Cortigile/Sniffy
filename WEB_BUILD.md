# Sniffy in the browser (WebAssembly)

The same Qt Widgets GUI and instrument code as the desktop app, compiled with Qt for WebAssembly and
run in Chromium browsers (Chrome, Edge). The board is reached through **Web Serial** (UART, 921600
baud) and firmware is flashed through **WebUSB** (ST-Link). The native desktop app stays the primary
product; there is one codebase and one GUI.

## How it is implemented

Core code depends on interfaces, not on a platform. CMake picks the platform implementation
(`EMSCRIPTEN` selects `platform/web/`, otherwise `platform/native/`).

| Piece | Where | Role |
|---|---|---|
| `ITransport` | `sniffy/communication/itransport.h` | Link to the board. Native: `Comms` (QtSerialPort). Web: `WebTransport` |
| `ProtocolCodec` | `sniffy/communication/protocolcodec.*` | Command encoding, `CA FE FA DE` frame reassembly, `IDN?;` handshake. Shared, unit-tested |
| `IFlasher` | `sniffy/flasher/iflasher.h` | Firmware programming. Native: `StLinkFlasher` (libusb/libstlink). Web: `WebUsbFlasher` |
| `PlatformServices` | `sniffy/platform/platformservices.h` | Factories for the two above |
| Web Serial bridge | `platform/web/webtransport.*`, `webserial.js` | 64 KB receive buffer, chunks coalesced per event-loop turn, fixed staging buffer |
| WebUSB flasher | `platform/web/webusbflasher.{h,cpp,js}`, `webstlink.js` | `webstlink.js` is the ST-Link driver and flash programmer (pure JS, no dependencies); the other files bridge it to C++ |
| `FileDialogs` | `sniffy/gui/filedialogs.h` | File dialogs need a nested event loop (impossible on Wasm); returns "cancelled" there |
| `ServerEndpoints` | `sniffy/app/serverendpoints.h` | Native: `https://sniffylab.com/scripts/…`; Web: same-origin `/scripts/…` |

The wire protocol is unchanged, so there is no protocol version bump and app/firmware compatibility
works as on desktop.

## How it works

**Connection.** Previously permitted ports are checked automatically on page load. If no Sniffy board
is detected, the device list prompts **Click Scan to choose a COM port**. Connect the board, click
**Scan**, and choose its serial/COM port in the browser's chooser, then click **Connect**. The browser
requires a user click to grant access to a new port; it cannot show that chooser automatically.
Each permitted port is probed with `IDN?;`, then the app connects at 921600 baud.

**Login.** The web app is only served to users logged in on the site. It calls
`scripts/sniffy_web_session.php` (WordPress cookie, same origin), which returns the session's email and
a nonce. The token request to `sniffy_auth_check_sec.php` then carries the nonce. The server takes the
email from the session, never from the request. Without a nonce the desktop flow is unchanged.

Board-aware renewal uses the shared client's token-selection rules: valid cached paid tokens are
sent immediately; demo/expired/missing credentials for a signed-in account get at most two seconds
of added waiting before demo setup. The WordPress session lookup and token request share that one
wait budget. A late tier change is applied once, after the current firmware acknowledgement.

**Loading screen.** `sniffy/platform/web/shell.html` replaces Qt's default page with a dark Sniffy
screen in the sniffylab.com colors, matching the *Sniffy Dark* theme that the browser build uses by
default (`DEFAULT_THEME_INDEX` in `sniffy/app/customsettings.cpp`; desktop keeps Dawn). The bar shows Wasm download percentage when an uncompressed content length is available;
otherwise it stays indeterminate and displays the downloaded MB. It remains indeterminate during
startup and sign-in. Hardware-themed jokes rotate in parentheses below the status while loading;
they stop when loading completes and are hidden on errors. The GUI is hidden and non-interactive until Qt is ready and the app has stored
a valid token (including demo licenses). A startup authentication failure keeps it blocked, shows the
error, and offers Retry (reload) and Log in (returning to the current app/beta URL). Later token
renewals retain the existing in-app behavior. This is a startup UX gate, not a replacement for
server-side authentication or firmware license checks.

**Flashing.** Install/Flash and Mass Erase in *Settings → Firmware* use the desktop flow
(read UID → compatibility manifest → download UID-patched binary → program) through `WebUsbFlasher`.
`webstlink.js` claims the ST-Link vendor interface (the VCP interface stays free for Web Serial),
detects the chip, erases only the needed pages, programs (SRAM loader or direct writes per family),
reads everything back to verify, and resets the target. Before reporting success it clears the MCU's
halting-debug enable bit and checks it is clear before leaving SWD. Closing the USB interface alone
can leave an F303 on ST-Link/V2-1 running in debug mode: release firmware then reports `TKN_ACK_DEMO`
even with a valid full license.

| Board | MCU | Programming |
|---|---|---|
| Nucleo-F303RE | F303 | SRAM loader |
| Nucleo-F401RE, F446RE | F4 | SRAM loader (8-bit at low VDD) |
| Nucleo-L476RG | L4 | SRAM loader |
| Nucleo-G474RE | G4 | SRAM loader (L4 loader); `options.directWrites` falls back to direct writes |
| Nucleo-U575ZI | U5 | direct 16-byte writes |
| Nucleo-C562RE | C5 | direct 16-byte rows, `BOOT_SEL` option set first |

The Thumb loader bytes and flash sequences follow stlink-org (BSD-3-Clause, see
`sniffy/THIRD-PARTY-NOTICES.md`).

## Build, test, run

One-time setup: emsdk 5.0.5, Qt 6.12.1 `wasm_singlethread` with qtcharts, and desktop Qt 6.12.1 as
`QT_HOST_PATH` (paths are parameters of the script).

```powershell
spikes\wasm-webusb\build-wasm.ps1 -Serve     # build and serve http://127.0.0.1:8090/sniffy.html
spikes\wasm-webusb\build-wasm.ps1 -Package   # build the folder to deploy
node --test tests/web/stlink/stlink.test.js  # flasher tests (also: -DSNIFFY_BUILD_WEBSTLINK_TESTS=ON)
node --test tests/web/startup.test.js       # loading, progress, authentication gate and "Continue in demo"
```

Always use `dev_server.py` (what `-Serve` starts): it proxies `/scripts/` to sniffylab.com, which a
plain `http.server` cannot. For a real login from localhost, set `SNIFFY_WP_COOKIE` to the
`wordpress_logged_in_*` cookie of a logged-in browser tab.
Simulators: `spikes/wasm-webusb/mock-serial.js` (fake board) and `mock-usb.js` (fake ST-Link + G474RE).

## Deploying

WordPress root = the folder containing `wp-config.php`.

```
<root>/app/      contents of package\app (index.php, .htaccess, app-shell.html, sniffy.js, sniffy.wasm, qtloader.js, sniffy-logo.png)
<root>/scripts/  existing sniffy_*.php + new sniffy_web_session.php + updated sniffy_auth_check_sec.php
```

- HTTPS is required (Web Serial and WebUSB need a secure context).
- `app/index.php` serves the app shell to everyone. A visitor without a website login can still open the app: the
  shell shows **Log in** and **Continue in demo**, and demo mode only uses the public `sniffy_fw_demo.php`
  (no login, no token, no board enrolment).
- `.htaccess` (Apache/LiteSpeed) sets the `.wasm` MIME type, compression, revalidation and
  `Permissions-Policy: serial=(self), usb=(self)`. On nginx add equivalents.
- Security plugins must not send a `Permissions-Policy` that blocks `serial`/`usb`; Cloudflare must not
  cache `/app/index.php` or `/scripts/*`. Do not embed in an iframe without `allow="serial; usb"`.
- Cloudflare caches `.js` in the browser for hours regardless of the `no-cache` from `.htaccess`, so the
  package references `sniffy.js?v=…` and `qtloader.js?v=…` with a new value per build. Always upload
  `app-shell.html` together with the scripts; `sniffy.wasm` is not cached by Cloudflare.
- Update later by re-uploading `sniffy.js`, `sniffy.wasm`, `qtloader.js`, `sniffy-logo.png` and `app-shell.html`.

### CI/CD

[`web-build.yml`](.github/workflows/web-build.yml) runs the Node startup and flasher tests, builds the Wasm app
(Qt 6.12.1 `wasm_singlethread` + emsdk 5.0.5, installed by the workflow) and uploads the `sniffy-web-app`
artifact (the build files, laid out like `<root>/app/`). It runs on PRs and pushes to `master`
that touch `sniffy/**`, `tests/web/**` or the workflow, and can be started manually.

| Trigger | Result |
|---|---|
| PR, push to `master` | build + tests, no deploy |
| Tag `desktop-vX.Y.Z` | build + tests, FTP deploy to `<root>/app/` (**live**) |
| Tag `desktop-vX.Y.Z-rc.N` (also `-beta.N`, `-alpha.N`) | build + tests, FTP deploy to `<root>/app/beta/` |
| Manual run, `deploy` = `none` / `beta` / `stable` | `stable` is refused unless the ref is a stable `desktop-vX.Y.Z` tag, `beta` works from any ref (test a branch build at `/app/beta/`) |

The release workflow ([`release.yml`](.github/workflows/release.yml)) calls it, so the web app is
deployed together with the desktop release. Pre-release tags are GitHub pre-releases and never reach
the stable web app, the downloads page or the in-app updater.

FTP secrets (repository secrets in **both** `Cortigile/Sniffy` and `jirik09/LEO_cube`):

| Secret | Value |
|---|---|
| `FTP_SERVER` | FTP host (already used by the other deploys) |
| `FTP_WEBAPP_USER` / `FTP_WEBAPP_PWD` | FTP account whose root directory is `<root>/app/` |

Without them the deploy step is skipped with a warning (the build still runs). This repository uploads
only the build output (`sniffy.js`, `sniffy.wasm`, `qtloader.js`, `sniffy-logo.png`, `app-shell.html`). The PHP shell
(`index.php`, `.htaccess`) lives in `LEO_cube/Web/webapp/` and is deployed to `app/` and `app/beta/` by
that repository's `deploy-webapp-shell.yml`; run it once before the first Wasm deploy. FTP uploads are not
atomic, so a visitor loading the app during an upload can briefly get a mismatched `sniffy.js` /
`sniffy.wasm` pair (a reload fixes it).

## Limitations

- **Chromium only** (Web Serial/WebUSB); no Firefox or Safari.
- `sniffy.wasm` is ~20 MB uncompressed. Single-thread build, so no COOP/COEP headers are needed.
- **No worker threads**: there `QThread::start()` never calls `run()`. The measurement, math and FFT
  calculators (`MeasCalculations`, `MathCalculations`, `FFTengine`) therefore run one coalesced pass on
  the GUI thread from the event loop (`#if !QT_CONFIG(thread)`). New `QThread` code needs the same fallback.
- **No nested event loops**: `exec()`, static `QMessageBox`/`QFileDialog` abort the app. Done: error
  boxes, restart notice, licenses, session restore (auto). **Missing:** browser file import/export
  (sessions, arbitrary-waveform/pattern CSV import, datalog and frequency-analysis CSV export) and the
  `QMenu::exec` context menus in `widgetchart.cpp` and `widgetdisplay.cpp`.
- No `QTimeZone` on Wasm (guarded fallbacks in `qcustomplot`). QtCharts OpenGL series render black, so
  the plot is software-rendered; real-time performance with full scope captures is **not measured**.
- Not available in the browser: agent bridge (MCP), installer self-update.
- Flashing: unknown MCUs, TrustZone-enabled U5, read-protected chips and firmware larger than flash are
  refused with a pointer to the desktop app (RDP regression stays desktop-only).
- A V2-1 Nucleo (PID `0x374b`) on Windows may need a WinUSB driver on interface 0. Linux needs a udev
  rule for `0483:*`.
- Web Serial and WebUSB need a user click for the first device chooser.

## Verification status

| Verified | Not verified |
|---|---|
| Wasm build and full GUI in Chromium | Web Serial throughput, loss and latency at 921600 baud on a real board |
| Web Serial bridge against the simulator | Live scope rendering speed in the browser |
| ST-Link V3 interface claim + `GET_VERSION` on hardware | Flashing on **any** real board from the browser |
| Scope draws correctly and speed is fine on a real board (user test) | Download-and-flash through the UI with a real login |
| Node tests of the flasher against simulated ST-Link and flash controllers (all 7 boards), including F303/V2-1 detach | PHP changes against WordPress (only `php -l` checked) |
| Mass Erase and Install/Flash start through the UI with the mock ST-Link | Linux, macOS, ST-Link V2-1 |
| Measurement/math/FFT calculators emit results in headless Chrome (synthetic data) | Voltmeter and scope measurements in the browser on a real board |

## Next steps

1. Hardware-test flashing, in this order: G474RE on the STLINK-V3 board, then U575ZI and C562RE
   (direct writes, option bytes), then a V2-1 board (F303RE/F401RE/F446RE/L476RG). Check the deviations
   from the desktop code: G4 via the L4 loader, U5 with 16-byte writes, no U5 `PWR_CR1` tweak.
2. Verify login, device enrolment and the desktop app on a WordPress staging copy; then deploy.
3. Measure Web Serial at 921600 baud (loss, latency) and scope plot performance on real hardware.
4. Finish the browser file I/O (`QFileDialog::getOpenFileContent` / `saveFileContent`) and replace the
   `QMenu::exec` context menus.
5. Optional: brotli-precompressed `.wasm` and a Linux udev note in the user docs.
