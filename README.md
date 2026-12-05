# Liminal

**A calm, legible firmware for the [Watchy](https://watchy.sqfmi.com) e-paper watch.**

Big rounded digits you can read at a glance, time zones that look after
summer time for you, sunrise and moon, steps, weather and world clocks:
six faces and a proper settings menu, all drawn in its own pixel typeface.

![Four Liminal faces: time, calendar, sun and moon, world clocks](docs/screenshots/hero.png)

- **Time that just works.** Pick your city once. Summer time (BST, CEST, EDT,
  AEDT...) switches over by itself, for 80 cities worldwide. The clock chip
  keeps UTC, so nothing jumps when the clocks change.
- **Six faces.** Time, Calendar, Sun & Moon, Activity, World and a Picture
  face. UP and DOWN flip between them, and each can be hidden.
- **Wi-Fi optional.** With it, the watch sets itself from internet time and
  shows the weather from [Open-Meteo](https://open-meteo.com) (no account or
  API key). Without it, set the time from the menu.
- **Built for battery life.** It sleeps between minutes, wakes in under half
  a second to redraw, and skips Wi-Fi when the battery is low.
- **Tested.** The time zone, astronomy and app logic run on your computer
  with 59 unit tests, checked against Python's `zoneinfo` and the PyEphem
  astronomy library.

> **Which Watchy?** Liminal supports **Watchy v2.0** (the current one) and
> **v1.5**. Unsure? Flash the v2.0 build: if your board is different, the
> watch says so on screen.

---

## Contents

- [Install](#install)
- [Using the watch](#using-the-watch)
- [The faces](#the-faces)
- [Settings](#settings)
- [Personalising your build](#personalising-your-build)
- [Troubleshooting](#troubleshooting)
- [For developers](#for-developers)
- [Credits and licence](#credits-and-licence)

## Install

You need a USB data cable and [PlatformIO](https://platformio.org), the
build tool used for ESP32 boards. Do **not** use the Arduino IDE's Watchy
board package: it is how many Watchys end up running a build meant for a
different board revision (see [docs/HARDWARE.md](docs/HARDWARE.md)).

1. **Install PlatformIO Core** (or the PlatformIO extension for VS Code):

   ```sh
   pipx install platformio        # or: uv tool install platformio
   ```

2. **Get the code:**

   ```sh
   git clone https://github.com/timelessp/watchyliminal.git
   cd watchyliminal
   ```

3. **Back up your current firmware** (optional, but it lets you go back).
   Plug the watch in, then:

   ```sh
   pio pkg exec -p tool-esptoolpy -- esptool.py read_flash 0 0x400000 my-watchy-backup.bin
   ```

   The backup can contain your Wi-Fi password, so keep it somewhere private.

4. **Build and flash:**

   ```sh
   pio run -e watchy -t upload          # Watchy v2.0
   pio run -e watchy-v15 -t upload      # Watchy v1.5
   ```

   PlatformIO finds the watch's USB port by itself. If it picks the wrong
   one, add `--upload-port /dev/ttyACM0` (Linux), `/dev/cu.usbserial-*`
   (macOS) or `COM3` (Windows).

The watch restarts, shows the time and is ready. If it was set up for
Wi-Fi by its previous firmware, Liminal uses that network straight away.

**To go back** to your backup:

```sh
pio pkg exec -p tool-esptoolpy -- esptool.py write_flash 0 my-watchy-backup.bin
```

## Using the watch

```
       BACK ┌────────────┐ UP
            │            │
            │   22:47    │
            │            │
       MENU └────────────┘ DOWN
```

| | UP | DOWN | MENU | BACK |
|---|---|---|---|---|
| **Face** | previous face | next face | settings | home face; on the home face, dark mode |
| **Menu** | move up | move down | choose | back |
| **Editor** | increase | decrease | next field / save | previous field / cancel |

- **Hold** UP or DOWN to scroll lists and change numbers quickly.
- Presses made while the screen is still redrawing are remembered, so you
  can tap ahead.
- Menus close by themselves after 30 seconds without a press.
- The small pips at the bottom of each face show where you are in the
  rotation.

## The faces

| | |
|---|---|
| ![Time face](docs/screenshots/time-london-winter-evening-light.png) | **Time**: the day and date, battery, and the time in large digits. The bar is today's daylight: the light part runs from sunrise to sunset, and the tick shows now. Below: steps (the underline fills up towards your goal), the weather, and the next sunrise or sunset. |
| ![Calendar face](docs/screenshots/calendar-london-winter-evening-light.png) | **Calendar**: this month with today highlighted, weekends shaded, and the ISO week number. Weeks can start on Monday or Sunday. |
| ![Sun and moon face](docs/screenshots/sky-london-winter-evening-light.png) | **Sun & Moon**: sunrise, sunset and day length, with how much longer or shorter today is than yesterday. Below: the moon as it looks tonight, its phase and the next full or new moon. In the southern hemisphere the moon is drawn the way you see it there. Near the poles it says *midnight sun* or *polar night*. |
| ![Activity face](docs/screenshots/activity-london-winter-evening-light.png) | **Activity**: steps today against your goal, the last eight days as a chart, battery voltage and the day of the year. |
| ![World face](docs/screenshots/world-london-winter-evening-dark.png) | **World**: your home time and three other cities, each with its offset from home and the day there. Shown here in dark mode. |
| ![Picture face](docs/screenshots/logo-london-winter-evening-light.png) | **Picture**: the last page of the cycle, a full-screen 200×200 image. Put your own there (see [Personalising your build](#personalising-your-build)), or hide it under *Display › Faces*. |

## Settings

Press MENU on any face.

| Settings | Time zone | Set time | Display |
|---|---|---|---|
| ![Settings menu](docs/screenshots/menu-settings.png) | ![Time zone list](docs/screenshots/menu-time-zone.png) | ![Set time](docs/screenshots/menu-set-time.png) | ![Display settings](docs/screenshots/menu-display.png) |

- **Time zone**: your home city. Cities are listed by UTC offset, each with
  its offset right now.
- **Set time**: hours, minutes, then the date, in your home city's local
  time. Not needed if you use Wi-Fi.
- **Sync now**: fetch the time (and weather) now. The value shows when the
  last sync happened.
- **Wi-Fi setup**: the watch becomes a Wi-Fi hotspot called
  **Liminal Setup**. Join it on your phone; a page opens where you pick your
  home network and type its password. BACK cancels.
- **World clocks**: the three cities on the World face.
- **Display**: dark mode, 12/24-hour clock, the first day of the week,
  °C/°F, and which faces are in the rotation.
- **Hourly chime**: a short double buzz on the hour, with quiet hours
  (22:00 to 08:00 unless you change them).
- **Step goal**: from 1,000 to 50,000.
- **Weather**: on or off, and how often to fetch it (every 30 minutes to
  4 hours). With weather off, the time is still checked once a day.
- **About**: firmware version, board check, battery, Wi-Fi network and
  when the clock was last synced.

Settings are kept in flash memory, so they survive a flat battery.

### Privacy

The watch only goes online to sync. It contacts public time servers
(`pool.ntp.org`, `time.cloudflare.com`, `time.google.com`) and, if weather
is on, `api.open-meteo.com`, sending the coordinates of your **home city
from the built-in list**, never your actual location. Nothing else leaves
the watch.

## Personalising your build

You can change everything on the watch itself. If you flash several
watches, or want your own defaults after a reset, copy
`include/user_config.example.h` to `include/user_config.h` and uncomment
what you need:

```c
#define LIMINAL_DEFAULT_ZONE "Europe/London"
#define LIMINAL_DEFAULT_WORLD_1 "America/New_York"
#define LIMINAL_DEFAULT_24H true
```

`user_config.h` is ignored by git, so your choices stay yours.

**Your own picture:** replace `assets/images/logo.png` with any 200×200
image (it is turned into black and white), run
`uv run tools/icongen/build_icons.py`, then build and flash.

**More cities:** add them to `CITIES` in `tools/zonegen/gen_zones.py` and
run it; see [For developers](#for-developers).

## Troubleshooting

**The screen says WRONG BUILD.** The build does not match your board, so
flash the other one (`-e watchy` for v2.0, `-e watchy-v15` for v1.5). To
run it anyway, press MENU.

**The time is wrong by exactly an hour.** Check *Settings › Time zone*. The
clock keeps UTC and works out local time from your city, so set the city,
not the hour.

**The time is wrong by a few minutes.** Use *Sync now*, or *Set time*. The
watch's clock chip drifts a few seconds a week; with Wi-Fi it is corrected
every time weather is fetched.

**Steps stay at 0.** Steps are counted by the accelerometer while you walk,
and reset at local midnight. Shaking the watch by hand rarely counts.

**No weather.** It needs Wi-Fi (*Wi-Fi setup*) and *Weather* switched on.
*Sync now* tells you what failed: the Wi-Fi connection, the time server or
the weather.

**Upload fails or the port is not found.** Try another USB cable: many
cables only carry power. On Linux, add yourself to the `dialout` group
(`sudo usermod -aG dialout $USER`, then log in again).

## For developers

Everything except the hardware layer builds and runs on your computer.

```sh
pio test -e native                       # unit tests (time zones, astronomy, buttons, app)
uv run tools/screenshots/render.py       # draw every face into build/screens/
uv run tools/screenshots/render.py --tour "MDM UU M"   # press buttons, see each frame
pio run -e watchy                        # build the firmware without flashing
pio device monitor                       # watch the serial log (one line per wake)
```

The simulator runs the real app with fake hardware, so a script of button
presses produces a storyboard of exactly what the watch would show. That
is how every screenshot in this README was made.

| Read this | to learn about |
|---|---|
| [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) | how the code is organised, the wake cycle, power, testing |
| [docs/DESIGN.md](docs/DESIGN.md) | the typeface, layout grid, icons and the reasoning behind each face |
| [docs/HARDWARE.md](docs/HARDWARE.md) | Watchy pins and chips, verified on a real watch, and common myths |
| [AGENTS.md](AGENTS.md) | ground rules for AI coding assistants working on this repo |

Generated code (`src/generated/`) is never edited by hand. Change the
source in `assets/` or the generator in `tools/`, then rerun it:

| Generator | Makes | From |
|---|---|---|
| `uv run tools/fontgen/build_fonts.py` | `src/generated/fonts.cpp` | `assets/fonts/liminal.glyphs` |
| `uv run tools/icongen/build_icons.py` | `src/generated/icons.cpp` | `assets/icons/*.txt`, `assets/images/` |
| `uv run tools/zonegen/gen_zones.py` | `src/generated/zones.cpp`, test vectors | your system's tz database |
| `uv run tools/testgen/gen_astro_vectors.py` | `test/test_astro/astro_vectors.h` | PyEphem |

[uv](https://docs.astral.sh/uv/) installs each script's Python
dependencies automatically.

## Credits and licence

Liminal was made by **Timeless Prototype**, who dreamed it up, wore it and
tested it on a real wrist, and **Claude Opus 5.5** (Anthropic's AI model),
who designed and wrote it alongside: the code, the typeface, the icons,
the tests and these docs.

Liminal is MIT licensed, © 2026 Timeless Prototype; see [LICENSE](LICENSE).

It stands on the shoulders of:

- The [Watchy library](https://github.com/sqfmi/Watchy) by SQFMI (MIT)
  supplies the e-paper panel driver and the BMA423 accelerometer driver.
- [GxEPD2](https://github.com/ZinggJM/GxEPD2) by Jean-Marc Zingg drives
  the display controller.
- [WiFiManager](https://github.com/tzapu/WiFiManager) provides the Wi-Fi
  setup portal, and [ArduinoJson](https://arduinojson.org) parses the
  weather.
- Weather data by [Open-Meteo](https://open-meteo.com) (CC BY 4.0).
- Time zone rules come from the [IANA tz database](https://www.iana.org/time-zones).
- The *Liminal Rounded* typeface and the icons were drawn for this project
  and are covered by the same MIT licence.
