# Controllino Hintpad

Arduino sketch for Controllino MINI/MAXI/MEGA boards that enables Hintpad-I/O communication via USB serial port and, on MAXI/MEGA, via Ethernet (see [Ethernet](#ethernet-maxi--mega)).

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
2. Open the `controllino-serial` sketch
3. Set your Controllino model in the sketch:
   ```cpp
   #define CMODL 2  // 1=MINI, 2=MAXI, 3=MEGA
   ```
4. Compile and upload to your board

## Ethernet (MAXI / MEGA)

On the MAXI and MEGA the sketch also runs over LAN, in parallel to USB serial. The MINI has no Ethernet port, so on the MINI only USB serial is used.

### Setup
1. Connect the Controllino to the LAN and upload the sketch. On boot it uses DHCP. If DHCP fails, it falls back to the static IP `192.168.0.177`.
2. Open the Serial Monitor (9600 baud) to see the IP (`ETH IP: …`), or send `<NETINFO>`.
3. Open `http://<controllino-ip>/` in a browser to reach the settings page.

### Controllino inputs → Hintpad
Every debounced input change is sent to Hintpad as a [room event](https://support.spielarchitekten.de/portal/de/kb/articles/feedback-von-r%C3%A4tseln-mit-hilfe-der-api-erhalten-und-verarbeiten):

```
POST http://<hintpad-ip>:4010/api/external-logs
{"data":{"content":"<text>","origin":"Controllino"}}
```

- On the settings page, enter the Hintpad IP. Leave it empty to turn reporting off.
- For each input you can set the text sent on HIGH and the text sent on LOW. If a field is empty, the serial text is sent (for example `[A3,1]`). If a field is `-`, nothing is sent.
- In Hintpad (Advanced → API), create a room event and use that text as its trigger.
- Use **Send test event** to check the connection. It uses the saved settings.

### Hintpad outgoing room events → Controllino outputs
Set the Hintpad outgoing room event to `POST http://<controllino-ip>/` with any JSON body, for example `{"event":"magnet_off"}`.

On the settings page you can define up to 24 rules. Each rule has a **trigger text**, an **output** (`D0…`, `R0…`) and an **action**:

| Action | Effect |
|--------|--------|
| Off / On | switches the output |
| Toggle | inverts the output |
| Pulse | switches the output on, then off again after *Pulse ms* (default 1000) |

Every rule whose trigger text appears anywhere in the request body or URL is executed. Matching is a partial match, so use distinct texts: the trigger `door` would also match `door_2`.

Serial-style commands inside the body work without any rule, for example `{"cmd":"<22,1>"}` or `<RESET CONTROLLINO>`.

The Controllino answers `{"ok":true,"matched":<number of executed commands>}`.

### Other endpoints
| Route | Description |
|-------|-------------|
| `GET /` | settings page |
| `GET /cfg` · `POST /cfg` | read/save configuration (JSON / form-urlencoded) |
| `GET /state` | current input/output states as JSON |
| `POST /test` | sends a test room event to Hintpad |

### Serial commands
- `<NETINFO>`: prints the IP and Hintpad settings.
- `<NETRESET>`: resets the network to DHCP, in case the Controllino can no longer be reached. Event settings are kept.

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
