---
title: "SSTL Multi-Mission Rover: Technical Report and Code Review"
subtitle: "Arduino rover firmware, nRF24L01 remote controller and LabVIEW ground-station VIs"
author: "Mohamed Ashraf Abdelgawad"
date: "December 2026"
---

# 1. Summary

The SSTL rover is a single Arduino-based car that performs three missions from one firmware image, `SSTLadjusted.ino`:

| Mission (in code) | What it does | Controlled by |
|---|---|---|
| **1** | Reads a TCS3200 color sensor, streams R, G, B values to a PC and drives from PC commands | LabVIEW over the serial link |
| **2** | Follows a line or path with three IR sensors and the steering servo | Autonomous |
| **3** (default) | Manual driving with throttle, steering and a horn | Hand-held nRF24L01 remote |

A second Arduino (a Nano) in a hand-held remote reads two joysticks and five switches and sends them to the rover over an nRF24L01 radio link (`Remotecode.ino`). Two LabVIEW VIs act as ground stations for the color mission:

- **`SpaceTokTok_VISA.vi`** talks to the rover firmware over a VISA serial port. It parses the color data, calibrates it, shows the color, logs to Excel, and sends driving commands from on-screen buttons or the keyboard.
- **`SpaceToktokLINX.vi`** takes a different approach. With LINX firmware loaded on the Arduino, LabVIEW drives the color sensor, motors and servo pin by pin, so no custom sketch is involved.

The review below found several defects that stop parts of the system from working as intended. The most important are:

- The commands the VISA VI sends do not match what the firmware expects.
- The second motor's speed is never set in manual mode.
- The right-hand steering mapping is wrong.
- On an Uno-class board, the motor pins collide with the radio's SPI pins.

Section 6 lists every finding, and section 7 gives the corrections.

**Mission numbering.** In the code, mission 2 is the IR path-following mission and mission 3 is manual control, the reverse of how they are sometimes described. This report uses the numbering in the code.

# 2. System architecture

![System architecture](../images/system_architecture.png)

## 2.1 Radio link

Both boards use the RF24 library with the same settings:

| Setting | Value |
|---|---|
| CE / CSN pins | A4 / A3 (both boards) |
| Address | `{0x39, 0x38, 0x39, 0x31, 0x31}` (ASCII "98911") |
| Data rate | 1 Mbps |
| PA level | `RF24_PA_HIGH` |
| Auto-acknowledge | Off (fire-and-forget) |
| Payload | `Remote_Data`, 7 bytes |

The payload structure, identical on both sides:

| Byte | Field | Source on the remote | Used by the rover |
|---|---|---|---|
| 0 | `j1PotY` | Joystick 1 Y (A0), mapped 0 to 255 | Throttle in mission 3 |
| 1 | `j1Button` | Horn button (D11), active low | Buzzer in mission 3 |
| 2 | `j2PotX` | Joystick 2 X (A1), mapped 0 to 255 | Steering in mission 3 |
| 3 | `Mission1` | Switch on D2, active low | Selects mission 1 |
| 4 | `Mission2` | Switch on D4, active low | Selects mission 2 |
| 5 | `TCSstate` | Switch on D9 | Not used |
| 6 | `IRSstate` | Switch on D7 | Not used |

All switches use `INPUT_PULLUP`, so a closed switch reads `0`. Idle values are 127 for the joysticks and 1 for the switches.

## 2.2 Rover pin map (`SSTLadjusted.ino`)

| Function | Pins |
|---|---|
| Motor driver direction | IN1 = D13, IN3 = D12 |
| Motor driver enable (PWM) | ENA = D10, ENB = D11 |
| Buzzer | D7 |
| TCS3200 | S0 = D6, S1 = D5, S2 = D3, S3 = D4, OUT = D2 |
| IR sensors | A0 (left), A1 (centre), A2 (right) |
| Steering servo | A5 |
| nRF24L01 | CE = A4, CSN = A3, plus the board's hardware SPI pins |

Only one direction pin per motor is driven (IN1, IN3). Forward sets both high and backward sets both low, so IN2 and IN4 must be wired to fixed levels or through an inverter on the driver board.

# 3. Rover firmware (`SSTLadjusted.ino`)

## 3.1 Main loop and mission selection

