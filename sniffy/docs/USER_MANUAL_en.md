# Sniffy User Manual

> This manual is based on the available code, UI, and documentation in the Sniffy repositories as of May 24, 2026.
>
> Scope: covers the Sniffy desktop application, device connection, login, firmware, session, measurement and generation modules, and optional advanced automation via Agent Bridge and sniffy-mcp.

![I am Sniffy the Squirrel, and I will be your companion](assets/images/low_poly_squirrel.png){.manual-scale--90}

## Legal Disclaimer and Copyright

The product is created, managed, and provided by Cortigile, s.r.o.

© 2026 Cortigile, s.r.o. All rights reserved.
No part of this document may be reproduced without the consent of the authors. Product or technology names mentioned in the text (e.g., STM32, Windows, Linux) may be registered trademarks of their respective owners.

**Disclaimer:** This software and the related tool firmware are provided "as is", without any warranties. The authors are not liable for any damages caused to your hardware, connected devices, measured circuits, or computer as a result of using these tools. Working with measurement equipment and non-isolated interfaces requires professional caution from the user.

## Important Safety Warnings

This manual describes working with a device that directly interacts with external electronic and electrical circuits:

- **Galvanic isolation:** Standard STM32 Nucleo development boards connected via USB *do not* have measurement circuits galvanically isolated from the computer. Incorrect connection of probes or introducing external overvoltage to the inputs can destroy the microcontroller, USB port, or the entire computer.
- **Voltage and load limits:** Ensure that you do not exceed the maximum allowed voltage on the measurement input pins (typically max. 3.3V, or up to 5V for tolerant pins according to the documentation of the specific MCU). Also, ensure compliance with the maximum current draw on the used jumper wires and pins when generating and switching voltage (Voltage source, Arb. generator, etc.).
- **Short circuits and overloads:** Avoid short circuits when connecting generating outputs to inputs or measured power supplies. If you are unaware of the circuit's potential, disconnect the pins and probes first.

Before use, always verify the pinout and specifications of the respective Nucleo board in the first tab of the *Device* module.

## 1. What is Sniffy

Sniffy is a desktop application for STM32 Nucleo boards that turns connected hardware into a laboratory instrument with multiple modules. Depending on the uploaded firmware and the capabilities of the specific board, it can primarily:

- recognize the connected board and display its parameters,
- work as an oscilloscope,
- measure frequency, period, and time intervals,
- measure voltage and log it into a file,
- generate synchronous PWM,
- generate analog waveforms,
- generate digital patterns including UART, SPI, and I2C scenarios,
- set analog DC outputs,
- save and restore the working session,
- control the application from an external AI/scripting client.

Not all functions must be active on every board. Upon connection, the application reads the device configuration and accordingly makes only compatible modules and parameters accessible.

### How the manual is written

This manual is intentionally written practically:

- the names of buttons and pages correspond to what the user actually sees in the application,
- it first explains the standard workflow and only then adds more advanced details,
- it relies on screenshots for important parts,
- where options differ by specific board, it states so openly instead of making general promises.

### Who it is for

This manual describes only the functions and use cases associated with the Sniffy device. It is not a general tutorial for laboratory instruments and assumes more experienced users.

It therefore intentionally does not discuss absolute basics, such as the general theory of oscilloscope triggering modes or the behavior of MCU peripherals. Furthermore, Sniffy runs on various single-chip MCUs, so some functions are inherently a compromise between the instrument's capabilities and the limited performance of the specific hardware.

### Terms used

- board: the physical STM32 Nucleo board connected to the computer,
- module: one functional part of the application, for example, Oscilloscope or Voltmeter,
- session: the saved layout of windows and module settings,
- pinout: the graphical representation of the board's pins and their functions,
- demo mode: a restricted mode where the device does not run in a fully verified state.

## 2. What you will need

### Hardware

- a compatible STM32 Nucleo board with Sniffy firmware flashed,
- a USB connection to a PC,
- depending on the module used, a connected measured or generated circuit.

### Software

- Windows or Linux,
- the installed Sniffy application,
- on Windows, the ST-Link driver, if not already in the system,
- an internet connection for firmware downloads and a sniffylab.com account for licensed firmware.

### Drivers and permissions

- Windows: if you have ever used STM32CubeIDE, Keil, or other ST tools on your PC, you likely already have the ST-Link driver.
- Windows: if the application does not find the board, install STSW-LINK009 from the ST website.
- Linux: udev rules for ST-Link must be set up for access without sudo.

### Overview of boards in this build

The application and its configuration assets currently have at least these board variants prepared:

- Nucleo-C562RE,
- Nucleo-F303RE,
- Nucleo-F446RE,
- Nucleo-G474RE,
- Nucleo-L476RG.

This does not automatically mean that every one of these boards will have the same modules or the same limits in all builds. This is always determined by the actual uploaded firmware and the configuration that the device passes to the application upon connection.

## 3. Installation and first launch

### Windows

1. Download the current application installer.
2. Complete the installation using the standard wizard.
3. Connect the Nucleo board via USB.
4. Launch Sniffy.

### Linux

1. Install the application's distribution package.
2. Ensure your user has access to USB debug devices (recommended one-time setup):

  ```bash
  sudo usermod -aG plugdev $USER
  ```

  Then log out and log in again.

3. Verify access to ST-Link without sudo.

  ```bash
  st-info --probe
  ```

  If `st-info` is missing, install it:

  ```bash
  sudo apt install stlink-tools
  ```

  If the board still does not appear, unplug and reconnect it after login.
4. Connect the board and launch Sniffy.

### What happens after the application starts

- the application initializes themes and the main window,
- upon launch, it begins searching for available devices,
- if only one suitable device is available, it may connect to it automatically,
- displays the left module panel,
- prepares the login and settings dialog,
- initializes the DeviceMediator, which handles device scanning, opening communication, and loading modules,
- offers connections based on available boards,
- upon connection, it may offer to restore the last session for the specific device.

Manual scanning can be triggered at any time using the Scan button in the Device module.

![First launch of the application with the Device module, available devices and Connect and Scan buttons](assets/images/fresh_connect_view.png)

## 4. Orientation in the main window

The main window is divided into two main areas.

### Left panel

- contains buttons for individual modules,
- can be toggled between wide and narrow mode,
- displays the application version at the bottom,
- contains the login status,
- contains a footer with buttons to narrow the menu and open settings.

### Right workspace

- displays individual modules in dock widgets,
- upon opening a module, its specific UI is displayed in it,
- the layout can be moved and saved into a session,
- popup messages may appear here upon changes or errors.

### Important UI behavior

- modules are not loaded hardcoded, but according to the device's capabilities,
- some modules may be blocked due to pin conflicts,
- after flashing firmware or changing the login, the application may reopen the device automatically,
- after changing a theme, a notification may appear suggesting that restarting the application is advisable.

### List of modules and their states

Every Sniffy firmware offers several functions similar to standard laboratory instruments. In the application, these functions are represented as modules. The list of available modules is displayed after a successful connection and may vary depending on the board, MCU, and uploaded firmware.

By clicking an item in the left list, you open the module or toggle its state. Typically, you may encounter these states:

- OFF (empty - without an icon): the module is stopped and inactive; click to open and start it.
- ON ![](../graphics/common/status_play.png){.manual-icon-inline}: the module is active, running, and its window is displayed.
- ON HIDN ![](../graphics/common/status_play_hidden.png){.manual-icon-inline}: the module is active and running, but its window is hidden.
- IDLE ![](../graphics/common/status_pause.png){.manual-icon-inline}: the module is active, but currently not executing anything.
- IDLE HIDN ![](../graphics/common/status_pause_hidden.png){.manual-icon-inline}: the module is active, but currently not executing anything and its window is hidden.
- LOCK ![](../graphics/common/status_locked.png){.manual-icon-inline}: the module cannot be opened because the required resources are used by another module.
- PEND (animated circle): waiting for an event: the module is waiting for the completion or confirmation of some action.

