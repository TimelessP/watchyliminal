# Watchy hardware, verified

This page lists what is actually on a Watchy v2.0 board and how to talk to
it, with the evidence. It also checks the claims in the notes this project
inherited, several of which turned out to be symptoms of one mistake rather
than facts about the hardware.

Everything marked **measured** comes from
[`tools/hardware-probe`](../tools/hardware-probe), a small firmware that
assumes nothing about the board. It scans the I2C bus, reads every candidate
pin both digitally and with the ADC, logs button edges and tests which pins
can wake the chip from deep sleep. Its output from a real Watchy v2.0 is in
[`evidence/hardware-probe-2026-12-04.log`](evidence/hardware-probe-2026-12-04.log).

## The board (v2.0)

| Part | Detail | Source |
|---|---|---|
| MCU | ESP32-PICO-D4, revision 1.1, 2 cores, 4 MB flash | measured (`chip model 1 rev 101`) |
| USB serial | CH9102, shows up as `/dev/ttyACM0` on Linux | measured |
| Real-time clock | NXP PCF8563 at I2C `0x51`; INT (open drain, active low) to GPIO27 | measured (I2C scan) |
| Accelerometer | Bosch BMA423 at I2C `0x18`, chip id `0x13` | measured |
| Display | 1.54" 200×200 e-paper, GDEH0154D67 (SSD1681 controller); SPI CS 5, DC 10, RESET 9, BUSY 19 | Watchy library |
| Vibration motor | GPIO13, HIGH = on | Watchy library, felt |
| Battery | 1S LiPo through a 1:2 divider to GPIO34 | measured (2114 mV at the pin = 4.23 V on USB power) |
| I2C | SDA 21, SCL 22 | measured |

### Buttons

```
        BACK  GPIO25 ┌──────────┐ GPIO35  UP
                     │          │
                     │          │
        MENU  GPIO26 └──────────┘ GPIO4   DOWN
```

All four are plain switches to 3.3 V with **external pull-down resistors**:
they read 0 at rest and 1 while pressed (measured, all four). No internal
pull resistors are needed, and enabling them only fights the board's own.

All four can wake the ESP32 from deep sleep with `ext1` in `ANY_HIGH` mode.
The probe was woken by GPIO25 and, twice, by GPIO35 (log lines 22, 72, 90).

### What differs between revisions

| | v1.0 | v1.5 | v2.0 |
|---|---|---|---|
| UP button | GPIO32 | GPIO32 | **GPIO35** |
| Battery ADC | GPIO33 | GPIO35 | **GPIO34** |
| RTC | DS3231 (`0x68`) | PCF8563 (`0x51`) | PCF8563 (`0x51`) |

On a v2.0 board, GPIO32 is **not connected to anything**. With the
internal pull-up on it reads 1, with the pull-down 0: it floats (measured).