On every received radio packet the rover re-evaluates the mission:

```
if Mission1 == 0      -> mission = 1
else if Mission2 == 0 -> mission = 2
else                  -> mission = 3   (manual)
```

The selected mission function then runs once per loop. Because the mission is recomputed from the switch states on every packet, **momentary push buttons would only hold a mission while pressed**. Latching (toggle) switches are needed for missions 1 and 2. If no packet arrives, `mission` keeps its last value.

## 3.2 Mission 1: color detection and LabVIEW control

1. The TCS3200 output scaling is set to 20 % (S0 high, S1 low).
2. For each color, the filter is selected with S2/S3 (red LL, green HH, blue LH) and the low-pulse width is measured with `pulseIn(OUT, LOW)`.
3. Each pulse width is mapped linearly from 0 to 550 µs onto 255 to 0 (a shorter pulse means more light) and clamped to 0 to 255.
4. The values are printed as `R:<r>,G:<g>,B:<b>` on the serial port at 9600 baud.
5. If serial data is waiting, up to 32 bytes are read and compared with `FWD`, `BWD`, `LEFT`, `RIGHT` and `STOP`. FWD drives forward at PWM 200, BWD backward at 150, LEFT and RIGHT set the servo to 60° and 120°, and STOP centres the servo.

The code comment calls this link "Bluetooth control from LabVIEW", which suggests a serial Bluetooth module on the hardware serial pins (D0/D1). A USB cable works the same way.

## 3.3 Mission 2: IR path following

The three IR sensors are read digitally. The logic only covers single-sensor cases:

| IR1 (left) | IR2 (centre) | IR3 (right) | Action |
|---|---|---|---|
| 0 | 1 | 0 | Forward, servo 90° (straight) |
| 1 | 0 | 0 | Forward, servo 60° (left) |
| 0 | 0 | 1 | Forward, servo 120° (right) |
| any other | | | No change: keeps the previous command |

This is bang-bang steering with three fixed angles. Motor speed is never set in this mission (see finding F4).

## 3.4 Mission 3: manual control (default)

- **Throttle** (`j1PotY`): below 110 is reverse, above 140 is forward, and between them is a dead band with the motors stopped. Speed is mapped onto 0 to 255 PWM.
- **Steering** (`j2PotX`): below 110 maps onto 90° down to 0°, above 140 should map onto 90° up to 180°, and the dead band centres the servo at 90°.
- **Horn**: pressing joystick button 1 starts a 590 Hz tone on the buzzer.

# 4. Remote controller (`Remotecode.ino`, Arduino Nano)

The remote reads joystick 1's Y axis (A0) and joystick 2's X axis (A1), scales each from 10 bits to 8 bits, reads the five switches, and transmits the 7-byte packet as fast as the loop runs, with no delay. The radio is configured (`radio.begin()`, address, data rate, PA level) **inside `loop()`**, so it is re-initialized before every packet.

# 5. LabVIEW ground stations

## 5.1 `SpaceTokTok_VISA.vi`: serial (VISA) ground station

![VISA VI front panel](../images/labview/visa_front_panel.png)

![VISA VI block diagram](../images/labview/visa_block_diagram.png)

**Structure.** The VISA serial port is configured at 9600 baud with 8 data bits, then one while loop holds two case structures, each switched from the front panel:

1. **Color detection (left).**
   - VISA Read (byte count 1000; the read ends at the line-feed termination character).
   - The string is split at the commas, and each part goes through Decimal String To Number.
   - Each channel is calibrated with `225 × (x − min) / (max − min)`, the calibrated R, G, B values are combined with RGB to Color, and they are shown on a color box and three numeric indicators.
   - With **Save to Excel** on, the three values are built into dynamic data named Red, Green and Blue and written with Write To Measurement File (`fmll.xlsx`).
2. **Rover control (right).**
   - **Mouse control:** four front-panel buttons write one character each: Up → `F`, Down → `B`, Left → `L`, Right → `R`.
   - **Keyboard control:** an event structure on *Key Down* selects on the character code and writes `F` for **w**, `B` for **s**, `R` for **d**, `S` for **x**, and `L` for **a**. The **a** case is also the *Default* case.