The LOCK state typically applies to shared resources, such as timers, ADCs, or shared memory.

![Left menu with available modules and their current states](assets/images/modules_list_menu.png){.manual-image--panel .manual-scale--85}

### Module windows

Each module opens in a new dockable window. You can adjust the layout inside the main window, or undock individual modules as separate windows. Docking and undocking work identically to standard desktop applications in Windows, including control via the top right part of the window header.
Right-clicking a module title bar does not open a menu. Open modules from the left panel.

![Layout with multiple docked module windows inside the main window](assets/images/dock_windows.png)

![Same layout with undocked module windows](assets/images/undock_windows.png)

### Controls and value input

The GUI uses a small set of unified controls that repeat across modules. Buttons, tabs, and standard switches are intentionally designed simply, so it is mainly the more specific input elements that are worth describing.

<div class="manual-image-stack">
  <table class="manual-image-grid">
    <tr>
      <td><img class="manual-scale--75 manual-image manual-image--standard" src="assets/images/combo_control_return.png" alt="Combo control for changing value" /></td>
      <td><img class="manual-scale--75 manual-image manual-image--standard" src="assets/images/combo_control.png" alt="Combo control for changing value" /></td>
    </tr>
  </table>
</div>

#### Text or numeric input

In some fields, you can type text or numbers directly. Decimal values accept both the local separator and the period/dot, so Czech and English inputs work identically. Numbers can also be written with abbreviated multiplier units, for example, 9.9k, 9k9, and 9900 can represent the same valid value.

![Text input with direct value and unit entry](assets/images/textbox_entry_units.png){.manual-scale--60}

#### Rotary knob input

The rotary knob input is one of the most used controls in Sniffy. There are two basic variants: one works with fixed options, and the other allows setting an arbitrary numeric value.

- buttons: increase or decrease the value,
- selection: switches the base unit or chooses a value from predefined options,
- text value: for a numeric dial, it can be overwritten directly,
- dial: it can be controlled by the mouse wheel for fast, fine changes or by dragging the mouse for larger leaps.

When dragging the mouse, the change in value depends on the direction and distance from the diagonal axis, making it a fast way to get to the rough range and then fine-tune the value.

![Rotary knob control with mouse interaction](assets/images/rotary_knob_control.png){.manual-scale--50}

#### Common graph controls

Some modules use a common interactive graph, so the same minor controls repeat in, for example, the Oscilloscope, FFT view, Sync PWM, or in the generators.

- in the top right corner of the graph is a small circle for adjusting the grid prominence; with each click, the grid opacity increases by another step, and after reaching 100%, the next click returns it to 0%, so the grid can be completely hidden or, conversely, displayed as prominently as possible,
- in the bottom right corner of the graph is the data curve thickness control; clicking it cyclically switches between three data series widths: narrow, medium, and wide.

## 5. Device connection

### Connection procedure

1. Connect the board via USB.
2. Open the Device module.
3. Press Scan if the board does not appear automatically.
4. Select the found device from the list.
5. Press Connect.

### What the application does after connection

- opens communication with the board,
- resets the device to a known state,
- reads the board's MCU ID and checks firmware protocol compatibility,
- selects a valid token before sending the user identity and token to the device,
- waits for token confirmation or demo mode,
- loads the device configuration and prepared modules,
- optionally offers to restore the last session for the given board.

A valid cached Full (`FU`) or Extended (`EX`) token is sent immediately, even offline; renewal for
this board runs in the background. Valid tokens saved by older versions without a recorded license
tier also keep working. If a signed-in account has only a demo token, an expired token, or no token,
the application waits up to **2 seconds** for a board-aware renewal. A prompt paid reply is used in
the first handshake, without a demo connection or extra reset. Otherwise, demo setup starts and the
same request continues in the background. This budget does not include board detection or the
firmware's token acknowledgement. Signed-out users connect in demo immediately, without automatic
renewal or a browser-login prompt.

If a renewal arrives after the token was sent, the current handshake finishes first. A changed
license tier (including Full/Extended changes or a downgrade to demo) is applied with one reopen;
an unchanged tier on the same account does not require one. Changing accounts also reopens the board
to send the new identity. Server denials, such as a device enrollment limit, are
reported as errors rather than treated as demo grants.

### Demo mode

If the firmware returns confirmation in demo mode, the application displays a "Running in demo mode" message. This is important mainly in situations where:

- the device does not have a valid license verification,
- the token was not accepted,
- some functions are meant to be restricted or inactive.

### Demo firmware (no account needed)

Anyone can flash the free **demo firmware** without logging in: **Settings → Firmware → Free demo firmware (no login) → Flash Demo**.
It is a separate build that contains only the oscilloscope (1 MSPS, 10k samples) and the signal generator (100 kS/s, 1k samples); on the
Nucleo-F401RE only the oscilloscope is available. All other modules answer as "not supported", like on a board that does not have them.

When the application connects to demo firmware it recognizes it automatically (the board reports `FLAV:DEMO`), shows
"Demo firmware connected" and does **not** send a token, enroll the board on the server, wait for a renewal or reopen the connection.
While the board is connected, **Device → System Info** shows **Demo firmware** below the FW version.
Logging in later does not change this; to unlock all instruments flash the licensed firmware (**Install / Flash**) while logged in.
The web app offers the same: if the website login fails, choose **Continue in demo** on the start screen.

Downloading demo firmware is recorded on the server only as an anonymous counter (no account, no IP address).

### Device module

The Device module is the first and key module. It displays:

- a list of available devices,
- Connect and Scan buttons,
- information about the device, firmware, and protocol,
- pin mapping for active modules,
- graphics of the board and its pinout,
- a firmware shortcut at the bottom of the panel that opens **Settings → Firmware** and starts the install for your login status (see section 8).

### Switching between board image and pinout

In the Device module, you can switch from the standard view to the pinout by right-clicking the board image. The same right-click in the pinout returns you to the board image. If the application has a vector pinout available, it displays it directly with the active pin functions according to the enabled modules.

In the vector pinout, the view can be zoomed in or out with the mouse wheel. Holding the left mouse button and dragging pans the pinout. A double-click restores the default zoomed-out view, in which the pinout is adapted to the panel size.

This is practical mainly when verifying conflicts between modules and when wiring probes, generators, or digital lines.

### How to tell that the device is truly ready to work

Under normal conditions, the device is considered ready to work when:

- in the Device module, you see the specific board name instead of an empty or scanning state,
- the module list matches the connected hardware,
- Device displays specifications and the pinout instead of the default image without a device,
- the application does not repeatedly throw error messages after connection,
- for protected workflows, you have a valid login, or you are at least consciously working in demo mode.

### How to read pin names in the application

The pin names you see in the Device module and in the descriptions of individual modules are not hardcoded from the manual text, but come from the device configuration and specification.

In practice, this means:

- the same module can have different pins on different boards,
- the number of channels can vary by board,
- a pin marked with a dash or a missing item usually means that the given output or input is not available for the current combination,
- the safest approach is always to follow what the current pinout in the Device module shows, not an older screenshot from a different board.

![Device module after connection with pinout and routing of active functions](assets/images/pinout_routing.png)

## 6. Login and licenses

Login is handled by a separate login dialog and server authentication on sniffylab.com. The desktop application does not work directly with a password; instead, it opens the login in a browser.

### How the login works from the user's perspective

1. Click on the login status at the bottom left.
2. Enter your email.
3. Click Check Login.
4. If you are not yet verified, the application opens the default browser and redirects you to the login on sniffylab.com.
5. After successful login, the application automatically continuously checks the status and saves the token.

### What the dialog displays

- text field for email,
- link for registration on sniffylab.com,
- status message,
- Check Login button,
- Close button,
- upon a valid login, also a Logout button.

### Token validity

- the token is issued for 1 week,
- the application stores its validity locally,
- if the session expires, installing licensed firmware requires a new login. **Flash Demo** remains available.

