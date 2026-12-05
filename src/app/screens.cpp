// screens.cpp: every interactive screen, and the menu tree.
//
// Menu tree (MENU from any face):
//
//   SETTINGS
//   |- TIME ZONE ............ city picker (sets DST rules + location)
//   |- SET TIME ............. hour, minute, day, month, year
//   |- SYNC NOW ............. Wi-Fi: time from NTP + weather
//   |- WI-FI SETUP .......... phone-friendly setup portal
//   |- WORLD CLOCKS > CITY 1..3
//   |- DISPLAY > DARK MODE, 24-HOUR CLOCK, WEEK STARTS, TEMPERATURE, FACES >
//   |- HOURLY CHIME > CHIME, QUIET FROM, QUIET UNTIL
//   |- STEP GOAL
//   |- WEATHER > WEATHER, UPDATE EVERY
//   `- ABOUT ................ versions, battery, board check, sync status

#include "app/screens.h"

#include <stdio.h>
#include <string.h>

#include "core/battery.h"
#include "core/zones.h"
#include "ui/menu_ui.h"

namespace liminal {
namespace {

// ===========================================================================
// Face
// ===========================================================================

class FaceScreen : public Screen {
 public:
  void draw(Canvas &c, App &app) override {
    drawFace(static_cast<Face>(app.state().face), c, app.faceContext());
  }

  void onButton(const ButtonEvent &e, App &app) override {
    switch (e.button) {
      case Button::kUp: app.stepFace(-1); break;
      case Button::kDown: app.stepFace(+1); break;
      case Button::kMenu:
        if (!e.repeat) app.push(makeMainMenu());
        break;
      case Button::kBack:
        if (e.repeat) break;
        if (app.state().face != static_cast<uint8_t>(Face::kTime)) {
          app.state().face = static_cast<uint8_t>(Face::kTime);  // BACK = home
        } else {
          app.settings().darkMode = !app.settings().darkMode;    // on home: invert
          app.settingsChanged();
        }
        break;
      case Button::kNone: break;
    }
  }

  // Stay awake briefly so a quick run of presses needs no re-boot each time.
  uint32_t idleTimeoutMs() const override { return 4000; }
  bool isFace() const override { return true; }
};

// ===========================================================================
// Message
// ===========================================================================

class MessageScreen : public Screen {
 public:
  MessageScreen(const char *title, const char *a, const char *b, const char *c) {
    snprintf(title_, sizeof title_, "%s", title);
    const char *src[3] = {a, b, c};
    for (const char *s : src) {
      if (s) snprintf(lines_[count_++], sizeof lines_[0], "%s", s);
    }
  }
  void draw(Canvas &c, App &app) override {
    const char *ptrs[3] = {lines_[0], lines_[1], lines_[2]};
    drawMessage(c, title_, ptrs, count_, "ANY BUTTON TO CLOSE", app.theme());
  }
  void onButton(const ButtonEvent &e, App &app) override {
    if (!e.repeat) app.pop();
  }
  uint32_t idleTimeoutMs() const override { return 15000; }

 private:
  char title_[24];
  char lines_[3][32] = {};
  int count_ = 0;
};

// ===========================================================================
// Generic menu: a title and a table of items
// ===========================================================================

struct MenuItem {
  const char *label;
  void (*value)(App &, char *buf, int n);  // right-hand text; may be null
  void (*activate)(App &);                 // what MENU does
};

class MenuScreen : public Screen {
 public:
  MenuScreen(const char *title, const MenuItem *items, int count) : title_(title), items_(items), count_(count) {}

  void draw(Canvas &c, App &app) override {
    app_ = &app;
    drawTitle(c, title_, app.theme());
    drawList(c, count_, selected_, &MenuScreen::row, this, app.theme());
  }

