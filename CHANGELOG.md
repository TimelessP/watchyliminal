# Changelog

## 1.1.0 (2026-12-05)

- The Picture face is now part of the cycle by default, as its last page.
  Watches upgrading from 1.0.0 get it switched on once, keeping all other
  settings; it can be hidden under *Display › Faces*.
- Weather fetches retry once after a failed request, and the serial log
  says why a request failed.

## 1.0.0 (2026-12-05)

First release.

- Six faces: Time, Calendar, Sun & Moon, Activity, World and Picture,
  drawn in the new Liminal Rounded pixel typeface.
- Home time zone from 80 cities, with automatic summer time (tz database
  2026f). The RTC keeps UTC.
- Settings menu: time zone, set time, Wi-Fi sync and setup portal, world
  clocks, dark mode, 12/24-hour clock, week start, °C/°F, face rotation,
  hourly chime with quiet hours, step goal, weather interval, About.
- Time from NTP, aligned to the millisecond; weather from Open-Meteo.
- Reliable buttons on Watchy v2.0: UP on the correct pin, presses during
  display refreshes are queued, held UP/DOWN repeat.
- Board revision check at boot (v1.5 and v2.0 builds).
- Host unit tests and a simulator that renders every screen.