A network failure does not extend the cached expiry, and expired paid tokens are never sent to the
board. Logging in without a board on the same account does not replace or extend a still-valid paid
board-use token. Tokens remain per account; each newly connected MCU is still checked for enrollment.
The locally saved license tier only guides connection timing; firmware still verifies access.

### When the login is important

- when downloading licensed firmware from the server,
- when restoring sessions linked to a licensed device,
- during the handshake between the application and firmware, if the device requires verification.

![Login dialog for unknown or unverified user](assets/images/login_unknown_user.png){.manual-scale--80}

![Login dialog for already logged-in user with saved token](assets/images/login_logged_in.png){.manual-scale--80}

## 7. Application settings

The settings dialog has four tabs: General, Appearance, Firmware, and About.

### 7.1 General

In the General section, you will find session management.

#### Restore session after startup

There are three options:

- No: the session does not restore automatically after connection,
- Always ask: the application will ask whether to restore the last session for the specific device,
- Yes: the session is restored automatically.

#### Smart session layout and geometry

Options:

- Off: upon loading the session, the saved position and dimensions of the window are also restored,
- On: the application will attempt to keep the current window location and use only the appropriate size and layout.

#### Session

Buttons:

- Save: saves the current session into a JSON file,
- Load: loads a previously saved JSON session.

### 7.2 Appearance

The Appearance section allows selecting the application theme. In the current code, the following themes are prepared:

- Dark,
- Light,
- Dawn,
- Greenfield,
- MS-DOS,
- Ember,
- Sniffy Dark (dark theme in the colors of the sniffylab.com website),
- Sniffy Light (light theme in the colors of the sniffylab.com website).

The desktop application starts with Dawn; the browser version starts with Sniffy Dark.

After changing the theme, the application may warn that a restart is advisable for the new look to take effect consistently.

### 7.3 Firmware

The Firmware section contains:

- **Install / Flash** for licensed firmware (disabled when signed out),
- **Flash Demo** for demo firmware, with or without a login,
- progress bar,
- operation progress log,
- Mass Erase button.

The choice of the firmware source is present in the internal implementation, but is hidden in the current UI. From the user's perspective, the firmware update works as a single intelligent action: the application itself decides whether to use a compatible local cache or download new firmware.

### 7.4 About

The About section contains:

- application version,
- link to the overview of open-source notices,
- Third-party licenses button.

![Settings dialog on the General page with session management](assets/images/settings_dialog_general.png){.manual-scale--80}

![Settings dialog on the Appearance page with a list of themes](assets/images/settings_dialog_appearance.png){.manual-scale--80}

## 8. Firmware update

The firmware update is designed to be as simple as possible for the user, yet secure against incompatible versions.

### Typical workflow

1. Log in for licensed firmware. Skip this step for demo firmware.
2. Open Settings.
3. Go to Firmware.
4. Click **Install / Flash** or **Flash Demo**.
5. Monitor the progress bar and log.
6. After completion, let the application reopen the device or reconnect the board manually.

The Device shortcut does steps 2–4 in one click:

- Signed in: **Find device and flash / update firmware** starts **Install / Flash**.
- Signed out: **Find device and flash demo firmware** starts **Flash Demo**, replacing the firmware currently on the board.

### What the application checks in the background

- connection to ST-Link,
- MCU UID and MCU type,
- availability of the latest firmware manifest,
- firmware compatibility with the desktop application version,
- protocol compatibility,
- user login validity for licensed firmware,
- availability of a locally cached compatible binary.

### Important features

- licensed firmware is cached and bound to the specific MCU UID,
- demo firmware is cached per MCU model,
- a compatible local cache can be used instead of a new download,
- incompatible or missing firmware metadata is rejected by the application.

### Mass Erase

Mass Erase:

- erases the firmware from the device,
- uses ST-Link outside the normal communication path,
- after completion, disconnects the device from the regular application,
- should be used only when you truly need a clean state.

> Warning: Mass Erase is a destructive operation. After its completion, the Sniffy firmware will not be functional on the board until you flash it again.

![Settings dialog on the Firmware page with flashing and progress log](assets/images/settings_dialog_flash.png){.manual-scale--80}

## 9. Modules overview

| Module | Purpose | Typical Use |
| --- | --- | --- |
| Device | board and pinout information | device selection, pin checking |
| Oscilloscope | analog signal acquisition | waveform measurement, trigger, FFT |
| Counter | precise frequency and time measurement | HF, LF, ratio, intervals |
| Voltmeter | voltage measurement | monitoring DC/AC values, logging |
| Sync PWM | synchronous PWM outputs | motor control, time-bound PWM |
| Arb. generator | analog waveforms | sine, sawtooth, square, custom data |
| PWM generator | PWM generation via generator variant | PWM with supplementary parameters |
| Pattern gen. | digital patterns and protocols | UART, SPI, I2C, coding |
| Voltage source | DC voltage outputs | reference, bias, testing |
| Bus | I2C and SPI controller or passive listener | scan, exchange data, log traffic (G474RE, EX) |

### Not every board offers the same modules and limits

The module overview above is intentionally general. In practice, differences between boards mainly include:

- the number of available channels,
- the specific pins assigned to individual functions,
- the maximum frequency,
- the memory size for acquisition or generation,
- the availability of special modes.

Therefore, it is always a good idea to open the Device module before starting work on a new board and check:

- the number of channels,
- the pin list,
- maximum values,
- any restrictions or conflicts between modules.

## 10. Oscilloscope module

The Oscilloscope is the richest module in the application. It is divided into five tabs: Set, Meas, Cursors, Math, and Adv.

### 10.1 Set tab

In the Set tab you configure:

- time base,
- pretrigger,
- active channels CH1 to CH4 (and, on boards that support it, extra channels CH5 to CH8),
- trigger mode: Auto, Normal, Single, Stop,
- trigger edge: rising or falling,
- trigger channel,
- trigger level,
- memory policy,
- vertical scale and offset for the selected channel,
- math channel operations.

### 10.2 Meas tab

The Meas tab adds measurements over data. At least these variables are available:

- RMS,
- RMS-AC,
- Mean,
- Min,
- Max,
- Peak-to-peak,
- Frequency,
- Period,
- Duty,
- High,
- Low,
- Phase,
- Clear all.

Peak-to-peak is the difference between the highest and lowest samples in the
capture, even if the entire waveform is below zero. Frequency, period, and duty
show **N/A** if no complete cycle is detected in the capture.

### 10.3 Cursors tab

Allows working with cursors in the time and amplitude domains. The following are available:

- horizontal cursors A and B,
- vertical cursors A and B,
- cursors for the FFT view as well,
- selection of the cursor type and assigned channel.

After enabling cursors, drag either cursor line directly on the plot with the left
mouse button. The cursor controls and readings update while dragging. Time/frequency
cursors move left/right; amplitude cursors move up/down. This also works in FFT and
XY views, with the selected channel's voltage scale and offset taken into account.
Drag away from cursor lines to pan as before; mouse-wheel zoom is unchanged.

### 10.4 Math tab

Math allows two types of work:

- symbolic calculation over channels,
- FFT.

In the FFT part you can configure:

- input channel,
- window type,
- display method,
- FFT length,
- vertical scaling.

### 10.5 Adv tab

In the Advanced section, you can configure:

- resolution,
- custom sampling frequency,
- custom data length,
- working mode including XY display,
- selection of X and Y axes in XY mode.

#### Custom voltage range

Under **Voltage range**, enter **Vmin** and **Vmax** in volts (in 1 mV increments)
and select **Custom**. In Custom mode, confirm edits by pressing Enter or leaving the field.
Starting with the next capture, the lowest ADC code maps to Vmin
and the highest to Vmax on every channel. The plot, measurements, math, FFT, and cursors
use the resulting voltages. Captures already in history keep their original range.
Select **Firmware** to go back to the range reported by the board. The vertical **Shift**
in the Set tab runs from -1 to +2 times the voltage span (`Vmax - Vmin`). If the span shrinks,
offsets outside those limits are clamped. Activation of the custom range is not saved and
does not change the physical ADC range or the permitted input voltage.