  void onButton(const ButtonEvent &e, App &app) override {
    switch (e.button) {
      case Button::kUp: selected_ = selected_ > 0 ? selected_ - 1 : (e.repeat ? 0 : count_ - 1); break;
      case Button::kDown: selected_ = selected_ < count_ - 1 ? selected_ + 1 : (e.repeat ? count_ - 1 : 0); break;
      case Button::kMenu:
        if (!e.repeat) items_[selected_].activate(app);
        break;
      case Button::kBack:
        if (!e.repeat) app.pop();
        break;
      case Button::kNone: break;
    }
  }

 private:
  static ListRow row(int i, void *user, char *buf, int n) {
    auto *self = static_cast<MenuScreen *>(user);
    const MenuItem &item = self->items_[i];
    if (item.value) item.value(*self->app_, buf, n);
    return {item.label, buf};
  }

  const char *title_;
  const MenuItem *items_;
  int count_;
  int selected_ = 0;
  App *app_ = nullptr;
};

template <int N>
std::unique_ptr<Screen> menu(const char *title, const MenuItem (&items)[N]) {
  return std::unique_ptr<Screen>(new MenuScreen(title, items, N));
}

// Value helpers.
void onOff(char *buf, int n, bool v) { snprintf(buf, n, "%s", v ? "ON" : "OFF"); }
void more(App &, char *buf, int n) { snprintf(buf, n, ">"); }
void hourValue(char *buf, int n, int h) { snprintf(buf, n, "%02d:00", h); }

// "JUST NOW", "12M AGO", "3H AGO", "2D AGO", or "NEVER".
void ago(char *buf, int n, EpochSeconds then, EpochSeconds now) {
  if (then == 0) { snprintf(buf, n, "NEVER"); return; }
  const int64_t s = now - then;
  if (s < 90) snprintf(buf, n, "JUST NOW");
  else if (s < 3600) snprintf(buf, n, "%dM AGO", static_cast<int>(s / 60));
  else if (s < 2 * 86400) snprintf(buf, n, "%dH AGO", static_cast<int>(s / 3600));
  else snprintf(buf, n, "%dD AGO", static_cast<int>(s / 86400));
}

// ===========================================================================
// City picker
// ===========================================================================

class ZonePicker : public Screen {
 public:
  ZonePicker(const char *title, char *target, bool isHome) : title_(title), target_(target), isHome_(isHome) {
    selected_ = findZoneIndex(target, 0);
  }

  void draw(Canvas &c, App &app) override {
    now_ = app.platform().utcNow();
    drawTitle(c, title_, app.theme());
    drawList(c, kZoneCount, selected_, &ZonePicker::row, this, app.theme());
  }

  void onButton(const ButtonEvent &e, App &app) override {
    const int n = kZoneCount;
    switch (e.button) {
      case Button::kUp: selected_ = (selected_ + n - 1) % n; break;
      case Button::kDown: selected_ = (selected_ + 1) % n; break;
      case Button::kMenu:
        if (e.repeat) break;
        snprintf(target_, Settings::kZoneIdLen, "%s", kZones[selected_].ianaId);
        if (isHome_) {
          // New place: old weather is for somewhere else; fetch soon.
          app.state().weather.valid = false;
          app.state().lastSyncAttempt = 0;
        }
        app.settingsChanged();
        app.pop();
        break;
      case Button::kBack:
        if (!e.repeat) app.pop();
        break;
      case Button::kNone: break;
    }
  }

 private:
  static ListRow row(int i, void *user, char *buf, int n) {
    auto *self = static_cast<ZonePicker *>(user);
    TimeZoneRule rule;
    parsePosixTimeZone(kZones[i].posixRule, rule);
    char off[8];
    formatUtcOffset(toLocalTime(rule, self->now_).utcOffset, off);
    snprintf(buf, n, "%s", off);
    return {kZones[i].city, buf};
  }

