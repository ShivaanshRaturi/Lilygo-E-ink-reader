# E-ink reader: display bring-up (LILYGO T5 4.7 inch)

This guide tells you how to show text on the ED047TC1 display.
The same test code works on the ESP32-S3 version and on the original ESP32 version.
Only the board settings are different.

## Files

| File | Use |
|------|-----|
| `ereader_hello/` | PlatformIO project (recommended) |
| `ereader_hello/src/main.cpp` | Test code |
| `ereader_hello_arduino/ereader_hello_arduino.ino` | Same code for Arduino IDE |

## What the test does

1. It clears the display.
2. It shows a title, one page of science text (with word wrap) and the battery voltage.
3. It changes to the next page when you push BUTTON_1 (IO21 on S3, IO34 on ESP32).
4. It turns off the display power after each refresh. The e-ink keeps the image.

## 1. Identify your board version

1. Look at the chip on the back of the board.
2. If the chip text is "ESP32-S3", you have the **S3 version** (board name `T5-ePaper-S3`).
3. If the module text is "ESP32-WROVER-E", you have the **original version** (board name `T5-ePaper`).

## 2a. Flash with PlatformIO (recommended)

1. Install Visual Studio Code.
2. Install the "PlatformIO IDE" extension in Visual Studio Code.
3. Restart Visual Studio Code.
4. Copy the folder `ereader_hello` to your computer.
5. Open the folder `ereader_hello` with File > Open Folder.
6. Wait. PlatformIO downloads the ESP32 platform and the LilyGo-EPD47 library.
7. Open `platformio.ini`.
8. If you have the original ESP32 version, change `default_envs` to `T5-ePaper`.
9. Connect the board to the computer with a USB-C data cable.
10. Click the check mark (Build) in the bottom bar.
11. Click the arrow (Upload) in the bottom bar.
12. Click the plug (Serial Monitor) to see the messages at 115200 baud.

## 2b. Flash with Arduino IDE

CAUTION: Use ESP32 board package version 2.0.x (2.0.17 is good). The library does not work with version 3.x.

1. Install Arduino IDE 2.
2. Open File > Preferences.
3. Add this URL to "Additional boards manager URLs":
   `https://espressif.github.io/arduino-esp32/package_esp32_index.json`
4. Open Tools > Board > Boards Manager.
5. Install "esp32" by Espressif, version 2.0.17.
6. Open Sketch > Include Library > Manage Libraries.
7. Install "LilyGo-EPD47". Accept "Install all" for the dependencies.
8. Open `ereader_hello_arduino/ereader_hello_arduino.ino`.
9. Set the Tools menu as in the table for your board version.
10. Select the port.
11. Click Upload.

| Tools setting | S3 version | Original ESP32 version |
|---|---|---|
| Board | ESP32S3 Dev Module | ESP32 Dev Module (or ESP32 Wrover Module) |
| USB CDC On Boot | Enabled | (not shown) |
| USB Mode | Hardware CDC and JTAG | (not shown) |
| Upload Mode | UART0 / Hardware CDC | (not shown) |
| Flash Size | 16MB (128Mb) | 16MB (128Mb) |
| Flash Mode | QIO 80MHz | QIO 80MHz |
| Partition Scheme | 16M Flash (3MB APP/9.9MB FATFS) | 16M Flash (3MB APP/9.9MB FATFS) |
| PSRAM | **OPI PSRAM** | **Enabled** |

## 3. If the upload fails

1. Hold the BOOT button (IO0).
2. Push and release the RST button.
3. Release the BOOT button.
4. Click Upload again.
5. After the upload, push RST one time to start the code.

## 4. Possible problems

| Problem | Cause | Remedy |
|---|---|---|
| Compile error "Please enable PSRAM" | PSRAM is off | Set PSRAM to OPI PSRAM (S3) or Enabled (ESP32). |
| Serial shows "PSRAM allocation failed" | Wrong PSRAM type | Set PSRAM to OPI PSRAM on the S3 version. |
| No serial output on S3 | USB CDC is off | Set USB CDC On Boot to Enabled. |
| Grey ghost image stays | Normal e-ink effect | Flash the library example `screen_repair` one time. |
| Battery shows about 0 V or a wrong value | No battery connected | Connect a 3.7 V LiPo cell, or ignore the value on USB power. |