#### Acquisition history and signal averaging

The **Adv** tab retains the latest **128 complete raw acquisitions** in desktop memory.
Use **Previous**, **Next**, or the history slider (oldest on the left) to inspect a capture.
The **<** and **>** buttons to the right of the top signal-position slider provide the same
Previous/Next navigation without opening **Adv**. They are disabled at the ends of the history.
The label immediately before these buttons shows the displayed capture number / total stored
captures (for example, **3/12**, or **0/0** before the first capture). It adds **(stopped)**
whenever acquisition is stopped, including history browsing and completion of a single capture.
Browsing pauses acquisition and displays the selected raw waveform, including its original
sampling rate and time base. Measurements, math, cursors, and FFT operate on the displayed
capture. **Live** returns to the newest capture and resumes the current trigger mode.
For Single mode, Live arms one new acquisition. Captures already in transit after pausing
do not replace the selected history entry.

Set the **Averaging** switch to **On** and use the window slider to choose
**2-128 captures** to reduce random noise. The selected count is shown above the slider.
Live waveforms, measurements, math, and FFT use the point-by-point arithmetic mean of the
most recent compatible captures; the Average indicator shows the actual and requested counts
while the window fills. History always preserves and displays the raw captures.
Use a stable trigger and a repetitive signal: averaging unaligned or changing signals can
blur edges or hide intermittent events.

Averaging resets when sampling frequency, memory length, resolution, channel count,
pretrigger, or trigger settings change, and when received capture geometry changes.
Existing history remains available, but captures from before a reset do not enter the new
average. History and averaging are session-only and are not saved with layouts.
Large captures increase desktop memory usage; the oldest capture is discarded at the limit.

### Typical workflow

1. Open Oscilloscope.
2. Turn on the desired channels.
3. Set the time base and trigger.
4. Monitor the waveform on the graph.
5. Add measurements or FFT as needed.

### What to watch out for

- not all combinations of channels and memory lengths are suitable for FFT,
- an erroneous mathematical expression leads to an invalid math trace,
- XY mode only makes sense with two valid channels,
- acquisition range and speed depend on the hardware.

![Oscilloscope in normal mode with active channels and Set tab](assets/images/scope_welcome_view.png)

![Oscilloscope in advanced use with extended mathematical functions](assets/images/scope_math_extension.png)

## 11. Counter module

The Counter is divided into four measurement modes: HF, LF, Ratio, and Intervals.

### HF

Use for high-frequency measurements. You typically configure:

- the measured variable Frequency or Period,
- averaging or error display behavior,
- gate time.

### LF

Use for slower signals. Usually available:

- channel selection,
- Frequency or Period,
- number of samples,
- multiplier selection,
- duty cycle display.

### Ratio

Suitable for the ratio of two frequencies or related inputs. The number of samples and the stability of the reference input are primarily important.

### Intervals

Use for measuring the time between two events. You configure:

- the order of events,
- edges A and B,
- timeout.

### Typical workflow

1. Open Counter.
2. Select the mode.
3. Configure the channel or measurement parameters.
4. Start the measurement.
5. Monitor the main value and the history.

### Notes

- available maximums depend on the board,
- interval measurement has a timeout up to hour values,
- poor signal quality or an unsuitable input can result in unstable readings.

![Counter module in HF mode with main value, history and controls](assets/images/counter_hf_mode.png){.manual-scale--95}

## 12. Voltmeter module

The Voltmeter is built on the same acquisition base as the oscilloscope and therefore shares resources with it. By default, the ADC samples at 5 ksps over two 50 Hz mains periods (200 samples, 40 ms). The displayed value corresponds to the average of the measured signal.

- It is possible to display the min/max measured values or the voltage ripple and its frequency.
- Vdd is sampled once every N samples to allow continuous calibration of the measurement.
- With a higher number of samples for averaging, Vdd is sampled over a longer period and the resulting accuracy is usually better.
- Periodic Vdd sampling can be skipped by turning on the Fast mode. An initial Vdd calibration is always performed, including in Multimode.

The Voltmeter has three tabs: Control, Data log, and Adv.

### Control

In the Control section you can:

- turn individual channels on or off,
- choose Normal sampling or Multimode to scan multiple available inputs per ADC channel,
- toggle Speed between Normal and Fast,
- set averaging from 1 to 64 samples,
- select the display method for supplementary data: Min/Max, Ripple, or None,
- monitor current Vcc,
- monitor continuous progress.

Normal channel enables and Multimode input selections are remembered independently when switching modes or reopening the module, and are included in saved sessions.

The Consolidated view has two small icons to the left of the channel labels. Open the history icon to set **History samples**
from 100 to 1000 or use **Clear history** to clear all consolidated traces and restart the
sample axis without changing the current readings or the separated displays' histories.
The history length is included in the saved session layout. These controls also apply in Multimode.

### Adv

- Select the local mains frequency: **50 Hz** (default) or **60 Hz**.
- Select **1, 2, 4, or 8 periods** per capture; the default is **2**.
- Select **Coarse (5 kHz)** or **Fine (50 kHz)** ADC sampling; the default is Slow.

Period options that exceed the connected board's capture memory are disabled automatically according to the active channels and sampling settings. If the current period count no longer fits, it is reduced to the largest available option.

The sample count is the sampling rate multiplied by the number of periods and divided by the mains frequency, rounded to the nearest sample. This integrates over approximately whole mains periods to reduce mains interference. These settings apply to both Normal and Multimode acquisitions, take effect on the next configured capture, and are saved with the session. They are separate from Control's Speed setting, which controls periodic Vdd recalibration. Reference calibration retains its own 5 kHz sampling.

### Data log

In the Data log section you can:

- select the file for recording,
- see the path to the selected file,
- start and stop logging.

Recording runs into a standard CSV file. The datalog contains the date and time the sample was taken, the corresponding Vdd, and the measured values of the individual channels.

### What is saved

The log contains at least the following on each line:

- sample index,
- date,
- time with milliseconds,
- current Vdd,
- individual channel values.

### Typical workflow

1. Open Voltmeter.
2. Turn on the necessary channels.
3. Set the averaging and display mode.
4. To log, go to Data log.
5. Select a file and press Start.

### Notes

- you cannot start logging without a selected file,
- the file is overwritten upon a new log start,
- measurement quality depends on the stability of the reference and the wiring.

![Voltmeter with multi-channel measurement and Vcc display](assets/images/voltmeter_view.png){.manual-scale--80}

![Voltmeter during active data logging](assets/images/voltmeter_active_logging.png){.manual-scale--80}

<div class="manual-table-half" markdown="1">

| sample ID | date | time | Vdd | Voltage CH1 | Voltage CH2 | Voltage CH3 | Voltage CH4 |
| --------- | ---------- | ------------ | ----- | ----------- | ----------- | ----------- | ----------- |
| 0 | 01.04.2021 | 11:39:59.611 | 3.323 | 0.0682914 | 0.0686606 | 0.209109 | 1.4729 |
| 1 | 01.04.2021 | 11:40:00.736 | 3.323 | 0.0718227 | 0.0728447 | 0.222619 | 1.57114 |
| 2 | 01.04.2021 | 11:40:01.541 | 3.323 | 0.0695935 | 0.06956 | 0.221218 | 1.57103 |
| 3 | 01.04.2021 | 11:40:01.874 | 3.324 | 0.0687527 | 0.0712899 | 0.223016 | 1.57208 |

<div class="manual-caption">Example of the output CSV datalog from the Voltmeter module</div>
</div>

## 13. Sync PWM module

Sync PWM is used for synchronous PWM outputs on multiple channels.

### Main functions

- frequency for individual channels,
- duty cycle,
- phase,
- toggling channels on and off,
- waveform preview in the graph,
- equidistant phase distribution,
- depending on the hardware variant, also inverting or dependent channels.