  const char *title_;
  char *target_;
  bool isHome_;
  int selected_ = 0;
  EpochSeconds now_ = 0;
};

// ===========================================================================
// Number editor
// ===========================================================================

struct NumberSpec {
  const char *title;
  int min, max, step;
  int (*get)(App &);
  void (*set)(App &, int);
  void (*format)(int, char *, int);
  const char *caption;  // small text under the number
};

class NumberEditor : public Screen {
 public:
  NumberEditor(const NumberSpec &spec, App &app) : spec_(spec), value_(spec.get(app)) {}

  void draw(Canvas &c, App &app) override {
    const Theme t = app.theme();
    drawTitle(c, spec_.title, t);
    char buf[24];
    spec_.format(value_, buf, sizeof buf);
    drawText(c, kFontLarge, kScreen / 2, 112, buf, t.fg, Align::kCenter);
    // Arrows hint that UP/DOWN change the value.
    drawText(c, kFontMedium, kScreen / 2, 66, "+", t.fg, Align::kCenter);
    drawText(c, kFontMedium, kScreen / 2, 146, "-", t.fg, Align::kCenter);
    if (spec_.caption) drawText(c, kFontSmall, kScreen / 2, 170, spec_.caption, t.fg, Align::kCenter);
    drawKeyHints(c, "MENU", "SAVE", "BACK", "CANCEL", t);
  }

  void onButton(const ButtonEvent &e, App &app) override {
    // Holding a button speeds up after a dozen repeats.
    repeats_ = e.repeat ? repeats_ + 1 : 0;
    const int step = spec_.step * (repeats_ > 12 ? 5 : 1);
    switch (e.button) {
      case Button::kUp: value_ = value_ + step > spec_.max ? (e.repeat ? spec_.max : spec_.min) : value_ + step; break;
      case Button::kDown: value_ = value_ - step < spec_.min ? (e.repeat ? spec_.min : spec_.max) : value_ - step; break;
      case Button::kMenu:
        if (e.repeat) break;
        spec_.set(app, value_);
        app.settingsChanged();
        app.pop();
        break;
      case Button::kBack:
        if (!e.repeat) app.pop();
        break;
      case Button::kNone: break;
    }
  }

 private:
  const NumberSpec &spec_;
  int value_;
  int repeats_ = 0;
};

// ===========================================================================
// Time editor
// ===========================================================================

class TimeEditor : public Screen {
 public:
  explicit TimeEditor(App &app) {
    if (app.state().timeValid) {
      wall_ = toLocalTime(app.homeRule(), app.platform().utcNow()).wall;
    } else {
      wall_.year = 2027; wall_.month = 1; wall_.day = 1; wall_.hour = 12; wall_.minute = 0;
    }
    wall_.second = 0;
  }

  void draw(Canvas &c, App &app) override {
    const Theme t = app.theme();
    drawTitle(c, "SET TIME", t);
    char buf[8];
    // Time row: [HH]:[MM] in Large, the active field on a solid tile.
    const int timeY = 84;
    snprintf(buf, sizeof buf, "%02d", wall_.hour);
    const int fieldW = textWidth(kFontLarge, "00");
    const int colonW = textWidth(kFontLarge, ":");
    const int total = fieldW * 2 + colonW + 12;
    int x = (kScreen - total) / 2;
    field(c, t, kFontLarge, x, timeY, buf, field_ == 0, fieldW);
    drawText(c, kFontLarge, x + fieldW + 6, timeY, ":", t.fg);
    snprintf(buf, sizeof buf, "%02d", wall_.minute);
    field(c, t, kFontLarge, x + fieldW + colonW + 12, timeY, buf, field_ == 1, fieldW);

    // Date row: [DD] [MON] [YYYY] in Medium.
    const int dateY = 132;
    const int dW = textWidth(kFontMedium, "00"), mW = textWidth(kFontMedium, "MMM"),
              yW = textWidth(kFontMedium, "0000");
    x = (kScreen - (dW + mW + yW + 28)) / 2;
    snprintf(buf, sizeof buf, "%02d", wall_.day);
    field(c, t, kFontMedium, x, dateY, buf, field_ == 2, dW);
    field(c, t, kFontMedium, x + dW + 14, dateY, monthShort(wall_.month), field_ == 3, mW);
    snprintf(buf, sizeof buf, "%d", wall_.year);
    field(c, t, kFontMedium, x + dW + mW + 28, dateY, buf, field_ == 4, yW);

    char line[40];
    snprintf(line, sizeof line, "%s TIME", app.homeZone().city);
    drawText(c, kFontSmall, kScreen / 2, 162, line, t.fg, Align::kCenter);
    drawKeyHints(c, "MENU", field_ == 4 ? "SAVE" : "NEXT", "BACK", field_ == 0 ? "CANCEL" : "PREV", t);
  }

