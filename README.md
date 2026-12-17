# SSTL Multi-Mission Rover

> An Arduino rover with three missions (color detection with a LabVIEW ground station, IR path following, and manual radio control), plus a hand-held nRF24L01 remote built on an Arduino Nano.

![System architecture](images/system_architecture.png)

📄 **[Technical report and code review (PDF)](docs/SSTL_Technical_Report.pdf)** · [Markdown version](docs/Technical_Report.md)

## Overview

One rover runs all three missions from a single sketch. The mission is chosen from switches on the hand-held remote.

| Mission (in code) | What it does | Controlled by |
|---|---|---|
| **1** | Reads a TCS3200 color sensor, streams R, G, B to a PC, and drives from PC commands | LabVIEW over serial |
| **2** | Follows a path with three IR sensors and bang-bang servo steering | Autonomous |
| **3** (default) | Manual driving with throttle, steering and a horn | nRF24L01 remote |

The remote sends a 7-byte packet (two joystick axes, the horn button and four switches) at 1 Mbps. The rover selects the mission from that packet: mission 1 when switch 1 is on, mission 2 when switch 2 is on, otherwise manual.

## Hardware

| Rover | Remote |
|---|---|
| Arduino board | Arduino Nano |
| nRF24L01 (CE A4, CSN A3) | nRF24L01 (CE A4, CSN A3) |
| DC motor driver: IN1 D13, IN3 D12, ENA D10, ENB D11 | Joystick 1 Y → A0 (throttle) |
| Steering servo on A5 | Joystick 2 X → A1 (steering) |
| TCS3200 color sensor: S0 D6, S1 D5, S2 D3, S3 D4, OUT D2 | Mission switches on D2 and D4 |
| 3 IR line sensors on A0, A1, A2 | Horn button on D11, sensor switches on D7 and D9 |
| Buzzer on D7 | |

## LabVIEW ground stations

Two VIs drive the color mission, each with calibration, a live color display, Excel logging, and mouse or keyboard driving:

| VI | How it talks to the rover |
|---|---|
| [`SpaceTokTok_VISA.vi`](labview/SpaceTokTok_VISA.vi) | VISA serial link to the rover firmware: parses the color string and sends one-letter drive commands |
| [`SpaceToktokLINX.vi`](labview/SpaceToktokLINX.vi) | LINX firmware on the Arduino: LabVIEW drives the sensor, motors and servo pin by pin, without the custom sketch |

**VISA ground station**

![VISA front panel](images/labview/visa_front_panel.png)
![VISA block diagram](images/labview/visa_block_diagram.png)

**LINX ground station**

![LINX front panel](images/labview/linx_front_panel.png)
![LINX block diagram](images/labview/linx_block_diagram.png)

The diagrams and front panels were exported from LabVIEW 2026 Q1. Hidden case frames are in [`images/labview/`](images/labview).

## Code review

The [technical report](docs/SSTL_Technical_Report.pdf) walks through every file and lists 20 findings, each with a suggested correction. The most important:

- **Command mismatch (F1).** The VISA VI sends `F`, `B`, `L`, `R` and `S`, but the firmware waits for `FWD`, `BWD`, `LEFT`, `RIGHT` and `STOP`, so LabVIEW driving commands are never executed.
- **Manual mode (F2, F3).** The second motor's speed is never set, and right-hand steering jumps to full left before sweeping right.
- **Pin conflicts (F5 to F7).** On an Uno or Nano, the motor pins share D11 to D13 with the radio's SPI bus, the Servo library disables PWM on D10, and the remote's horn button sits on the SPI MOSI pin.
- **Color data (F8 to F11).** The `R:..,G:..,B:..` text can't be read by LabVIEW's number conversion, debug messages are mixed into the same stream, and the color is calibrated twice with a 225 scale instead of 255.

The suggested corrections have not been tested on the hardware.

## Repository structure

```
sstl-robotics/
├── firmware/
│   ├── car/SSTLadjusted/SSTLadjusted.ino    # Rover: missions 1–3
│   └── remote/Remotecode/Remotecode.ino     # Hand-held remote (Arduino Nano)
├── labview/
│   ├── SpaceTokTok_VISA.vi                  # Ground station over VISA serial
│   └── SpaceToktokLINX.vi                   # Ground station using LINX direct I/O
├── docs/
│   ├── SSTL_Technical_Report.pdf            # Technical report and code review
│   └── Technical_Report.md                  # Same report, readable on GitHub
└── images/
    ├── system_architecture.png
    └── labview/                             # Block diagrams, front panels, case frames
```

## Getting started

1. Install the **RF24** library (TMRh20) and the built-in **Servo** library in the Arduino IDE.
2. Upload `firmware/remote/Remotecode/Remotecode.ino` to the remote's Nano, and `firmware/car/SSTLadjusted/SSTLadjusted.ino` to the rover.
3. For the VISA ground station, open `labview/SpaceTokTok_VISA.vi`, choose the rover's serial port (USB or Bluetooth) at 9600 baud, and set the mission 1 switch on the remote.
4. For the LINX ground station, flash the LINX firmware to the Arduino with the LINX Firmware Wizard instead, then open `labview/SpaceToktokLINX.vi`. LINX needs its own wiring; see the pin map in the report.

## Tools

Arduino (C++) · RF24 / nRF24L01 · LabVIEW (VISA, LINX, Express VIs) · TCS3200 · IR sensors

## Author

**Mohamed Ashraf Abdelgawad**, Aerospace Engineering, Cairo University
[GitHub](https://github.com/mohamed-ashry21) · [LinkedIn](https://www.linkedin.com/in/mohammed-ashraf-2868a1339)