### When it comes in handy

- synchronous multi-channel PWM,
- time-bound control signals,
- experiments with phase shift.

### What to watch out for

- some boards may have linked or shared channels,
- for dependent channels, not all controls may be active,
- the actual frequency range and precision are determined by the hardware.

![Sync PWM module with multiple channels and waveform preview](assets/images/syncpwm_view.png){.manual-scale--85}

## 14. Arb. generator and PWM generator modules

There are two related generator variants in the application.

### Arb. generator

Used for analog or custom waveforms.

#### Generation principle

The generator uses timers, DMA, and a DAC to generate the analog signal directly via hardware. The signal is represented in memory as an array of samples, and with each timer overflow, the next sample is sent to the DAC.

- This approach requires practically zero MCU processor time.
- DDS is not used here because it would consume CPU time.
- DACs in MCUs have limited capabilities in terms of maximum generation speed and output current.
- When the signal approaches the supply voltage or GND, it can be distorted because the DAC output buffer cannot go completely to the range edges.

#### Main functions

- waveform shape: sine, sawtooth, square, arbitrary from a data file,
- frequency,
- amplitude,
- offset,
- phase,
- duty cycle for square waves,
- number of active channels,
- memory modes: Best fit, Long, Custom,
- software sweep,
- channel synchronization against CH1,
- loading a custom waveform file,
- progress during generation.

#### Signal graph

The graph shows how the waveforms will look when generated through the DAC. By default, one signal period is displayed, which is primarily useful for comparing shape, offset, and amplitude.

![Arbitrary generator with waveform controls and main signal preview](assets/images/arbgen_view.png){.manual-scale--85}

![Graph of the real DAC output of the generator](assets/images/arbgen_real_dac_out.png){.manual-scale--85}

#### Memory length

Due to the generation principle, the frequency cannot always be set perfectly accurately at full memory length because the MCU clock signal is divided by an integer. A more precise frequency can often be achieved precisely by adjusting the memory length.

The available modes are:

- Best Fit: the buffer length is adjusted so that the frequency error is as small as possible; the minimum length is usually limited to roughly a quarter of the maximum buffer,
- Long: the longest possible memory length for the given frequency is used,
- Custom: the user manually specifies the number of samples to generate.

#### Changing frequency on the fly

The output frequency can be changed even during generation. In this case, the memory length is locked and mainly the sampling frequency is altered. Therefore, changing the frequency is practical, but not always entirely precise.

The maximum frequency is limited by the maximum DAC sampling frequency and the memory length:

$$
f_{max} = \frac{f_{s,DAC}}{n}
$$

For example, with a maximum DAC sampling frequency of 2 MSPS and a memory length of 1000 samples, the maximum frequency of the output signal is approximately 2 kHz.

#### Frequency and phase synchronization

If you use multiple channels, the generator supports frequency synchronization with the CH1 channel. Depending on the GUI settings, phase can be synchronized simultaneously.

When changing frequency or during a sweep, it can happen (especially at higher frequencies) that the phase synchronization drifts slightly. If this occurs, it usually helps to turn the synchronization for the given channel off and back on.

#### Frequency sweep

The **Sweep** tab next to the channel tabs contains vertically arranged controls. CH1, CH2, and CH3 each have independent sweep enable, minimum/maximum frequency, time, scale, and mode settings. The CH2 and CH3 controls appear when the corresponding channel is available and enabled. The same controls are available in the PWM generator.

- **Linear** changes frequency in equal steps; **Exponential** changes it by equal ratios (logarithmic frequency spacing).
- **Saw** ramps from minimum to maximum, steps back to minimum on the next update, and repeats.
- **Up / down** ramps from minimum to maximum and back symmetrically, without a step at the turning points.
- **Sweep time (per leg)** is the time for one ramp. An up/down cycle takes twice this time.

Enable **Sync with CH1** in the CH2 or CH3 sweep section to make CH1 the master. This is the same frequency synchronization control as in the channel tab: the channel follows CH1's frequency and sweep, and its independent sweep controls are disabled without discarding their settings. Switching sync off restores independent control.

Sweep is implemented in software with frequency updates approximately every 50 ms. Synchronized channels use a shared firmware frequency update when their sample lengths match, preserving the existing phase-synchronization path and configured phase offsets. Independent sweeps are not phase-locked; physical phase stability, especially at high frequencies or with different arbitrary-file lengths, remains hardware-dependent.

Sweep parameters can be changed on the fly, but the limitations based on the maximum DAC frequency and the chosen memory length still apply.

#### Input from a custom file

When the Arbitrary type is selected, the GUI can load CSV or TXT files, and the parser attempts to recognize standard format variants automatically.

It recognizes mainly:

- the first row as data or as a header,
- value separators, for example, a comma or a semicolon,
- decimal comma as well as decimal dot,
- multiple channels with different lengths,
- data expressed in voltage or as raw DAC values,
- a time axis in the first column if the values are equidistant.

Below are four practical variants that correspond to the examples in the attached screenshots and the current implementation of the loader.

#### Example 1: time axis + one channel

<div class="manual-table-half" markdown="1">

| time | data |
| --- | --- |
| 0.01 | 0.2 |
| 0.02 | 0.5 |
| 0.03 | 1 |
| 0.04 | 1.5 |

</div>

This format is suitable for a single analog channel. If the first column is equidistant, the application derives the sample rate from it and does not count it as a channel in the data itself.

#### Example 2: time axis + two channels

<div class="manual-table-half" markdown="1">

| time | data | data2 |
| --- | --- | --- |
| 0,01 | 0,2 | 2 |
| 0,02 | 0,5 | 3 |
| 0.03 | 1 | 1 |
| 0.04 | 1.5 |  |
| 0.05 | 1.9 |  |

</div>

Two important properties of the parser are visible here: it handles the combination of a decimal comma and a dot, and it supports multiple channels in a single file. In practice, individual channels can even have different lengths.

#### Example 3: one column of raw DAC values

<div class="manual-table-half" markdown="1">

| DAC |
| --- |
| 512 |
| 1024 |
| 2048 |
| 1536 |
| 1024 |

</div>

If the values significantly exceed the normal voltage range, the loader interprets them as raw DAC codes and recalculates them according to the selected resolution and output range.

#### Example 4: one column of voltage values

<div class="manual-table-half" markdown="1">

| data |
| --- |
| 0,1 |
| 0.8 |
| 1.03 |
| 0.04 |

</div>

The simplest variant for a single channel without a header and without a time axis. Again, both the decimal comma and the dot work, so it is well-suited for short, manually written waveform files.

### PWM generator

The PWM generator uses a related foundation but focuses on PWM generation. In practice, it can add or highlight parameters like PWM frequency and the synchronization of PWM parameters.

### Typical workflow

1. Open Arb. generator or PWM generator.
2. Choose the signal shape.
3. Set the frequency, amplitude, offset, and optionally the phase.
4. In arbitrary mode, load a custom file.
5. Start generation and monitor progress.

### Notes

- it may not be possible to change all parameters while generating is active,
- a custom waveform must respect the buffer capacity,
- sweep and synchronization are powerful, but depend on the specific hardware.

![PWM generator with sweep and specific PWM parameter settings](assets/images/pwmgen_view.png)

## 15. Pattern gen. module

Pattern gen. is intended for digital patterns and protocol scenarios. It is one of the most versatile modules because it combines common logical patterns as well as communication protocols.

### Main controls

- pattern selection,
- frequency,
- length or number of channels,
- pattern reset,
- generation and running progress,
- **Live update** switch,
- special settings based on the selected pattern.

### Live update

**Live update** is off by default. While the generator runs, the settings are locked and grid edits affect only the preview.

Switch **Live update** on to apply the current preview and keep editing while the generator runs. Rapid edits are combined into one update.

- Frequency-only changes adjust the sampling timer without stopping the generator.
- Changes to the samples or I2C pin mode briefly stop the output. The button shows upload progress, and generation resumes automatically.

