# Controllino Hintpad

Arduino sketch for Controllino MINI/MAXI/MEGA boards that enables Hintpad-I/O communication via USB serial port.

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

📚 **Learn more**: [Controllino Learning Resources](https://controllino.biz/controllino/learning/)

## Support

- [Controllino Library Issues](https://github.com/CONTROLLINO-PLC/CONTROLLINO_Library/issues)
- [Controllino Documentation](https://controllino.biz/controllino/learning/)