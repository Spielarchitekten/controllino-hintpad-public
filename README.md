# Controllino Hintpad

Arduino sketch for Controllino MINI/MAXI/MEGA boards that enables Hintpad-I/O communication via USB serial port and, on MAXI/MEGA, via Ethernet (see [Ethernet](#ethernet-maxi--mega)).

## Contents
- [Quick Start](#quick-start)
  - [1. Development Environment Setup](#1-development-environment-setup)
  - [2. Install Controllino Library](#2-install-controllino-library)
  - [3. Hardware Setup](#3-hardware-setup)
  - [4. Configure and Upload](#4-configure-and-upload)
- [USB Serial Protocol](#usb-serial-protocol)
- [Ethernet (MAXI / MEGA)](#ethernet-maxi--mega)
  - [Setup](#setup)
  - [Setup in Hintpad](#setup-in-hintpad)
  - [Controllino inputs → Hintpad](#controllino-inputs--hintpad)
  - [Debounce and short pulses](#debounce-and-short-pulses)
  - [Hintpad outgoing room events → Controllino outputs](#hintpad-outgoing-room-events--controllino-outputs)
  - [Other endpoints](#other-endpoints)
  - [Serial commands](#serial-commands)
  - [Security and settings storage](#security-and-settings-storage)
- [Hardware Configuration](#hardware-configuration)
  - [Input Pin Usage](#input-pin-usage)
  - [Logic Voltage Levels](#logic-voltage-levels)

## Quick Start

### 1. Development Environment Setup
Choose one of these development environments:
- **Arduino IDE 2.x** (Recommended for beginners) - https://www.arduino.cc/en/software
- **VS Code with PlatformIO** - https://platformio.org/install/ide?install=vscode
- **VS Code with Arduino Extension** - https://marketplace.visualstudio.com/items?itemName=vsciot-vscode.vscode-arduino

<details>
<summary>More Development Options</summary>

- **PlatformIO Core (CLI)** - https://platformio.org/install/cli
- **Arduino CLI** - https://arduino.github.io/arduino-cli/
- **Arduino Web Editor** - https://create.arduino.cc/editor
- **CLion with Arduino Plugin** - https://www.jetbrains.com/clion/
- **Eclipse Arduino IDE (Sloeber)** - https://eclipse.baeyens.it/
- **Wokwi Online Simulator** - https://wokwi.com/

</details>

### 2. Install Controllino Library
Follow the [official installation guide](https://github.com/CONTROLLINO-PLC/CONTROLLINO_Library#installation-guide) to install:
- Controllino library
- Hardware definitions

### 3. Hardware Setup
1. Connect your Controllino to your computer via USB
2. In your IDE, select the correct:
   - Board type (MINI/MAXI/MEGA)
   - Serial port

### 4. Configure and Upload
1. Download or clone this repository
2. Open the `ControllinoSerial` sketch (`ControllinoSerial/ControllinoSerial.ino`)
3. Select your board under **Tools → Board → CONTROLLINO MINI / MAXI / MEGA**. The sketch detects the model from this selection, so there is nothing to set in the code. (The MAXI Automation is not supported.)
4. Compile and upload to your board

## USB Serial Protocol

The Controllino talks to Hintpad over the USB serial port at 9600 baud.

| Direction | Text | Meaning |
|-----------|------|---------|
| Hintpad → Controllino | `<22,1>` | switches the output on Arduino pin 22 on (`0` = off) |
| Hintpad → Controllino | `<RESET CONTROLLINO>` or `<999>` | reports the state of every input |
| Controllino → Hintpad | `[A3,1]` | input A3 changed to HIGH (`0` = LOW) |
| Controllino → Hintpad | `[R0,1]` / `[D3,0]` | output R0 was switched on / D3 off |

Inputs and outputs are named with the IDs printed on the device. All input states are also reported on startup.

## Ethernet (MAXI / MEGA)

On the MAXI and MEGA the sketch also runs over LAN, in parallel to USB serial. The MINI has no Ethernet port, so on the MINI only USB serial is used.

### Setup
1. Connect the Controllino to the LAN and upload the sketch. On boot it uses DHCP. If DHCP fails, it falls back to the static IP `192.168.0.177`.
2. Open the Serial Monitor (9600 baud) to see the IP (`ETH IP: …`), or send `<NETINFO>`.
3. Open `http://<controllino-ip>/` in a browser to reach the settings page.

**Plug and play:** nothing has to be configured. The Ethernet protocol uses the same texts as USB serial: `[A3,1]` for inputs, `<22,1>` or `[R0,1]` for outputs. The Controllino treats the device that sent it the last command (an HTTP POST) as the Hintpad and remembers it, even across restarts.

### Setup in Hintpad
In Hintpad, open **Advanced → Controllino**, choose MAXI or MEGA and switch on **Ethernet**. Enter the Controllino's IP address, or use **Search the network** to find it. Then, for each input/output, choose the Controllino it is on by its device name (e.g. `CTRL-MEGA-Lobby`) and restart Hintpad. Hintpad switches the outputs itself and sends `<RESET CONTROLLINO>` at startup and every game start, so the Controllino always knows where to report to. With more than one Controllino, give each its own device name.

The sections below describe the protocol, for other systems or for setups without Hintpad's Controllino page.

### Controllino inputs → Hintpad
Every input change is sent to Hintpad in the format of a [room event](https://support.spielarchitekten.de/portal/de/kb/articles/feedback-von-r%C3%A4tseln-mit-hilfe-der-api-erhalten-und-verarbeiten):

```
POST http://<hintpad-ip>:4010/api/external-logs
{"data":{"content":"<text>","origin":"CTRL-MEGA-Lobby"}}
```

- `<text>` is always the same as on the serial port, for example `[A3,1]`. Input events are always sent.
- `<RESET CONTROLLINO>`, from either serial or LAN, and the startup also send the state of every input, just like over USB.
- Hintpad IP: if the field is empty (the default), the Controllino uses the detected Hintpad. Enter an IP only to override it.
- **Device name** is sent as `origin`. It always starts with `CTRL-` followed by the model, so Hintpad can identify all Controllino messages and their model. If the field is empty the name is `CTRL-MEGA` or `CTRL-MAXI`; entering `Lobby` gives `CTRL-MEGA-Lobby`. The part you enter can be up to 21 characters.
- Hintpad treats every message whose `origin` starts with `CTRL` as a Controllino input: `[A3,1]` from `CTRL-MEGA-Lobby` switches the input A3 of that Controllino (see [Setup in Hintpad](#setup-in-hintpad)). These messages do not appear in Hintpad's *Room Events* panel and cannot be used as room event triggers.
- Use **Send test event** to check the connection. It uses the saved settings, and the settings page shows whether Hintpad was reached. Hintpad only notes the event in its log (`node.log`); it does not appear in the *Room Events* panel.

### Debounce and short pulses
The collapsible **Debounce & short pulses** section of the settings page holds these per-input options:

- **Debounce ms** (per input, default 250, range 0–5000): how long an input must stay stable before a change is reported (via USB and LAN). Lower it for fast, clean signals; keep it higher for mechanical contacts that bounce. On the MINI, change `debounceDefault` in the sketch instead.
- **Short pulses** (IN0/IN1 only, off by default): switches the input to hardware-interrupt reading. A change is reported immediately and even very short pulses are caught. The debounce time then works as a lockout after each change. When it's off, IN0/IN1 behave like every other input. Not available on the MINI.

### Hintpad outgoing room events → Controllino outputs
Set the Hintpad outgoing room event to `POST http://<controllino-ip>/`. The body can be any text. The Controllino always understands these texts in it, with no setup needed:

| Text in body | Effect |
|--------------|--------|
| `[R0,1]` / `[D3,0]` | switches output R0 on / D3 off (the same text the serial port reports) |
| `<22,1>` | serial protocol with Arduino pin numbers, as before |
| `<RESET CONTROLLINO>` | reports all input states |

You can also define up to 24 custom rules on the settings page, for example for a body like `{"event":"magnet_off"}`. Each rule has a **trigger text**, an **output** (`D0…`, `R0…`) and an **action**:

| Action | Effect |
|--------|--------|
| Off / On | switches the output |
| Toggle | inverts the output |
| Pulse | switches the output on, then off again after *Pulse ms* (default 1000) |

Every rule whose trigger text appears anywhere in the request body or URL is executed. Matching is a partial match, so use distinct texts: the trigger `door` would also match `door_2`.

The Controllino answers `{"ok":true,"matched":<number of executed commands>}`.

### Other endpoints
| Route | Description |
|-------|-------------|
| `GET /` | settings page (the **?** button opens the help page) |
| `GET /help` | help page |
| `/ctrlname` | device name as plain text, e.g. `CTRL-MEGA-Lobby` (GET or POST) |
| `GET /cfg` · `POST /cfg` | read/save configuration (JSON / form-urlencoded) |
| `GET /state` | current input/output states as JSON |
| `POST /test` | sends a test room event to Hintpad |
| `POST /set` | switches outputs from the live status (click an output); body e.g. `[R0,1]`, answers with the new states |

### Serial commands
- `<NETINFO>`: prints the IP and Hintpad settings.
- `<NETRESET>`: resets the network to DHCP, in case the Controllino can no longer be reached. Event settings are kept.

### Security and settings storage
> ⚠️ The settings page has no password. Run the Controllino in a closed escape-room network only.

All settings are stored in EEPROM and survive power loss and firmware updates. To reset everything to defaults, change `CFG_MAGIC` in `ethfunc.h`.

## Hardware Configuration

### Input Pin Usage
**Current limitation**: All input pins function as **digital inputs only**.

For other use cases:
- **Analog sensors**: Use an external microcontroller to process analog signals and send HIGH/LOW to Controllino inputs
- **Output pins**: Modify the sketch as needed (Note: Hintpad doesn't support input pins as outputs)

### Logic Voltage Levels
> ⚠️ **Important**: Logic levels depend on your Controllino's supply voltage!  
> For standard 5V logic, use the pin header on non-"pure" Controllino models.

| Supply Voltage | LOW Level | HIGH Level |
|----------------|-----------|------------|
| 5V (pin header) | 0 - 1.5V | 3.0 - 5.0V |
| 12V | 0 - 3.6V | 9.0 - 13.2V |
| 24V | 0 - 7.2V | 18.0 - 26.4V |

📚 **Learn more**: [Controllino Learning Resources](https://www.controllino.com/tutorials/)