Switching **Live update** off cancels queued changes, including edits waiting for an upload to finish. An upload already in progress still completes. The session layout saves the switch position.

### Available patterns

- User Defined,
- Counter Clock,
- Binary Code,
- Gray Code,
- Quadrature,
- PRBS,
- PWM,
- Line Code,
- 4B/5B,
- Johnson N-Phase,
- PDM,
- Parallel Bus,
- UART,
- SPI,
- I2C.

### Patterns and their typical parameters

#### User Defined

- manual editing of the pattern grid.

#### Quadrature

- selection of the sequence A->B or B->A,
- suitable for encoder scenarios.

#### PRBS

- choice of the order of the pseudo-random sequence.

#### Line Code

Supported types from the code include at least:

- NRZ-L,
- RZ,
- Manchester,
- Miller,
- BiPhaseMark,
- BiPhaseSpace.

#### UART

Typical choices:

- baud rate,
- number of data bits,
- parity,
- number of stop bits,
- bit order,
- idle level,
- framing error,
- break.

#### SPI

Typical choices:

- SPI mode,
- word size,
- bit order,
- CS gating,
- pause between transfers.

#### I2C

Typical choices:

- clock frequency,
- address mode 7bit or 10bit,
- address,
- read/write,
- ACK,
- clock stretching,
- repeated start.

The I2C pattern uses open-drain pins. Other patterns use push-pull pins. During generation, the pin mode changes only when the new pattern is applied.

### What to watch out for

- more complex patterns can significantly change the effective output length,
- UART, SPI, and I2C protocols have their own timing limits,
- the available number of lines depends on the board and firmware.

![Pattern generator with pattern selection and settings panel](assets/images/pattgen_pattern_list.png)

## 16. Voltage source module

The Voltage source is used to set analog DC levels on available channels.

### Main functions

- output voltage setting for each channel,
- toggling channels on,
- clear display of the value and relative level,
- display of the current Vcc reference.

### Typical use

- input biasing,
- simple reference source,
- testing the analog part of a circuit.

### Limitations

- voltage range is determined by the DAC and the board's power supply/reference,
- does not support negative voltage,
- the output is directly dependent on the physical load of the output.

![Voltage source with multiple channels and voltage level controls](assets/images/voltage_source_view.png){.manual-scale--80}

### 16.1 Frequency analysis

Frequency analysis sweeps a sine-wave drive and measures the DUT transfer function **H = output / input** using two oscilloscope inputs. It is a host-side combination of the oscilloscope and arbitrary DAC generator, not a separate firmware instrument. Availability and feasible settings depend on board capabilities, firmware and demo restrictions: a DAC output and at least two ADC inputs are required. The oscilloscope and DAC resources remain reserved while the module is open, including between sweeps.

#### Wiring

- Connect **DAC CH1** to the DUT input and **scope CH1** to that same input as the reference.
- Connect the DUT output to **scope CH2** as the response, and connect a **common ground**.
- In **Connection**, select the external ADC pin for **Reference CH1** and **Response CH2** from the lists reported by the board. **Default** uses the firmware's default pin for that channel.
- Amplitude is **Vpp (peak-to-peak)**, not RMS. The sine output spans **offset − Vpp/2** to **offset + Vpp/2**. Keep this entire span within DAC limits, and keep both measured signals within ADC limits. Account for DUT gain, bias, loading and possible clipping.

#### Sweep settings and operation

1. Set the start/stop frequency (positive and strictly increasing), start/stop amplitude in Vpp and points per decade.
2. In **Acquisition**, independently select **Linear** or **Logarithmic** frequency spacing and amplitude spacing. Both frequency distributions use **ceil(log10(stop frequency / start frequency) × points per decade)** intervals, with both endpoints included. Frequency spacing changes how those points are distributed, not that interval count.
3. Amplitude endpoints are interpolated over normalized point index **t = i / number of intervals**: **A(t) = Astart + t(Astop − Astart)** for Linear, or **A(t) = Astart × (Astop/Astart)^t** for Logarithmic. Vpp endpoints must be positive.
4. Configure the DC offset, averages, the observed-period target (**16–512**) and settling time (**0–10 s**, with millisecond resolution). Amplitude and offset dials are limited to the board's reported DAC voltage range (normally **0–VCC** for offset and up to **VCC Vpp** for amplitude); the entire offset ± Vpp/2 span must still fit that range. Sampling rate and record length are chosen automatically; there is no samples-per-period control. In alias mode, a period means the observed alias period. Frequency, amplitude, offset and settling dials display three decimal places in the selected unit and preserve text while it is being typed. Points, averages and periods use the same zero-decimal dial setup and adaptive +/- buttons as the counter's sample-count control. Settling time uses seconds with the normal **ms/s** unit prefixes, never “kms”.
5. Use the prominent start, stop/cancel and export controls below the settings tabs in the same control pane. The module checks generator/capture settings and selected-pin conflicts before starting; the UI frequency range is not a statement of supported board bandwidth. Stopping retains partial results.

Each point uses the arbitrary generator's **Best fit** period-length/divider search and uploads a new sine-derived period. At least **two DAC samples per period** are required, so the digital generation ceiling is the reported DAC sampling limit divided by two (also subject to the 24-bit sampling-rate transport limit). Two-sample periods use a **90-degree** phase shift to produce offset + Vpp/2 and offset - Vpp/2 instead of a constant offset. Three-sample periods use **15 degrees**; periods with four or more samples retain zero phase. Vpp specifies the nominal sine amplitude: sparse sampling and the DAC's analog response can reduce the actual output span and introduce harmonics. Analog fidelity and aliased harmonics can impose a lower useful frequency limit. Sampling and settling use the actual generator-frequency readback. Defaults are **32 observed periods and four cross-spectral averages**. Automatic planning targets about 32 samples per observed cycle and chooses a power-of-two record within board rate/memory limits. Captures longer than 30 minutes are rejected.

The period setting is a planning target, not a strict readback requirement. A record with fewer requested periods is still used if its actual rate and length safely resolve the tone and contain at least **16 observed cycles**. The **Data** tab/CSV report the actual cycle count, and the completed sweep reports when this target was limited. If a record does not meet the Fourier minimum, the controller enlarges it when memory permits or adjusts the sampling request using the actual ADC rate, with bounded retries. It never substitutes an invalid gain/phase result.

The **lowest-frequency point** and **total sweep** estimates now budget the **F_A_ fast-auto trigger timeout**, averaging and settling (at least three physical signal periods), rather than showing the optimistic acquisition time as the main estimate. They include waveform upload and capture transfer at the reported UART rate, when applicable. USB latency, upload-block acknowledgements, processing and device round-trip overhead are learned from completed points and refine the estimate during the sweep; the generator geometry is cached so these updates do not repeatedly perform the best-fit search. Before such observations, unknown USB/device overhead is explicitly indicated. These estimates are not timing guarantees. An ideal default 10 Hz point uses Fs = 320 Hz and N = 1024; its fast-auto acquisition/settling budget is about **25.9 s before transfer/device overhead**.

After **Cancel**, wait for the pending instrument readbacks to drain and for the status to confirm cancellation before starting another sweep. A successfully completed cancellation allows restarting without reconnecting. **Closing the module during a sweep or an instrument timeout requires reconnecting the board before another run**: the protocol replies have no transaction tags, so reconnecting is required to safely separate late replies from a new sweep. Reopening the window or loading a session does not remove this requirement.

Loading a session restores settings but **never automatically starts a sweep**. Older samples-per-period settings are ignored; settings outside the current voltage, period or settling limits are rejected with an error, not silently clamped during loading. Saved settling values remain in milliseconds for compatibility. The combined-plot preference is saved; sessions without it retain separate plots. **Unwrap phase** removes artificial ±180° jumps by choosing the nearest 360° branch: for example, +170° followed by −170° is displayed as +190°, a continuous +20° change. This changes the display branch, not the measured phase; CSV retains both wrapped and unwrapped values. Widely separated points or steep phase changes can make the branch choice ambiguous.

