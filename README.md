<img src="assets/sniffy-logo-git.png" alt="Sniffy" width="200" />

---

Sniffy is a powerful software-defined instrument interface designed for STM32 Nucleo boards. It transforms your Nucleo board into a versatile lab instrument, allowing you to capture signals, generate waveforms, and analyze data in real-time through a modern Qt-based interface.

Jump to official project website [sniffylab.com](https://sniffylab.com) for registration, downloads, user manuals and more.

<div align="center">
<img src="assets/device-welcome.png" alt="Sniffy showing a connected Nucleo board" width="900" />
</div>

</br>

*Note: This desktop application is open source. The firmware for the Nucleo boards is closed source. Flash it to the board from inside the desktop app. If that doesn't work, download the firmware binary from your account on the website. The free firmware includes the oscilloscope, voltmeter and arbitrary waveform generator. The advanced instruments and full performance need the licensed firmware.*

## Features

- **Device Detection**: Automatically detects connected STM32 Nucleo boards via ST-Link.
- **Real-time Visualization**: High-performance charting for signal analysis.
- **Module Support**: Configurable modules for Oscilloscope, Signal Generator, PWM, and more.
- **Frequency Analysis**: Two-input gain/phase sweeps with linear/logarithmic frequency and Vpp spacing, Bode plots, and CSV export on compatible hardware/firmware.
- **Cross-Platform**: Builds for Windows, Linux, and macOS (Apple Silicon).
- **Hardware Integration**: Full operational firmware for STM32 Nucleo boards available via commercial licensing (runs in restricted Demo mode by default). A free demo firmware (oscilloscope and signal generator with fixed limits) can be flashed without an account from Settings → Firmware, and the web app offers "Continue in demo" when sign-in is not possible.

### Extra oscilloscope channels (EX)

With compatible firmware, open **Oscilloscope > ADV > Extra channels** to
show CH5-8 on G474RE/F303RE or CH4-6 on L476RG/F446RE. Choose a pin for
each extra input in ADV, then enable the traces in the normal channel controls.
For example, on G474RE select PC2 for CH5 and enable CH5. Showing the controls
alone does not change acquisition. C562RE and U575ZI offer four fixed EX
channels without this switch; F401RE keeps its four-input scan.

Each timer tick starts all participating ADCs together. Each ADC samples its
original input first, then its extra input one conversion later. For phase
comparisons, prefer channels in the same group of original or extra inputs.
The board buffers samples locally before sending the capture. Enabling even
one extra trace reduces the maximum rate and available depth per channel.
Disable the last extra trace to return to ordinary sampling. As with the
original channels, switching an extra trace or its pin keeps the last capture
and history on screen until new data arrives.

## Installation

### Windows

1.  Download the installer from the [Microsoft Store](https://apps.microsoft.com/detail/9p0tbx4zs6tg).
2.  Run the installer. The application should install silently and then open. 
3.  **Drivers**:
	*   The application requires ST-Link USB drivers which should be installed automaticaly.
	*   If you have used your Nucleo board on this computer before (with STM32CubeIDE, Keil, etc.), the drivers are already installed.
	*   If the device is not detected, download and install the **STSW-LINK009** driver from [ST.com](https://www.st.com/en/development-tools/stsw-link009.html).

### macOS (Apple Silicon)

Download the `.dmg` from [Releases](https://github.com/Cortigile/sniffy/releases), open it, and drag `sniffy.app` to Applications. The DMG includes Qt, libusb, and the ST-Link chip definitions. License files are in the `licenses` folder on the disk image; mounting it does not require accepting a license dialog. The current build is arm64 only and is not Developer ID signed or notarized, so macOS Gatekeeper may block the first launch.

### Linux (Ubuntu/Debian)

1.  Download the latest Debian package (`sniffy-x.x.x-Linux.deb`) from the [Releases](https://github.com/Cortigile/sniffy/releases) page.
2.  Install the package using `apt` or `dpkg`:
	```bash
	sudo apt install ./sniffy-*-Linux.deb
	```
	*(Note: Using `apt` is recommended as it automatically resolves dependencies like `Qt`, `libusb`, and `libstlink`).*

#### Linux Permissions (udev rules)
To access the ST-Link device without `sudo` privileges, you must ensure the correct udev rules are installed.

If you installed the `stlink-tools` or `libstlink` package via your package manager, these rules might already be present. If you cannot connect to the device:
1.  Copy the stlink udev rules to `/etc/udev/rules.d/`. You can find standard rules in the [stlink-org/stlink](https://github.com/stlink-org/stlink/tree/master/config/udev/rules.d) repository.
2.  Reload the rules:
	```bash
	sudo udevadm control --reload-rules
	sudo udevadm trigger
	```

### In-App Updates

Use the in-app update button to download and install a newer release, then restart Sniffy.
Run the app as a normal user; only installation requests administrator authorization.

- **Windows:** Requires Windows PowerShell 5.1; installation uses the EXE installer by default.
- **Ubuntu/Debian:** Requires a DEB installation, `apt-get`, `pkexec`, and a desktop polkit agent. APT resolves dependencies but refuses package removals.

On failure, check logs in the application's local data `updates` directory. There is no automatic rollback;
use manual installation if automatic updates are unavailable.

## Usage

1.  **Connect Hardware**: Plug your STM32 Nucleo board into your computer via USB.
2.  **Launch App**: Open **Sniffy** from your desktop or start menu.
3.  **Connect**:
	*   Click the **Connect** button in the toolbar.
	*   Select your device from the detected list.
4.  **Operate**:
	*   Use the dashboard to enable/disable modules.
	*   Configure parameters (Frequency, Amplitude, etc.) in the settings panel.
	*   View real-time data on the main plot area.

</br>

<div align="center">
<img src="assets/scope-syncpwm-arbgen.png" alt="Oscilloscope capturing signals from the Sync PWM and Arbitrary Generator modules" width="900" />
</div>

## Flashing the Firmware

The Nucleo board needs the Sniffy firmware to operate as an instrument. There are two ways to get it onto the board:

1. **From the application (recommended)** — open **Settings → Firmware** and choose **Install / Flash** for licensed firmware (login required) or **Flash Demo** for the free demo. The shortcut at the bottom of the Device panel starts **Install / Flash** when signed in and **Flash Demo** when signed out. Both use ST-Link and show progress and a log in Settings.
2. **Manually (fallback)** — download the firmware binary for your board from your profile on [sniffylab.com](https://sniffylab.com), then flash it yourself: either drag-and-drop the `.bin` onto the Nucleo board (which appears as a USB mass-storage device in DFU mode) or use [STM32CubeProgrammer](https://www.st.com/en/development-tools/stm32cubeprogrammer.html).

## Architecture

The desktop application drives the STM32 Nucleo board over a serial protocol, while an optional AI agent can control the same instrument modules through an MCP bridge.

<div align="center">
<img src="assets/system-diagram.png" alt="Sniffy system architecture" width="640" />
</div>

## Documentation

- English user manual source: [sniffy/docs/USER_MANUAL_en.md](sniffy/docs/USER_MANUAL_en.md)
- Czech user manual source: [sniffy/docs/USER_MANUAL_cs.md](sniffy/docs/USER_MANUAL_cs.md)
- Manual image assets: [sniffy/docs/assets/images/README.md](sniffy/docs/assets/images/README.md)
- Generated public PDF is published by GitHub Actions to `sniffylab.com/documents/manuals/sniffy-user-manual-cs.pdf`
- Generated public PDF is published by GitHub Actions to `sniffylab.com/documents/manuals/sniffy-user-manual-en.pdf`

## Building from Source

### Prerequisites
- Qt 6.2 or later
- CMake 3.21+
- Ninja (optional, but recommended)
- **Linux**: `libusb-1.0-0-dev`, `build-essential`, `pkg-config` and ST-Link. To match the [Linux release build](.github/workflows/release.yml), build its pinned `stlink-static` target and export `SNIFFY_STLINK_LIBRARY` pointing to the resulting `lib/libstlink.a` before configuring Sniffy. Do not pair the bundled headers with the older `v1.8.0` library: the `stlink_t` layouts differ.
- **macOS**: Xcode Command Line Tools, Qt 6.7 or later (with Qt Charts and Qt Serial Port), and `brew install libusb pkg-config stlink ninja`. Use the pinned ST-Link revision from the [macOS workflow](.github/workflows/macos-build.yml) to reproduce the release build.

### Build Steps

```bash
git clone --recursive https://github.com/Cortigile/sniffy.git
cd sniffy
cmake -S sniffy -B build
cmake --build build
```

On macOS, point `CMAKE_PREFIX_PATH` at your Qt installation if CMake does not find it. For a Release build, run `(cd build && cpack -C Release)` to create a self-contained DMG. In GitHub Actions, **Build macOS installer** can also be run manually to download a test DMG without publishing a release.

For updater regression tests, see [tests/README.md](tests/README.md).

## License

Software Interface: Sniffy software is open-source and licensed under the **GNU General Public License v3.0** — see [LICENSE.txt](LICENSE.txt) for details.

Firmware: The accompanying instrument firmware for STM32 Nucleo boards is proprietary / dual-licensed. A commercial firmware license is required for full, unrestricted hardware functionality beyond the free demo mode.

### Third-Party Libraries

This project uses the following third-party libraries:

| Library | License | Source |
|---------|---------|--------|
| [libusb](https://libusb.info) | LGPL-2.1 | [github.com/libusb/libusb](https://github.com/libusb/libusb) |
| [stlink](https://github.com/stlink-org/stlink) | BSD-3-Clause (C) 2020 stlink-org | [github.com/stlink-org/stlink](https://github.com/stlink-org/stlink) |

Full license texts are available in the [sniffy/third-party-licenses](sniffy/third-party-licenses/) folder.
See [sniffy/THIRD-PARTY-NOTICES.md](sniffy/THIRD-PARTY-NOTICES.md) for complete attribution details.
