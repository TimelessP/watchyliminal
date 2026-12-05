# Architecture

Liminal is ordinary C++17 arranged in layers. Only the bottom layer knows
it is running on an ESP32; everything above it also builds on a PC, where
it is unit-tested and drawn by a simulator.

```
 src/main.cpp            wake-up: why are we awake? run the app, sleep
 ────────────────────────────────────────────────────────────────────────
 src/app/                the watch's behaviour: wake cycle, screen stack,
                         menus, editors, refresh policy, sync schedule
 src/ui/                 drawing faces and menus onto a Canvas
 src/gfx/                Canvas (200×200, 1 bit) and text rendering
 src/core/               pure logic: calendar, time zones, astronomy,
                         buttons, battery curve, settings, weather codes
 src/generated/          fonts, icons, zone table (made by tools/)
 ────────────────────────────────────────────────────────────────────────
 src/app/platform.h      the interface to the outside world
   src/platform/esp32/   the real watch
   src/platform/sim/     the simulator (host only)
```

Rules that keep it this way:

- `core`, `gfx`, `ui` and `app` include no Arduino or ESP-IDF headers.
  Anything hardware-shaped goes through `Platform` (`src/app/platform.h`).
- Drawing is done into a `Canvas`, and the platform decides how to show it
  (e-paper or PBM file).
- No dynamic allocation on the drawing path. The screen stack holds at most
  six screens.

## Directory map

| Path | What lives there |
|---|---|
| `src/core/civil_time` | days ↔ dates (proleptic Gregorian, Hinnant's algorithms), weekdays, ISO weeks |
| `src/core/timezone` | POSIX TZ rules (`GMT0BST,M3.5.0/1,M10.5.0`): parse, UTC ↔ local, gaps and overlaps, next transition |
| `src/core/zones` | the built-in city list: IANA id, rule, coordinates |
| `src/core/astro` | NOAA sunrise/sunset, Meeus moon phase, next new/full moon |
| `src/core/buttons` | debouncing, auto-repeat, the button that woke us |
| `src/core/settings` | the `Settings` record, defaults, validation |
| `src/gfx` | `Canvas`, fills and dithers, `drawText` for the Liminal Rounded fonts |
| `src/ui/faces/*` | one file per face |
| `src/ui/menu_ui` | menu list, titles, messages, keycap hints |
| `src/app/app` | the wake cycle and policies |
| `src/app/screens` | every interactive screen and the menu tables |
| `src/platform/esp32` | display, buttons, PCF8563 driver, BMA423, NVS, Wi-Fi, sleep |
| `src/platform/sim` | fake platform, gallery renderer, key-script runner |
| `tools/` | generators and the hardware probe (see the README) |
| `assets/` | font skeletons, icon pixel art, images: the *sources* of `src/generated` |
| `test/` | Unity tests, run on the host with `pio test -e native` |

## The wake cycle

The ESP32 is asleep almost all the time. Each wake runs `setup()` in
`src/main.cpp` from the top:

```
 wake cause            reason          what App::onWake does
 ───────────────────   ─────────────   ──────────────────────────────────
 power on / reset      kColdBoot       load settings, check the board,
                                       draw, sync if Wi-Fi is known
 RTC alarm (ext0)      kMinuteTick     midnight step roll-over, hourly
                                       chime, scheduled sync, redraw
 button (ext1)         kButton         interactive session (below)
```

After the app returns, `main` arms the RTC alarm for the next minute and
goes into deep sleep with two wake sources: the RTC's INT line (GPIO27,
`ext0`, low) and any button (`ext1`, any high). If the minute turned
while the app was busy, arming reports it and the minute is drawn before
sleeping, so the watch never sleeps showing a stale time.

### What survives sleep

- **RTC slow memory** (`PersistentState`, `src/app/state.h`): the current
  face, settings, refresh counter, step history, last weather, sync times.
  It lasts through deep sleep but not a reset or a flat battery. `main.cpp`
  keeps it as raw bytes and constructs it only on cold boot, because a C++
  global there would be re-constructed (wiped) on every wake.
- **Flash (NVS)**: settings and the 7-day step history, written only when
  they change (settings when you leave the menus, steps at midnight).
- **The RTC chip**: the time, in UTC.
- **The e-paper**: the image, with no power at all.

### An interactive session