#### Reading and exporting results

The **View** tab next to **Connection** contains **Unwrap phase**, **Cursors A/B**, **Gain + phase in one plot** and **Uncertainty band**. These display controls remain available during a sweep while sweep, acquisition and connection settings stay locked. Cursor readouts remain below the plots.

The stacked Bode plots show gain in dB and relative phase in degrees against the **actual positive generator frequency**, which can differ from the requested value because of clock/divider quantization. Enable **Gain + phase in one plot** to overlay them with a shared X axis, gain on the **left dB axis** and phase on the **right degree axis**. Gain is solid and phase is dashed in this view. Both traces and all cursor lines, labels and readouts use the **CH1 color**. Switching views preserves measurements, phase unwrapping and cursor positions. The X axis follows the selected frequency distribution (linear or logarithmic) when a sweep is cleared or started.

Enable **Uncertainty band** to shade three times the approximate combined standard uncertainty around both traces in the CH1 color. It works in separate and combined plots and is **off by default**; the preference is saved, and older sessions without it load with bands off. Details are available in the button's tooltip, without an extra label below it. The estimate uses each point's measured magnitude-squared coherence **C** and actual number of averaged captures **M**, not a subsequently changed averaging setting:

- Coherence scatter: **rC = sqrt((1 − C) / (2 × M × C))**.
- The 12-bit quantization step is **q = ADC voltage span / 4095**. For flat-top weights **w**, one phasor component has white-quantization standard deviation **s = q × sqrt(sum(w²) / 6) / sum(w)**. The transfer floor is **rQ = s × sqrt(1 / referenceRMS² + 1 / responseRMS²) / sqrt(2 × M)**.
- The actual record length and observed tone frequency give a conservative isolated-tone DFT bias bound **b** from the negative-frequency image and mean-removal leakage. It is propagated through the reference/response ratio, treated as a rectangular bound, and is **not reduced by averaging**.
- Combined relative uncertainty: **r = sqrt(max(rC, rQ)² + b² / 3)**. Quantization is a floor, not another random term added to coherence, which may already contain that noise.
- Gain standard error: **σgain ≈ (20 / ln(10)) × r dB**.
- Phase standard error: **σphase ≈ (180 / π) × r degrees**.

The formulas give an approximate **one-sigma combined uncertainty**; the displayed bounds are **gain ± 3 × σgain** and **phase ± 3 × σphase**. The mixed model does **not guarantee 99.7% coverage or an absolute accuracy bound**. It assumes a stationary linear response, independent captures and white, independent quantization errors. Low coherence or few averages make it less reliable. It excludes ADC nonlinearity/gain calibration, channel skew, loading, harmonic aliasing and other systematic errors. The DFT bound assumes an isolated sinusoidal tone; it does not bound interference or aliased harmonics. Coherence equal to one no longer forces a zero-width band when quantization or DFT contributions are available.

At least **two averages** and **C > 0** are required. Unknown averaging counts, a single average or zero coherence produce an explicit unavailable status rather than a misleading zero-width band. Shading joins adjacent points with available estimates and leaves gaps elsewhere; an isolated point has no shaded area. Phase shading follows **Unwrap phase**; in wrapped mode it is clipped to ±180° and split at wrap jumps.

Minor grids help read intermediate values. The linked **A/B frequency cursors** move continuously on either plot. A, B and their frequency difference use the appropriate SI unit (for example Hz, kHz or MHz) with **three decimal places**, including zero and negative differences. Between measured points they interpolate gain in dB and the displayed phase linearly in the selected frequency-axis space (log-frequency for a logarithmic axis, frequency for a linear axis). Cursor values are interpolated estimates, not additional measurements; exported sweep data remain the measured points.

The **Data** tab and **Export CSV** include requested and actual frequency, programmed drive Vpp, actual sampling rate Fs, record length N, gain, wrapped and unwrapped phase, CH1/CH2 tone RMS, coherence and the actual average count. The Data table omits uncertainty columns; CSV additionally includes gain/phase **one-sigma combined uncertainties** and uncertainty status, even with shading disabled. CSV columns are `averages`, `gain_stddev_db`, `phase_stddev_deg` and `uncertainty_status`; available estimates use `approximate_combined_1_sigma`, while unavailable errors have empty numeric fields and an explanatory status. Agent state includes the actual `averages` and an `uncertainty` object with availability, `standard_deviations: 3`, `model: coherence_quantization_flattop`, the one-sigma estimates and three-sigma half-widths (`gain_half_width_db`, `phase_half_width_degrees`), or an unavailable reason. Agent-state and CSV frequencies remain in Hz without display rounding. Coherence is a consistency indicator across averages, not an accuracy certificate; in particular, one average cannot establish measurement reliability.

The **DAC samples/period** column in Data records the number of uploaded generator samples per period at each measured point, including two- and three-sample periods. It is separate from the ADC record length **N**. CSV appends `generator_samples_per_period` as its last column, and each agent-state measurement includes the same field.

Analysis uses a **targeted flat-top-windowed Fourier spectral sample at the actual generator frequency**, not the highest FFT peak. Cross spectra and reference/response powers are averaged before calculating the transfer estimate. An unrelated larger peak is therefore not silently treated as the stimulus, but interference, clipping or insufficient reference signal can still invalidate a measurement.

#### Undersampling and relative phase

**Allow undersampling (alias mode)** is **on by default** for new sessions. Use it only for a **stationary, band-limited sinusoid**; disable it when those assumptions do not hold. Saved sessions retain their explicit on/off choice. The analysis handles the alias's signed frequency and corrects the associated phase orientation. Undersampling **does not extend the analog bandwidth or eliminate DAC harmonics**: harmonics, noise and other signals can fold onto the target tone.

The module validates the **actual sampling-rate readback**, not just the requested rate. In alias mode it can make **up to eight detuned retry attempts** to find a usable capture rate. If the readback still fails the sampling requirements, the measurement stops with an explicit error instead of accepting an invalid result. These retries do not guarantee that any particular physical frequency can be measured.

There is no manual skew control. Phase is the measured CH2/CH1 relative phase; channel timing and analog frontend differences are not automatically calibrated. Legacy session skew values are ignored when loading the new control layout. These plots do not imply calibrated amplitude/phase accuracy, a specified usable analog bandwidth or hardware validation.

## 16A. Bus: I2C and SPI (NUCLEO-G474RE, EX)

The **Bus** window has two independent sessions. Select **Controller** to drive a bus,
or **Listener** to observe an existing circuit. Opening the window, changing tabs and
restoring settings do not start either session. Release the Logic Analyzer first if it
owns the same pins. The **Help** tab shows the connections.

### Wiring

Use **3.3 V logic and common ground**. Arrows point in the direction of the signal.
For I2C, use external pull-ups to 3.3 V on both lines. PB8 is also BOOT0: if the board
samples it on reset, attach the SCL pull-up after boot. Never connect two driving controllers.

```text
I2C controller       target           I2C listener         existing bus
PB8 D15  <---------> SCL              PB8 D15  <---------- SCL
PB9 D14  <---------> SDA              PB9 D14  <---------- SDA
GND      ----------- GND              GND      ----------- GND

SPI controller       peripheral       SPI listener         existing bus
PB13 CN10-30 ------> SCK              PB13 CN10-30 <------ SCK
PB15 CN10-26 ------> MOSI             PB15 CN10-26 <------ MOSI
PA10 D2      <------ MISO             PA10 D2      <------ MISO
PB5  D4      ------> CS0              PB5  D4      <------ CS (optional)
PA8  D7      ------> CS1              GND          ------- GND
PD2  CN7-4   ------> CS2
GND          ------- GND
```

### Running a session

