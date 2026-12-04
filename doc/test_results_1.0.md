# 📋 Test Results 1.0

Bench results for the [Test Plan](test_plan.md), recorded 2026-12-03 and 2026-12-04. Bench tests ran on the PCB with a top-row converter between the WeAct board and the PCB.

"Pass (reported)" means the check was tested in a separate session and reported as passing, with no value recorded here. Stages A, B and F to I have no recorded results.

## Board revisions

**ClearAir 1.0 failed:**

*   Wrong WeAct symbol top row (extra `NC`, missing `3V3`): the PCB nets on that row are shifted by one pin (`NRST` landed on `C13`). Workaround: the top-row converter. The library was fixed on 2026-12-01.
*   Wrong resistors fitted: `R34` was 6.8 Ω (needs 6.8 kΩ) and `R35` was 20 kΩ (needs 15 kΩ). Found by the test key check (C8).

**ClearAir 1.1 changes:**

*   Polarity indicators on both inputs (5V `D6`/`D7`, 12V `D4`/`D5`): green = + and - correct, red = + and - swapped.
*   `D8` yellow: fan 12V on (relay `K1` closed).

## Stage C: I/O by hand

| # | Check | Result | Measured |
| :--- | :--- | :--- | :--- |
| C1 | Relay on | Pass | |
| C2 | Relay off | Pass | |
| C3 | Buzzer on | Pass | |
| C4 | Buzzer off | Pass | |
| C5 | Status LED | Pass | |
| C6 | Level shifter high | Pass | |
| C7 | Level shifter low | Pass | |
| C8 | Test keys | Pass | After replacing `R34` and `R35` |
| C9 | Off-board keys | Pass (reported) | 2026-12-03: KEY1 0.25 V, KEY4 2.14 V (failed then) |
| C10 | I2C1 idle | Pass (reported) | |
| C11 | I2C2 idle | Pass | SDA and SCL idle high. The RTC does not answer (see E5) |

## Stage D: analog sensors and 80 mm fans

| # | Check | Result | Measured |
| :--- | :--- | :--- | :--- |
| D1 | MQ131 `J5` | Pass (reported) | |
| D2 | MQ131 output | Pass | 0.41 V in clean air (ADC over SWD). Ozone response not tested |
| D3 | MiCS-4514 `J6` | Pass (reported) | |
| D4 | MiCS-4514 outputs | Pass | Wired with 4 wires (`PRE` open, module has 100 kΩ to GND). `PA1` 0.04 V, 3.08 V with alcohol vapor, then recovered. `PA7` 1.6-2.6 V, drifting |
| D5 | SPS30 `J3` | Pass (reported) | |
| D6 | WS2812B `J9` | Pass (reported) | |
| D7 | RobotDyn `U5` logic side | Not tested | TRIAC module not fitted |
| D8 | 80 mm fans on | Pass | PWM driven over SWD. Front / rear: 780 / 650 RPM at 0%, 1150 / 1000 at 30%, 4770 / 4430 at 100% (2 pulses per revolution assumed). Relay off stops both. A mechanical click on the rear fan was found |
| D9 | Fan tach | Open | Tach signal read on both. Voltage not measured |
| D10 | 12V full load | Pass | 0.75 A peak, 0.725 A steady, fans at 100% plus buzzer |
| D11 | 5V full load | Pass | 0.28 A |
| D12 | Heat | Open | |

## Stage E: flash and existing firmware

| # | Check | Result | Measured |
| :--- | :--- | :--- | :--- |
| E1 | MCU found | Pass | Chip ID `0x469` over SWD |
| E2 | Build and flash | Pass | Flashed and running |
| E3 | Startup | Pass | Start-up completes (debugger). The STLINK VCP gave no log |
| E4 | Board LED | **Fail** | Toggles every 100 ms because of E5 |
| E5 | RTC | **Fail** | No answer: `hi2c2` error `0x04` (NACK) |
| E6 | Warm boot | Open | Blocked by E5 |
| E7 | Cold boot | Open | The button logic was inverted in the firmware, fixed 2026-12-04. Not rechecked |
| E8 | BME680 | Pass | 21 °C, 59 % humidity (debugger) |
| E9 | SPS30 | Open | Configure OK. Readings not recorded |
| E10 | MiCS-4514 | Open | Readings not recorded |
| E11 | MQ131 | Open | Configure OK. Warm-up not observed |