  void onButton(const ButtonEvent &e, App &app) override {
    const int dir = e.button == Button::kUp ? 1 : e.button == Button::kDown ? -1 : 0;
    if (dir) {
      adjust(dir);
      return;
    }
    if (e.repeat) return;
    if (e.button == Button::kMenu) {
      if (field_ < 4) { ++field_; return; }
      app.setLocalTime(wall_);
      app.pop();
      app.push(makeMessage("SET TIME", "THE CLOCK IS SET"));
    } else if (e.button == Button::kBack) {
      if (field_ > 0) --field_;
      else app.pop();
    }
  }

 private:
  // One editable field; the active one sits on a solid rounded tile.
  static void field(Canvas &c, const Theme &t, const Font &f, int x, int baseline, const char *text, bool active,
                    int width) {
    if (active) c.fillRoundRect(x - 4, baseline - f.capHeight - 4, width + 8, f.capHeight + 8, 4, t.fg);
    drawText(c, f, x + width / 2, baseline, text, active ? t.bg : t.fg, Align::kCenter);
  }

  static int wrap(int v, int lo, int hi) { return v < lo ? hi : (v > hi ? lo : v); }

  void adjust(int dir) {
    switch (field_) {
      case 0: wall_.hour = static_cast<uint8_t>(wrap(wall_.hour + dir, 0, 23)); break;
      case 1: wall_.minute = static_cast<uint8_t>(wrap(wall_.minute + dir, 0, 59)); break;
      case 2: wall_.day = static_cast<uint8_t>(wrap(wall_.day + dir, 1, daysInMonth(wall_.year, wall_.month))); break;
      case 3: wall_.month = static_cast<uint8_t>(wrap(wall_.month + dir, 1, 12)); break;
      case 4: wall_.year = static_cast<int16_t>(wrap(wall_.year + dir, 2024, 2099)); break;
    }
    // Keep the day valid when the month or year changes (31 Jan -> Feb).
    const int dim = daysInMonth(wall_.year, wall_.month);
    if (wall_.day > dim) wall_.day = static_cast<uint8_t>(dim);
  }