- **I2C controller:** select 100 or 400 kHz and **Initialize**. **Scan** probes addresses
  and may affect devices. Use unshifted addresses 0x08–0x77. For raw access select
  **None (raw)** and set the register to 0. Otherwise choose an 8- or 16-bit register.
  Read or write 1–256 bytes. Only a register-only write can omit the data.
  Up to four periodic reads can run, one per address. Stop them before scanning.
- **SPI controller:** select mode 0–3, bit order, clock and only the active-low CS outputs
  you need. Initialize, select one CS and send 1–256 bytes. The controller always uses
  8-bit words. For example, `9F 00 00 00` clocks four bytes and returns all four.
  One periodic exchange can run per CS.
- **Listeners:** tap the circuit in parallel and press **Start listening**. I2C waits
  for START. Inspect a row for ACK/NACK and repeated START; a final read NACK is normal.
  SPI needs the matching mode, order and word width (4–16 bits, default 8). With CS0,
  capture waits for a new assertion. Without CS, gaps group bursts but cannot prove
  alignment or device identity. **Resync** starts a new group. Fast edges may go
  undetected even if no overrun is shown.

**Pause live** stops automatic fetching only. **Next** fetches one batch. Each board
queue holds 16 records and drops the oldest on overflow. Check drops, missed deadlines
and capture overruns separately. **Clear view** removes local rows. **Clear MCU buffer**
discards unread records on the selected bus, or both buses under **All**.
**Stop** preserves queued records. Drain them before **Release**, which discards unread
data and frees the pins. Release before changing mode.

> Periodic transmissions can continue if the app or browser disappears while the board
> remains powered. Check TX bytes, CS and period before starting. Use **Stop both** and
> confirm the sessions have stopped before disconnecting.

## 17. Module and pin conflicts

Sniffy tracks the active use of resources and pins. This has practical implications for the user:

- some modules cannot be used simultaneously,
- turning on one module can temporarily block another,
- the pinout in the Device module helps locate conflicts,
- pin mapping is updated when active modules change.

If a module is not behaving as expected, always check first:

- whether another module has already occupied the necessary pin,
- whether the module is genuinely active,
- whether the correct board and right firmware are connected.

> *NOTE: Hardware collisions with board equipment*
>
> *On Nucleo development boards, a user LED is often populated from the factory, firmly tied to a specific microcontroller pin. If an active module's function (for example, Arb. generator output) is mapped precisely to this pin, the soldered LED begins to act as a load. The resulting symptom is usually a noticeably clipped output voltage on the given channel and the fact that the LED on the board lights up or flickers. If you need to work with the full voltage range or without distortion on such a pin, it is necessary to carefully desolder the LED (or its series resistor or the corresponding solder bridge) from the board.*

## 18. Session and workspace layout

### What the session contains

The session saves:

- main window geometry,
- state of dock widgets,
- layout of individual modules,
- module configurations,
- module activation states,
- state of the left menu.

### Automatic saving

Upon finishing work with a connected device, the session is saved automatically under the device's name into the application's configuration folder.

### Manual saving and loading

In Settings -> General, the session can be manually:

- saved to a JSON file,
- loaded from a JSON file.

### Restore after connection

After connecting a device, the application can:

- restore nothing,
- ask,
- restore the session automatically.

This is governed by the Restore session after startup option.

### Where the application saves local files

Sniffy uses the standard application configuration directory of the operating system. It saves several critical files into it:

- `settings.ini`: basic application settings, for example, theme, session restore option, email, token, and its validity,
- `sessions/<device_name>.json`: automatically or manually saved sessions for a specific board,
- `<MCU_UID>.bin`: local cache of firmware downloaded for a specific device,
- `<MCU_UID>.manifest.json`: metadata for the corresponding cached binary.

From a user's perspective, it's good to know:

- sessions are stored per device, so two different boards can have different layouts and configurations,
- the firmware cache is tied to a specific MCU UID,
- transferring these files between different boards makes no sense,
- if you are troubleshooting a broken session or an odd old layout, it is usually quickest to check/delete precisely these local files.

### When it makes sense to delete or clear local files

Manual intervention in local files makes sense mostly in these situations:

- the session loads incorrectly after a major application version change,
- you want to start with a clean layout without old docks and positions,
- you are testing multiple firmware variants and do not want to use the old cache,
- you are switching to a different working configuration and want to remove old user traces.

> Recommendation: if you are deleting the session or firmware cache manually, always do it with the application closed.

![Dialog asking to restore saved session](assets/images/session_restore_quest.png)

## 19. Troubleshooting typical problems

### The application does not see the board

Check:

- USB cable and power supply,
- ST-Link driver,
- udev rules on Linux,
- that the board is indeed running Sniffy firmware.

### The application reports demo mode

This means that the firmware did not confirm a full authenticated mode. Check the login, token, or the board's licensing status.

### Flash firmware fails

Check:

- that you are logged in (or flash the free demo firmware, which needs no login),
- that the board matches the expected MCU,
- that you are using a Sniffy version compatible with the firmware,
- that another application is not holding the ST-Link.

### The session does not restore correctly

Check:

- the Restore session after startup setting,
- the Smart session layout and geometry option,
- that you truly have a saved session for the given board,
- whether it isn't a significantly older session incompatible with the new application version.

### A module is inactive or closes immediately

Usually, this is due to one of these causes:

- the firmware does not support the given module,
- the module conflicts with another active module,
- the device is in a restricted mode,
- an issue occurred in the handshake after connection.

## 20. Advanced use: Agent Bridge and sniffy-mcp

This chapter is intended for advanced users who want to control the application via scripts, an AI agent, or via MCP.

### What is Agent Bridge

Agent Bridge is a local IPC layer inside the desktop application. The application starts it automatically according to the code and makes functions accessible via a named pipe.

Features:

- runs locally, does not open a network port,
- uses JSON-RPC 2.0,
- changes made by the agent manifest in the standard GUI,
- can control the device, modules, and read data.

### sniffy-mcp

The project also includes the Python package sniffy-mcp, which serves as a client and MCP server.

#### Installation of the published version

```bash
pip install "sniffy-mcp[mcp] @ https://sniffylab.com/sniffy_mcp_latest.php?format=wheel"

```

```powershell
$meta = Invoke-RestMethod https://sniffylab.com/scripts/sniffy_mcp_latest.php?format=json
pip install "sniffy-mcp[mcp] @ $($meta.wheel_url)"

```

#### Local development installation

```bash
cd packages/sniffy_mcp
pip install -e .
pip install -e ".[mcp]"

```

#### What can be controlled

- scanning and connecting a device,
- starting and stopping modules,
- oscilloscope configuration,
- reading scope data and measurements,
- Sync PWM control,
- Counter control,
- Arb/PWM generator control,
- Pattern gen.,
- Voltage source,
- Voltmeter and its datalogger.

#### When this is useful

- automated tests,
- AI-assisted measurement,
- repeatable configuration sequences,
- remotely controlled laboratory workflows on a single PC.

For a full overview of methods and CLI examples, use the included documentation:

- [agentbridge/README.md](../agentbridge/README.md)
- [packages/sniffy_mcp/README.md](../../packages/sniffy_mcp/README.md)

## 21. Recommended first workflow

If you want to quickly test Sniffy without unnecessary wandering, use this procedure:

1. Connect the board and verify it is found in the Device module.
2. Display the pinout and check where to connect a probe or output.
3. Open Oscilloscope and verify basic signal acquisition.
4. Open Voltmeter and check the voltage on the same or another channel.
5. Save the session so that the same layout restores next time.
6. Only then start using firmware update, Pattern gen., or AI automation.

### Recommended working habits

- Before the first measurement on a new board, always open Device and check the pinout.
- Before flashing firmware, close other ST tools that might hold the ST-Link.

## 22. Summary

Sniffy is a multipurpose desktop environment that integrates STM32 Nucleo board configuration, measurement, signal generation, firmware management, and advanced automation.

For an ordinary user, four areas are the most important:

- reliably connecting the right board,
- understanding pins and module conflicts,
- using sessions and firmware updates safely,
- selecting the right module for the specific task.