![Keyboard event cases (a, d, s, w)](../images/labview/visa_keyboard_cases.png)

## 5.2 `SpaceToktokLINX.vi`: LINX direct-I/O ground station

![LINX VI front panel](../images/labview/linx_front_panel.png)

![LINX VI block diagram](../images/labview/linx_block_diagram.png)

This VI runs with the **LINX firmware** on the Arduino instead of `SSTLadjusted.ino`. LabVIEW controls every pin itself through LINX Open Serial (9600 baud).

**Initialization:**

- Digital Write on channels 7 and 8 (labelled "Turn IRS sensors off & TCS sensor ON").
- Digital Write on channels 14 and 15 (TCS3200 S0/S1, "Set Frequency to 20%").
- Servo Open on channel 6.

**Color detection** runs in a 50 ms loop:

- For each color, Digital Write on channels 17 and 16 (S2/S3) selects the filter, then Digital Read Pulse Width reads channel 18 (the sensor output, active low).
- A formula node calibrates each channel: `R = 225 × (1 − (FR − r_min)/(r_max − r_min))`, and the same for G and B.
- The result drives the color display and the Excel log, as in the VISA VI.

**Rover control** runs in a 10 ms loop:

- *Mouse control* (when the keyboard switch is off) sets the PWM duty cycle on channels 5 and 3 from the **Motors Speed Control** slider. It also sets the servo pulse width on channel 6 to `5.555 × angle + 1000` µs, which maps 0° to 180° onto 1000 µs to 2000 µs.
- *Keyboard control* acquires the pressed keys and runs this formula node, copied exactly from the VI:

```c
int thrust =0;
if (L10 == 1) {D= D - 10; }
if (R10== 1) { D = D + 10; }
if (D > 180) {D = 180; }
if (D < 0) { D = 0; }
if (L == 1) {D=55; }
if (R== 1) { D =115;}
float PWM = (5.555 * D) + 1000;
if (S == 1) {Thrust=0; }
if (F== 1) { Thrust =255; }
if (G==1) { Thrust =200; }
if (H==1) { Thrust =140; }
if (Thp10 == 1) {Thrust = Thrust +10; }
if (Thm10 == 1) { Thrust = Thrust - 10; }
```

| Key | Effect |
|---|---|
| A / D | Steer to 55° / 115° |
| ← / → | Steering −10° / +10° (clamped 0 to 180°) |
| S | Stop (thrust 0) |
| F / G / H | Thrust 255 / 200 / 140 |
| ↑ / ↓ | Thrust +10 / −10 |
| W | Forward: channels 4 and 2 high |
| X | Backward: channels 4 and 2 low |

**LINX pin map** (Arduino Uno numbering, where channels 14 to 19 are A0 to A5): motor PWM on D5 and D3, direction on D4 and D2, servo on D6, TCS3200 S0/S1 on A0/A1, S2/S3 on A3/A2, OUT on A4, and IR/TCS power control on D7 and D8.

![LINX mouse-control case](../images/labview/linx_mouse_control_case.png)

# 6. Code review: findings

Severity: **High** means the feature does not work as intended, **Medium** means it works but is unreliable or unsafe, and **Low** covers style or robustness issues.