## 5. Pins that the board already uses

Keep these pins free of the solar, microphone, amplifier and current sensor wiring.

S3 version:

| Function | GPIO |
|---|---|
| Display data D0 to D7 | 8, 1, 2, 3, 4, 5, 6, 7 |
| Display control (CFG_DATA, CFG_CLK, CFG_STR, CKV, STH, CKH) | 13, 12, 0, 38, 40, 41 |
| BUTTON_1 | 21 |
| Battery voltage (ADC) | 14 |
| SD card (MISO, MOSI, SCLK, CS) | 16, 15, 11, 42 |
| I2C (SCL, SDA), touch interrupt | 17, 18, 47 |
| Header SPI (MISO, MOSI, SCLK, CS) | 45, 10, 48, 39 |
| OPI PSRAM (do not use) | 35, 36, 37 |
| USB (do not use) | 19, 20 |

Original ESP32 version:

| Function | GPIO |
|---|---|
| Display data D0 to D7 | 33, 32, 4, 19, 2, 27, 21, 22 |
| Display control (CFG_DATA, CFG_CLK, CFG_STR, CKV, STH, CKH) | 23, 18, 0, 25, 26, 5 |
| Buttons | 34, 35, 39 |
| Battery voltage (ADC) | 36 |
| SD card / header (MISO, MOSI, SCLK, CS) | 12, 13, 14, 15 |

Note: The current sensor (for example INA219 or INA226) can use the I2C bus (GPIO 17/18 on S3).
The microphone and the MAX98357A use I2S and need their own pins.
The S3 version has more free pins for this. We will make the full pin plan in a later step.

Source: https://github.com/Xinyuan-LilyGO/LilyGo-EPD47 (pin data from `src/ed047tc1.h` and `src/utilities.h`).

## 6. Refresh time test (`refresh_test/refresh_test.ino`)

This program measures 5 refresh modes and shows the average time and updates per second.

| Mode | What it does | Quality |
|---|---|---|
| A Full refresh | Clears all the screen (4 cycles), then draws 16 grey levels | Best, screen flashes |
| B Partial normal | Clears one box (4 cycles), then draws 16 grey levels | Good |
| C Partial quick | Clears one box (1 cycle), then draws 16 grey levels | Some ghosting |
| D Partial no clear | Draws 16 grey levels only | Much ghosting |
| E Partial 1-bit | White pulse, then black-only draw | Black and white only, fastest |

1. Open `refresh_test/refresh_test.ino` in Arduino IDE.
2. Use the same Tools settings as for the display test.
3. Upload the program.
4. Open the Serial Monitor at 115200 baud.
5. Read the table on the Serial Monitor and on the display.
6. Push BUTTON_1 to do the test again.

## 7. 1-bit test (`onebit_test/onebit_test.ino`)

This program tests the 1-bit (black and white) mode on a full text page.
You control it with commands in the Serial Monitor (115200 baud, "Newline").

| Command | Action |
|---|---|
| `s` | Run tests 1, 2 and 3 |
| `1` | Time against box height |
| `2` | Pulse time and black pass sweep (16 pages, 4 s each) |
| `3` | Ghosting test (20 page turns, then a full refresh) |
| `n` or BUTTON_1 | Next page with the current settings |
| `f` | Full 16-grey refresh |
| `p 400` | Set black pulse time (10 to 2000, unit 0.1 us) |
| `t 50` | Set white pulse time (5 to 100, unit 1 us) |
| `b 3` | Set black passes (1 to 8) |
| `w 3` | Set white passes (0 to 8) |
| `c 2` | Set clear mode (0 = white pulses, 1 = one clear cycle, 2 = balanced, default) |
| `a 15` | Full refresh after each 15 page turns (0 = off) |
| `e 2` | Erase passes on changed pixels only (0 to 8) |
| `g` | Full refresh with 16 grey levels (old method) |
| `?` | Show the settings |