  DateTime wall_;
  int field_ = 0;  // 0 hour, 1 minute, 2 day, 3 month, 4 year
};

// ===========================================================================
// About
// ===========================================================================

class AboutScreen : public Screen {
 public:
  void draw(Canvas &c, App &app) override {
    const Theme t = app.theme();
    const Diagnostics d = app.platform().diagnostics();
    const PersistentState &s = app.state();
    drawTitle(c, "ABOUT", t);
    char lines[9][40];
    int n = 0;
    snprintf(lines[n++], 40, "LIMINAL %s", d.firmwareVersion);
    if (d.detectedRevision && d.detectedRevision != d.builtForRevision) {
      snprintf(lines[n++], 40, "BOARD V%d.%d BUILD V%d.%d !", d.detectedRevision / 10, d.detectedRevision % 10,
               d.builtForRevision / 10, d.builtForRevision % 10);
    } else {
      snprintf(lines[n++], 40, "WATCHY V%d.%d", d.builtForRevision / 10, d.builtForRevision % 10);
    }
    snprintf(lines[n++], 40, "BATTERY %.2fV %d%%", static_cast<double>(d.batteryVolts), batteryPercent(d.batteryVolts));
    snprintf(lines[n++], 40, "RTC %s  ACCEL %s", d.rtcOk ? "OK" : "FAIL", d.accelerometerOk ? "OK" : "FAIL");
    char a[16];
    ago(a, sizeof a, s.lastTimeSync, app.platform().utcNow());
    snprintf(lines[n++], 40, "TIME SYNC %s", a);
    if (s.lastTimeSync) snprintf(lines[n++], 40, "CLOCK WAS %+lds OFF", static_cast<long>(s.lastClockError));
    snprintf(lines[n++], 40, "WI-FI %s", d.wifiSsid[0] ? d.wifiSsid : "NOT SET");
    snprintf(lines[n++], 40, "TZDATA %s  ZONES %d", kTzdataVersion, kZoneCount);
    snprintf(lines[n++], 40, "WAKES %lu  RAM %luK", static_cast<unsigned long>(app.state().wakeCount),
             static_cast<unsigned long>(d.freeHeapBytes / 1024));
    for (int i = 0; i < n; ++i) drawTextFit(c, kFontSmall, kMargin, 46 + i * 17, lines[i], t.fg, kContentWidth);
  }
  void onButton(const ButtonEvent &e, App &app) override {
    if (!e.repeat) app.pop();
  }
};

// ===========================================================================
// Menu tables
// ===========================================================================

// ---- number editor specs ---------------------------------------------------

void formatSteps(int v, char *buf, int n) {
  char t[16];
  formatThousands(t, static_cast<uint32_t>(v));
  snprintf(buf, n, "%s", t);
}
void formatHour(int v, char *buf, int n) { hourValue(buf, n, v); }

const NumberSpec kStepGoalSpec = {
    "STEP GOAL", 1000, 50000, 500,
    [](App &a) { return static_cast<int>(a.settings().stepGoal); },
    [](App &a, int v) { a.settings().stepGoal = static_cast<uint16_t>(v); },
    formatSteps, "STEPS A DAY"};
const NumberSpec kQuietFromSpec = {
    "QUIET FROM", 0, 23, 1,
    [](App &a) { return static_cast<int>(a.settings().quietFrom); },
    [](App &a, int v) { a.settings().quietFrom = static_cast<uint8_t>(v); },
    formatHour, "NO CHIME FROM THIS HOUR"};
const NumberSpec kQuietToSpec = {
    "QUIET UNTIL", 0, 23, 1,
    [](App &a) { return static_cast<int>(a.settings().quietTo); },
    [](App &a, int v) { a.settings().quietTo = static_cast<uint8_t>(v); },
    formatHour, "CHIMES RESUME AT THIS HOUR"};

std::unique_ptr<Screen> numberEditor(const NumberSpec &spec, App &app) {
  return std::unique_ptr<Screen>(new NumberEditor(spec, app));
}

// ---- submenus ----------------------------------------------------------------

const MenuItem kFacesItems[] = {
    {"CALENDAR", [](App &a, char *b, int n) { onOff(b, n, faceEnabled(a.settings(), Face::kCalendar)); },
     [](App &a) { a.settings().enabledFaces ^= 1u << static_cast<int>(Face::kCalendar); a.settingsChanged(); }},
    {"SUN & MOON", [](App &a, char *b, int n) { onOff(b, n, faceEnabled(a.settings(), Face::kSky)); },
     [](App &a) { a.settings().enabledFaces ^= 1u << static_cast<int>(Face::kSky); a.settingsChanged(); }},
    {"ACTIVITY", [](App &a, char *b, int n) { onOff(b, n, faceEnabled(a.settings(), Face::kActivity)); },
     [](App &a) { a.settings().enabledFaces ^= 1u << static_cast<int>(Face::kActivity); a.settingsChanged(); }},
    {"WORLD", [](App &a, char *b, int n) { onOff(b, n, faceEnabled(a.settings(), Face::kWorld)); },
     [](App &a) { a.settings().enabledFaces ^= 1u << static_cast<int>(Face::kWorld); a.settingsChanged(); }},
    {"PICTURE", [](App &a, char *b, int n) { onOff(b, n, faceEnabled(a.settings(), Face::kLogo)); },
     [](App &a) { a.settings().enabledFaces ^= 1u << static_cast<int>(Face::kLogo); a.settingsChanged(); }},
};

const MenuItem kDisplayItems[] = {
    {"DARK MODE", [](App &a, char *b, int n) { onOff(b, n, a.settings().darkMode); },
     [](App &a) { a.settings().darkMode = !a.settings().darkMode; a.settingsChanged(); }},
    {"24-HOUR CLOCK", [](App &a, char *b, int n) { onOff(b, n, a.settings().clock24h); },
     [](App &a) { a.settings().clock24h = !a.settings().clock24h; a.settingsChanged(); }},
    {"WEEK STARTS", [](App &a, char *b, int n) { snprintf(b, n, "%s", a.settings().weekStartsSunday ? "SUN" : "MON"); },
     [](App &a) { a.settings().weekStartsSunday = !a.settings().weekStartsSunday; a.settingsChanged(); }},
    {"TEMPERATURE", [](App &a, char *b, int n) { snprintf(b, n, "%s", a.settings().fahrenheit ? "°F" : "°C"); },
     [](App &a) { a.settings().fahrenheit = !a.settings().fahrenheit; a.settingsChanged(); }},
    {"FACES", more, [](App &a) { a.push(menu("FACES", kFacesItems)); }},
};

const MenuItem kChimeItems[] = {
    {"HOURLY CHIME", [](App &a, char *b, int n) { onOff(b, n, a.settings().hourlyChime); },
     [](App &a) {
       a.settings().hourlyChime = !a.settings().hourlyChime;
       a.settingsChanged();
       if (a.settings().hourlyChime) a.platform().vibrate(80, 120, 2);  // a taste of it
     }},
    {"QUIET FROM", [](App &a, char *b, int n) { hourValue(b, n, a.settings().quietFrom); },
     [](App &a) { a.push(numberEditor(kQuietFromSpec, a)); }},
    {"QUIET UNTIL", [](App &a, char *b, int n) { hourValue(b, n, a.settings().quietTo); },
     [](App &a) { a.push(numberEditor(kQuietToSpec, a)); }},
};

const MenuItem kWeatherItems[] = {
    {"WEATHER", [](App &a, char *b, int n) { onOff(b, n, a.settings().weatherEnabled); },
     [](App &a) { a.settings().weatherEnabled = !a.settings().weatherEnabled; a.settingsChanged(); }},
    {"UPDATE EVERY", [](App &a, char *b, int n) {
       const int m = a.settings().syncMinutes;
       if (m < 60) snprintf(b, n, "%d MIN", m); else snprintf(b, n, "%d H", m / 60);
     },
     [](App &a) {
       // Cycle 30 min -> 1 h -> 2 h -> 4 h. Longer saves battery.
       uint8_t &m = a.settings().syncMinutes;
       m = m == 30 ? 60 : m == 60 ? 120 : m == 120 ? 240 : 30;
       a.settingsChanged();
     }},
};

const MenuItem kWorldItems[] = {
    {"CITY 1", [](App &a, char *b, int n) { snprintf(b, n, "%s", kZones[findZoneIndex(a.settings().worldZones[0], 0)].city); },
     [](App &a) { a.push(std::unique_ptr<Screen>(new ZonePicker("CITY 1", a.settings().worldZones[0], false))); }},
    {"CITY 2", [](App &a, char *b, int n) { snprintf(b, n, "%s", kZones[findZoneIndex(a.settings().worldZones[1], 0)].city); },
     [](App &a) { a.push(std::unique_ptr<Screen>(new ZonePicker("CITY 2", a.settings().worldZones[1], false))); }},
    {"CITY 3", [](App &a, char *b, int n) { snprintf(b, n, "%s", kZones[findZoneIndex(a.settings().worldZones[2], 0)].city); },
     [](App &a) { a.push(std::unique_ptr<Screen>(new ZonePicker("CITY 3", a.settings().worldZones[2], false))); }},
};

// ---- actions that block (Wi-Fi) ---------------------------------------------

void runSync(App &a) {
  const char *summary = a.syncNow(true);
  a.push(makeMessage("SYNC NOW", summary));
}

void runWifiSetup(App &a) {
  Canvas &c = a.canvas();
  const Theme t = a.theme();
  c.clear(t.bg);
  char name[40];
  snprintf(name, sizeof name, "%s", a.platform().wifiPortalName());
  const char *lines[] = {"ON YOUR PHONE, JOIN", name, "THEN PICK YOUR", "HOME NETWORK"};
  drawMessage(c, "WI-FI SETUP", lines, 4, "WAITING UP TO 3 MINUTES", t);
  a.present(c);
  const bool ok = a.platform().runWifiPortal(180);
  if (ok) {
    const char *summary = a.syncNow(true);
    a.push(makeMessage("WI-FI SETUP", "CONNECTED", summary));
  } else {
    a.push(makeMessage("WI-FI SETUP", "NOTHING SAVED", "TRY AGAIN ANY TIME"));
  }
}

// ---- the main menu -----------------------------------------------------------

const MenuItem kMainItems[] = {
    {"TIME ZONE", [](App &a, char *b, int n) { snprintf(b, n, "%s", a.homeZone().city); },
     [](App &a) { a.push(std::unique_ptr<Screen>(new ZonePicker("TIME ZONE", a.settings().homeZone, true))); }},
    {"SET TIME", nullptr, [](App &a) { a.push(std::unique_ptr<Screen>(new TimeEditor(a))); }},
    {"SYNC NOW", [](App &a, char *b, int n) {
       if (!a.platform().wifiConfigured()) snprintf(b, n, "NO WI-FI");
       else ago(b, n, a.state().lastTimeSync, a.platform().utcNow());
     },
     runSync},
    {"WI-FI SETUP", [](App &a, char *b, int n) { snprintf(b, n, "%s", a.platform().wifiConfigured() ? "READY" : "NOT SET"); },
     runWifiSetup},
    {"WORLD CLOCKS", more, [](App &a) { a.push(menu("WORLD CLOCKS", kWorldItems)); }},
    {"DISPLAY", more, [](App &a) { a.push(menu("DISPLAY", kDisplayItems)); }},
    {"HOURLY CHIME", [](App &a, char *b, int n) { onOff(b, n, a.settings().hourlyChime); },
     [](App &a) { a.push(menu("HOURLY CHIME", kChimeItems)); }},
    {"STEP GOAL", [](App &a, char *b, int n) { formatSteps(a.settings().stepGoal, b, n); },
     [](App &a) { a.push(numberEditor(kStepGoalSpec, a)); }},
    {"WEATHER", [](App &a, char *b, int n) { onOff(b, n, a.settings().weatherEnabled); },
     [](App &a) { a.push(menu("WEATHER", kWeatherItems)); }},
    {"ABOUT", nullptr, [](App &a) { a.push(std::unique_ptr<Screen>(new AboutScreen())); }},
};

}  // namespace

std::unique_ptr<Screen> makeFaceScreen() { return std::unique_ptr<Screen>(new FaceScreen()); }
std::unique_ptr<Screen> makeMainMenu() { return menu("SETTINGS", kMainItems); }
std::unique_ptr<Screen> makeMessage(const char *title, const char *line1, const char *line2, const char *line3) {
  return std::unique_ptr<Screen>(new MessageScreen(title, line1, line2, line3));
}

}  // namespace liminal