| # | Sev. | Where | Finding |
|--|----|------|--------------------------------------|
| F1 | High | VISA VI ↔ firmware, mission 1 | **Command mismatch.** The VI sends single characters (`F`, `B`, `L`, `R`, `S`), but the firmware compares the received text with `FWD`, `BWD`, `LEFT`, `RIGHT` and `STOP`. `strcmp("F", "FWD")` is never 0, so **no LabVIEW driving command is ever executed**. One side must be changed to match the other (see 7.1). |
| F2 | High | Firmware, mission 3 | **Motor B never gets a speed.** Both branches assign `motorSpeedA` twice, and `motorSpeedB` is only ever set to 0, so `analogWrite(ENB, 0)` keeps the second motor stopped. It is a copy-paste error; the second line should set `motorSpeedB`. |
| F3 | High | Firmware, mission 3 | **Right steering is mis-mapped.** `map(Steering, 140, 255, 0, 255)` makes the angle jump from 90° to 0° just past the dead band (a full left turn), then sweep up to 255°. The servo clamps that at 180°. It should be `map(Steering, 140, 255, 90, 180)`. |
| F4 | High | Firmware, mission 2 | **No speed in path following.** Mission 2 only sets direction pins and the servo. ENA and ENB keep whatever duty cycle was set last, so after manual mode with the stick centred (speed 0) the rover sits still. |
| F5 | High (Uno/Nano) | Firmware pin map | **Pins collide with the radio's SPI.** On an Uno or Nano the nRF24L01 uses hardware SPI on D11 (MOSI), D12 (MISO) and D13 (SCK), and the sketch also uses D13 (IN1), D12 (IN3) and D11 (ENB). Writing those pins corrupts radio traffic and makes the motors twitch with SPI activity. This is not an issue on a Mega (SPI on D50 to D52). |
| F6 | Medium (Uno/Nano) | Firmware pin map | **Servo library disables PWM on D9 and D10.** `Servo` takes over Timer1, so `analogWrite(ENA = 10)` no longer gives a variable speed on an Uno or Nano. |
| F7 | High (Nano) | Remote | **The horn button is on D11, the SPI MOSI pin.** `digitalRead(11)` returns the state of the SPI data line, so the horn bit is meaningless, and the switch can disturb transmissions while pressed. |
| F8 | Medium | Firmware + VISA VI | **The color string cannot be parsed as sent.** The firmware prints `R:123,G:45,B:67`, and the VI splits at commas and converts each part with Decimal String To Number. A part such as `R:123` starts with a letter, so the conversion returns 0. Either print bare numbers (`123,45,67`) or parse with Scan From String using `R:%d,G:%d,B:%d`. |
| F9 | Medium | Firmware + VISA VI | **Debug text shares the data stream.** "Mission 1 Selected" is printed on every received radio packet on the same serial port that carries the color data, so LabVIEW also receives those lines and misreads them. |
| F10 | Medium | Firmware + VISA VI | **The color is calibrated twice.** The firmware already maps pulse widths onto 0 to 255, then the VISA VI applies a second min/max calibration meant for raw sensor readings. |
| F11 | Medium | Both VIs | **The calibration scale uses 225, not 255,** so full brightness reaches only 225. If min and max are left at their default of 0, the calibration also divides by zero. |
| F12 | Medium | VISA VI | **The keyboard event structure has no timeout.** It sits in the same while loop as the color reading, so with keyboard control on, the loop waits for a key press and the color display only updates after each key. Wire a timeout (for example 50 ms) to the event structure, or move it to its own loop. |
| F13 | Medium | VISA VI | **Any unrecognized key turns the rover left,** because `a` (97) is also the *Default* case. Default should send nothing, or `S`. |
| F14 | Medium | Firmware, mission 1 | **Serial reads block.** `Serial.readBytes(buf, 32)` waits for 32 bytes or the 1 s timeout on every command, which adds up to a second of lag. Use `readStringUntil('\n')` with a short `Serial.setTimeout()`. `STOP` also only centres the servo and does not stop the motors. |
| F15 | Medium | Firmware | **No radio failsafe.** If the link drops, mission 3 keeps driving on the last packet. Stop the motors when no packet has arrived for, say, 300 ms. |
| F16 | Low | Firmware, mission 3 | **The horn never stops.** `tone()` is called but there is no `noTone()`, so once the horn is pressed it sounds until reset. |
| F17 | Low | Remote | **The radio is re-initialized every loop,** and there is no transmit pacing. Move the radio setup into `setup()` and send at a fixed rate (for example every 20 ms). |
| F18 | Low | LINX VI | **No limits on thrust or duty cycle.** Thrust is not clamped (↑ can take it above 255), and the duty cycle is sent as 0 to 255. LINX *PWM Set Duty Cycle* normally expects a fraction from 0 to 1, so scale by 1/255 and clamp. Check this against your LINX version. |
| F19 | Low | LINX VI vs firmware | **The two pin maps differ** (for example servo D6 in LINX and A5 in the firmware, color OUT A4 and D2). The two ground stations are for different wirings, so record which harness each one needs. |
| F20 | Low | Firmware | **`TCSstate` and `IRSstate` are sent but never used,** and the IR sensors' unhandled states (none or several active) leave the last command in place. |

# 7. Recommended corrections

