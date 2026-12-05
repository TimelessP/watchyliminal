# Working on Liminal (notes for AI coding assistants)

Liminal is firmware for the Watchy e-paper watch (ESP32). Read
`docs/ARCHITECTURE.md` before changing code and `docs/HARDWARE.md` before
touching anything hardware-related.

## Commands

```sh
pio test -e native                        # all unit tests (run before every commit)
pio run -e sim                            # build the host simulator
uv run tools/screenshots/render.py        # render every face to build/screens/*.png
uv run tools/screenshots/render.py --tour "MDM UU M"   # render a button script
pio run -e watchy                         # build firmware for Watchy v2.0
pio run -e watchy -t upload               # flash (only when the user asks)
```

When you change anything visual, render it and **look at the PNGs**
before calling it done. Text that collides or clips is easy to miss in
code and obvious in a picture.

## Ground rules

- **Layers.** `src/core`, `src/gfx`, `src/ui` and `src/app` must not
  include Arduino or ESP-IDF headers. Hardware goes through `Platform`
  (`src/app/platform.h`), implemented in `src/platform/esp32` and
  faked in `src/platform/sim`.
- **Generated code** in `src/generated/` is never edited by hand. Change
  the source in `assets/` or the generator in `tools/` and rerun it.
- **Time is UTC** in the RTC and in all stored timestamps. Convert to local
  time only for display, using the home zone's `TimeZoneRule`.
- **Comments explain why.** Every file starts with a comment saying what it
  is for. Keep it that way: a reader should understand the code from the
  comments first.
- **Tests.** New logic in `core` or `app` comes with tests in `test/`.
  Reference data comes from an independent source (a generator in `tools/`),
  not from running the code under test.
- **Settings layout.** If you change `struct Settings`, bump
  `Settings::kVersion`.

## Hardware facts (verified on a real v2.0, see docs/HARDWARE.md)

- Buttons are active HIGH with external pull-downs: MENU 26, BACK 25,
  UP **35**, DOWN 4. No internal pulls and no "read two pins" tricks.
- Battery: GPIO**34**, 1:2 divider. A 0.28 V reading means the firmware was
  built for the wrong board revision; the fix is the build, not the pin.
- Build with `board = watchy` and `-DARDUINO_WATCHY_V20`. The combination
  `board = esp32dev` + `-DARDUINO_WATCHY_V20` does not compile with the
  Watchy library.
- `BMA423::begin()` resets the accelerometer and its step count; call it
  only on cold boot.
- Light sleep while the panel is busy hides button presses; the busy
  callback must keep sampling buttons (`Esp32Platform::busyCallback`).

## Things not to do

- Do not use the Arduino IDE or suggest it.
- Do not add `delay()` loops that wait for buttons; use
  `Platform::nextButton`.
- Do not flash the user's watch or push to GitHub without being asked.