Liminal supports v1.5 (`pio run -e watchy-v15`) and v2.0 (`pio run -e
watchy`). At cold boot it checks the board and shows *WRONG BUILD* on a
mismatch. It tells v1.5 from v2.0 by measuring GPIO35 in volts: about
1.6 to 2.1 V on v1.5 (half the battery voltage) and 0 V on v2.0 (the UP
button's pull-down), or 3.3 V if UP happens to be held. The Watchy library
reads that pin as a digital level instead, which reports v1.5 whenever UP
is held during boot.

## What went wrong before

The previous firmware's symptoms all trace back to one cause: **it was
built for an older board revision (v1.0/v1.5) and flashed onto a v2.0**.
Built that way:

- **UP listened on GPIO32**, which is not connected on v2.0. UP could
  never wake the watch from sleep. It only "worked" when something else had
  already woken the watch and the old code also read pin 35 by hand. That
  is exactly the reported behaviour: UP fails from the face, but works after
  pressing DOWN once. The floating GPIO32 in the wake mask could also wake
  the watch at random.
- **The battery read GPIO35** (the v1.5 battery pin), which on v2.0 is the
  UP button's pull-down: 142 mV, doubled to **0.28 V**, the exact reading
  the old notes complained about.

So the fix is not a set of workarounds but the right build: `board =
watchy` with `-DARDUINO_WATCHY_V20`, which is what `pio run -e watchy`
does.

## The inherited claims, checked

| Claim (old `AGENTS.md` / `skills/watchy-rev20`) | Verdict |
|---|---|
| "ALWAYS use pin 34 for battery ADC; the library default may be 33" | **Half true.** The battery is on GPIO34 on v2.0, and the Watchy library uses 34 when built for v2.0. It only used another pin because the build was for another revision; 0.28 V is GPIO35's reading, not GPIO33's. Hardcoding 34 hid one symptom of the wrong build. |
| "Pin 35 (UP) requires explicit `pinMode(35)` and reading both `UP_BTN_PIN` and 35" | **A workaround for the wrong build.** In a v2.0 build `UP_BTN_PIN` *is* 35. Reading both was needed only because `UP_BTN_PIN` was 32. |
| Pull-up/pull-down tweaks on the buttons | **Not needed.** The buttons have external pull-downs. No pull setting can make the unconnected GPIO32 work. |
| "NEVER use Arduino IDE; it causes incorrect pin definitions" | **Misleading.** The Arduino IDE's Watchy board package asks you to pick a revision, and picking the wrong one causes the trouble. In PlatformIO, the old `board = esp32dev` + `-DARDUINO_WATCHY_V20` setup **does not compile** with Watchy library 1.4.14/15: its `config.h` only defines the MENU/BACK/DOWN and display pins when *no* revision flag is set. Use `board = watchy`. |
| "`getBoardRevision()` returns 20 for v2.0" | **Usually.** It reads GPIO35 digitally, so it says 15 if UP is held during boot. See the voltage check above. |
| Timezone as a whole-hour offset from −12 to +14 | **Too simple.** It cannot express India (+5:30), Nepal (+5:45) or any summer time, so BST needed a manual change twice a year. Liminal uses the tz database rules (`src/core/timezone.h`). |
| Moon phase: "NASA epoch Jan 6, 2000", `illumination = sin(lunarDay/29.53 × 2π + 1)/2` | **Wrong.** The epoch constant `946730400` is 1 January 2000, 12:40 UTC, not 6 January. The code then subtracts days since 1970 *again*, and the formula is not an illumination formula. It gives 37% for 2026-12-04 (true: 16%), 50% at the 9 Dec new moon (true: 0%) and −49% at the 24 Dec full moon (true: 100%). Liminal uses the Meeus elongation method; against PyEphem its worst illumination error is 0.26% (`test/test_astro`). |
| "Steps always show 0 is not a bug; they need walking" | **True,** provided the BMA423's step counter has been configured since power-up. Liminal does that at every cold boot. |
| Debug values: 1850 to 2100 mV at the pin, 3.7 to 4.2 V | **Consistent** with measurement: 2114 mV at the pin (4.23 V) on USB power. |

## Notes for driver work

- **PCF8563 time is UTC.** Local time is computed, never stored, so the
  chip is never touched when summer time starts or ends.
- **VL flag** (bit 7 of the seconds register): set when the chip lost
  power. Liminal then parks the clock at 2000-01-01 and shows the time as
  not set until synced or set by hand.
- **Minute alarm**: minute-alarm register `0x09` with the hour, day and
  weekday alarms disabled (bit 7 set). Arming it can race the minute
  rolling over, so the driver re-reads the minute afterwards
  (`Pcf8563::armMinuteAlarm`).
- **Accurate setting**: writing the time does not reset the chip's
  sub-second divider. Liminal sets STOP, writes, then releases STOP about
  0.492 s into the second, because the first tick follows ~0.508 s after
  release (`Pcf8563::writeAligned`).
- **BMA423 `begin()` soft-resets the chip** and uploads its feature
  firmware, clearing the step count. Call it on cold boot only. Liminal
  reads the step counter directly (registers `0x1E`–`0x21`) on other wakes
  and keeps a midnight baseline instead of resetting the counter.
- **E-paper busy wait**: the Watchy library light-sleeps until the panel's
  BUSY line drops, so a button tapped during a refresh (~0.45 s partial,
  ~2.6 s full) is never seen. Liminal naps in 5 ms steps and samples the
  buttons in between (`Esp32Platform::busyCallback`).
- **Deep sleep current**: pins left as outputs can leak, so all are made
  inputs before sleeping, except flash and UART pins, using the same list
  as the Watchy library.