These are code-level fixes for the findings above. They have **not** been tested on the hardware.

## 7.1 Make the VISA commands match (F1, F14)

The simplest fix is in the firmware: accept the single letters the VI already sends.

```cpp
if (Serial.available()) {
  char c = Serial.read();
  switch (c) {
    case 'F': moveForward();  analogWrite(ENA, 200); analogWrite(ENB, 200); break;
    case 'B': moveBackward(); analogWrite(ENA, 150); analogWrite(ENB, 150); break;
    case 'L': turnLeft();  break;
    case 'R': turnRight(); break;
    case 'S': analogWrite(ENA, 0); analogWrite(ENB, 0); SteeringServo.write(90); break;
  }
}
```

## 7.2 Manual mode: speed of both motors and steering (F2, F3, F16)

```cpp
if (throttle < 110) {
  moveBackward();
  motorSpeedA = map(throttle, 110, 0, 0, 255);
  motorSpeedB = motorSpeedA;
} else if (throttle > 140) {
  moveForward();
  motorSpeedA = map(throttle, 140, 255, 0, 255);
  motorSpeedB = motorSpeedA;
} else {
  motorSpeedA = motorSpeedB = 0;
}
...
if (Steering < 110)      Degree = map(Steering, 110, 0, 90, 0);
else if (Steering > 140) Degree = map(Steering, 140, 255, 90, 180);
else                     Degree = 90;
...
if (!data.j1Button) tone(BUZZ, 590); else noTone(BUZZ);
```

## 7.3 Path following speed (F4)

At the start of `mission2()`, set a cruise speed, for example `analogWrite(ENA, 150); analogWrite(ENB, 150);`. Add an "all sensors off" case that stops the rover or keeps the last turn for a short time.

## 7.4 Pin map on an Uno or Nano (F5, F6, F7)

On an Uno, D11 to D13 belong to the radio's SPI, and the Servo library takes D9 and D10 off PWM. That leaves D3, D5 and D6 as usable PWM pins. One layout that fits:

| Signal | Now | Suggested |
|---|---|---|
| TCS3200 S0 / S1 | D6 / D5 | Hard-wire S0 to 5 V and S1 to GND (the code only ever uses the fixed 20 % setting) |
| ENA / ENB (PWM) | D10 / D11 | D5 / D6 |
| IN1 / IN3 | D13 / D12 | D8 / D9 |
| S2, S3, OUT, buzzer, IR, servo, radio CE/CSN | unchanged | unchanged |

On the remote, move the horn button from D11 to a free pin such as D3, D5 or D6.

## 7.5 Serial data format (F8, F9, F10)

- Print only the numbers, one line per sample: `Serial.print(RED); Serial.print(','); Serial.print(GREEN); Serial.print(','); Serial.println(BLUE);`
- Remove or guard the "Mission X Selected" prints, for example by printing only when the mission changes.
- Send either raw pulse widths, calibrated in LabVIEW, or calibrated 0 to 255 values with the LabVIEW calibration removed, not both.

## 7.6 Radio robustness (F15, F17)

On the rover, keep `unsigned long lastRx = millis();` updated on every received packet, and in `loop()`, if `millis() - lastRx > 300`, stop both motors and centre the servo. On the remote, move the radio setup into `setup()` and add `delay(20)` to the loop.

## 7.7 LabVIEW (F11, F12, F13, F18)

- Change the 225 constants to 255 and guard against `max == min`.
- Wire a 50 ms timeout to the keyboard event structure.
- Make the *Default* keyboard case send `S` or nothing, and give `a` its own case.
- Clamp thrust to 0 to 255, and convert it to a 0 to 1 duty cycle for LINX.

# 8. Files

| File | Description |
|---|---|
| `firmware/car/SSTLadjusted/SSTLadjusted.ino` | Rover firmware: missions 1 to 3 |
| `firmware/remote/Remotecode/Remotecode.ino` | Hand-held remote (Arduino Nano) |
| `labview/SpaceTokTok_VISA.vi` | Ground station over VISA serial |
| `labview/SpaceToktokLINX.vi` | Ground station using LINX direct I/O |
| `images/labview/` | Block diagrams, front panels and hidden case frames exported from LabVIEW 2026 Q1 |
