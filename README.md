# VideoEditJogWheel · Firmware 1.1.0

![Qrome Jog Wheel beside a video editing timeline. Find the frame. Make the cut.](images/jog-wheel-banner.png)

An RP2040-Zero USB keyboard for DaVinci Resolve on Windows and macOS.
Give the timeline focus before using it. Shortcuts go to the active app.

## Control layout

![Jog wheel controls with USB at the top. Clockwise from lower left, Key 1 plays or stops playback, Key 2 selects the previous clip, Key 3 deletes and Key 4 ripple deletes. Turn the wheel to jog or press it to split at the playhead.](images/jog-wheel-controls.svg)

With the wheel closest to you, the keys run clockwise from **1** at the
lower left to **4** at the lower right.

## Choose a computer

Hold **Key 1 for Windows** (blue) or **Key 2 for macOS** (white) while
plugging in the board. Release when the LED lights. The selection is saved
in flash. With neither or both held, the previous setting stays in effect.
The first boot defaults to Windows. Repeat when switching platforms.

The startup color lasts half a second, then the LED returns to dim blue.
This is a manual selection because USB keyboard timing cannot reliably
identify the host.

## Controls and wiring

![Exposed circuit board with the RP2040-Zero between the two pairs of switches and the EC11 encoder at the front.](images/jog-wheel-pcb.png)

*The board image is an AI-generated illustration. Use the pin assignments below for wiring.*

Connect each switch between its GPIO and GND. Connect the EC11 common to
GND, A to GP3 and B to GP2. Inputs use internal pull-ups. The onboard
WS2812 uses GP16.

| Control | Tap or turn | Hold for at least 600 ms |
| --- | --- | --- |
| Wheel | Left or Right arrow, 1, 5 or 10 frames per click | — |
| Wheel press · GP4 | Split at playhead (Ctrl+\\) | — |
| Key 1 · GP11 | Play/stop (Space) | Undo (Ctrl+Z) |
| Key 2 · GP12 | Previous clip (Left, then Ctrl+Left) | Deselect all (Ctrl+Shift+A) |
| Key 3 · GP9 | Delete (Backspace) | — |
| Key 4 · GP10 | Delete and close gap (Shift+Backspace) | — |

macOS uses Command wherever Ctrl appears. Buttons act on release after
30 ms of debounce. A dash means no action. Check your Resolve keyboard
preset if a shortcut does something different.

## Hardware and parts

| Component | Quantity | Product link | Notes |
|---|---:|---|---|
| Custom Qrome PCB | 1 | Link Coming Soon | Blank Jog Wheel board |
| RP2040-Zero | 1 | [Amazon](https://link.amazon/B0eMhtlG5) | Includes the WS2812 RGB LED |
| EC11 rotary encoder | 1 | [Amazon](https://link.amazon/B01p3ueAx) | Detented with a push button and knob |
| Mechanical keyboard switches | 4 | [Amazon](https://link.amazon/B0evENzrz) | One per editing key |
| Mechanical keycaps | 4 | [Amazon](https://link.amazon/B04ojlk5Q) | Match the switch stems |
| Jog wheel knob | 1 | Included with encoder | No separate purchase needed |
| M2 × 8 mm self-tapping screws | 7 | [Amazon](https://link.amazon/B01lMGCoX) | 3 for the PCB and 4 for the case top |

## 3D printable case and assembly

Both STL files are included in the [3D Printable Case](3D%20Printable%20Case/) folder. Print one of each part.

| [Download the base STL](3D%20Printable%20Case/Keypad%20Jogwheel%20base.stl) | [Download the top STL](3D%20Printable%20Case/Keypad%20Jogwheel%20top.stl) |
| --- | --- |
| Holds the PCB on the printed mounting posts. | Fits over the switches and encoder, with a window for the onboard buttons and LED. |

Disconnect USB and leave the keycaps and knob off until the top is in place. Select any photo for a closer look.

| 1. Align the parts | 2. Seat the PCB | 3. Fit the top |
| :--- | :--- | :--- |
| [![Printed base, top and assembled PCB laid out separately](images/PXL_20260314_181528390.jpg)](images/PXL_20260314_181528390.jpg) | [![PCB seated in the base with the encoder shaft at the front](images/PXL_20260314_181549594.jpg)](images/PXL_20260314_181549594.jpg) | [![Finished keypad with the top secured, keycaps fitted and knob installed](images/PXL_20260314_195003553.jpg)](images/PXL_20260314_195003553.jpg) |
| Match the USB-C port to the notch at the back of the base. | Lower the PCB onto the posts. Check that it sits flat and the USB port is accessible, then secure it with **3 screws**. | Guide the top over the switches and encoder shaft. Secure it with **4 screws**, one at each corner, then fit the keycaps and knob. |

Check that all four keys move freely and the knob turns and clicks without rubbing the case.

## Build and upload

1. In Arduino IDE preferences, add the [Philhower board index](https://github.com/earlephilhower/arduino-pico/releases/download/global/package_rp2040_index.json) to Additional Boards Manager URLs.
2. Install **Raspberry Pi Pico/RP2040/RP2350** by Earle Philhower in Boards Manager and **Adafruit NeoPixel** in Library Manager.
3. Open `JogWheelBoard/JogWheelBoard.ino`. Choose **Waveshare RP2040 Zero** and set **Tools → USB Stack → Adafruit TinyUSB**. Use the core's bundled TinyUSB and EEPROM libraries.
4. Verify and upload. For the first upload, hold BOOT while connecting USB, then release it and select the UF2 drive if prompted.

## Accelerated jogging

The first click and the first click after a reversal move one frame.
Subsequent clicks in the same direction use the time since the last click.

![Assembled keypad with a black jog wheel at the front of the tan enclosure and four keys behind it.](images/jog-wheel-studio.png)

| Time between clicks | Target frames per click |
| --- | --- |
| Over 100 ms | 1 |
| 46–100 ms | 5 |
| 45 ms or less | 10 |

Each frame uses a separate arrow press. The firmware buffers up to ten
unsent frames. Very fast spins can move fewer frames than the table suggests.
Reversing direction or issuing a button command cancels leftover jog steps.
USB suspend or disconnect clears pending commands.

In `JogWheelBoard/config.h`, set `ACCELERATED_JOG` to `false` for one frame
per click, or adjust `FAST_MS` and `MEDIUM_MS`. Smaller thresholds require
faster turns. Rebuild and upload after changes.

## Check the wheel

Each click lights the LED turquoise for forward or pink for reverse.
The light fades over 300 ms after the last click, then returns to dim blue.

On a paused timeline, turn ten clicks forward and ten back, leaving
at least 150 ms between clicks. The playhead
should return to its starting frame. A partial turn and return should
send nothing. Set `REVERSE_ENCODER` to `true` if direction is reversed. If two clicks
consistently move one frame, try changing `COUNTS_PER_DETENT` from 4 to 2
for a half-step encoder and upload again.

Try a fast turn, then reverse one click. The first reverse click should
move one frame. Check the position before using either delete command.

## Compatibility and troubleshooting

An earlier build was tested on Windows. Version 1.1.0 still needs hardware
testing. The macOS profile has not been tested on a Mac, particularly the
Key 2 previous-clip sequence. Check the Edit page shortcuts in Resolve's
Keyboard Customization if your preset differs.

Open Serial Monitor at 115200 baud to see the firmware version, saved
platform and acceleration setting. If the platform is wrong, reconnect
while holding the appropriate startup key.