`App::interactive` keeps a stack of `Screen`s. The face is at the bottom;
menus and editors are pushed on top:

```
 loop:
   hand the button event to the top screen (it may push or pop screens)
   hand over every other event already queued    ← catch up before drawing
   redraw the top screen (partial refresh)
   wait for the next event, up to the screen's timeout
     (face: 4 s, menus: 30 s)
   timeout on a menu → back to the face; timeout on the face → done
```

Handling all queued presses before redrawing matters. A refresh takes
about 0.45 s, and someone pressing DOWN three times quickly expects to land
three faces on, not to watch the screen catch up.

### Buttons, end to end

1. **Deep sleep:** a press wakes the chip through `ext1`. `main` reads
   *which* pin woke it and passes that button to `App::onWake`.
2. **Boot:** `ButtonTracker::seedWakeButton` reports that button straight
   away. By the time the chip has booted the button is often already
   released, and it must still count, once.
3. **Awake:** `Esp32Platform::nextButton` samples the four pins. When all
   are up it light-sleeps until one goes high (or the timeout passes).
   While one is down it polls every 5 ms for debouncing (15 ms) and
   auto-repeat (UP/DOWN, after 450 ms, every 110 ms).
4. **During a refresh**, GxEPD2 calls `busyCallback` in a loop. It naps
   5 ms at a time and samples the buttons, so presses are queued rather
   than lost.

The logic (steps 2 and 3) is `src/core/buttons.cpp`, tested in
`test/test_buttons`.

## Power

| State | Typical time per minute | Notes |
|---|---|---|
| Deep sleep | ~59.6 s | RTC and accelerometer keep running |
| Minute tick | ~0.4 s | read sensors, partial refresh (light sleep while the panel works) |
| Full refresh | ~2.6 s, every 31st tick | clears ghosting |
| Wi-Fi sync | ~5 to 10 s, hourly by default | skipped below 3.55 V |

The ADC reads the battery once per wake, before any refresh or radio use,
when the voltage is least disturbed.

## Testing

```sh
pio test -e native
```

| Suite | Checks |
|---|---|
| `test_civil_time` | leap years, every day from 1800 to 2350 round-trips, ISO week 53, pre-1970 |
| `test_timezone` | BST transitions, southern hemisphere, gaps and overlaps, every bundled zone against Python's `zoneinfo` (generated vectors) |
| `test_astro` | sunrise/sunset and moon phase against PyEphem. The tests allow 2 minutes for the sun, 1% for illumination and an hour for new/full moon; the worst errors measured are 12 s, 0.26% and 35 minutes |
| `test_buttons` | debounce, chatter, repeat, wake button held or released, wraparound |
| `test_core` | battery curve, settings repair, weather codes, temperatures |
| `test_app` | the real app on the simulator: UP from the home face, presses during refresh, menus, editors, BST in the time editor, refresh policy, midnight steps, chime, sync schedule |

The reference values in `test_timezone` and `test_astro` are generated by
scripts in `tools/` from independent sources (the system tz database,
PyEphem) rather than typed in, so they are not written by the same person
as the code they test.

### The simulator

`pio run -e sim` builds `.pio/build/sim/program`, the full app on a fake
platform (`src/platform/sim/sim_platform.h`):

- **Gallery mode** draws every face for a few fixed situations (London in
  winter and summer, Sydney, Tromsø in polar night).
- **Script mode** cold-boots the real app and plays a string of key
  presses (`M B U D`, held `u d`, `.` to let it time out, `w` for a minute
  tick), saving every frame with the input that caused it.

Fake time advances only when the app spends it (a refresh costs what the
panel would; an unanswered wait costs its whole timeout), so runs are
instant and repeatable. `tools/screenshots/render.py` turns frames into
PNGs.

## Adding things

- **A face**: add it to `Face` (`src/core/settings.h`), write
  `src/ui/faces/<name>_face.cpp`, dispatch it in `drawFace`, give it a
  menu entry in `kFacesItems`, and add it to the simulator gallery.
- **A setting**: add a field to `Settings`, then a default in
  `setDefaults` and a check in `sanitize`. Bump `Settings::kVersion` if the
  layout changes; old saved settings are then replaced by defaults rather
  than misread.
- **A city**: add it to `CITIES` in `tools/zonegen/gen_zones.py`, run the
  script, and run the tests.
