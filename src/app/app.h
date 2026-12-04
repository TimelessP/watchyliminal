// app.h: the watch's behaviour, independent of any hardware.
//
// Life cycle
// ----------
// The ESP32 boots, calls App::onWake once, then goes back to deep sleep.
// Each wake has one of three reasons:
//
//   cold boot    load settings, maybe sync the time, draw the face
//   minute tick  housekeeping (midnight step roll-over, hourly chime,
//                scheduled Wi-Fi sync), then redraw the face
//   button       an interactive session: handle presses until the wearer
//                stops pressing, then return to the face and sleep
//
// Interactive sessions use a small stack of Screens (src/app/screens.h).
// The bottom of the stack is always the face; menus and editors are pushed
// on top and popped off.

#pragma once

#include <memory>

#include "app/platform.h"
#include "app/state.h"
#include "core/timezone.h"
#include "core/zones.h"
#include "gfx/canvas.h"
#include "ui/faces.h"

namespace liminal {

class Screen;

class App {
 public:
  App(Platform &platform, PersistentState &state);
  ~App();

  void onWake(WakeReason reason, Button wakeButton);

  // ---- used by screens ------------------------------------------------------
  Platform &platform() { return platform_; }
  PersistentState &state() { return state_; }
  Settings &settings() { return state_.settings; }
  Theme theme() const { return Theme::forMode(state_.settings.darkMode); }

  // Call after changing settings; they are saved when the menus close.
  void settingsChanged();

  // Screen stack. `push` takes ownership.
  void push(std::unique_ptr<Screen> screen);
  void pop();
  void popToFace();

  // Draws `canvas` to the panel. Refresh policy lives here: partial
  // refreshes are fast but leave faint ghosts, so every so often (and when
  // leaving the menus) a full refresh wipes the slate clean.
  void present(const Canvas &canvas, bool forceFull = false);

  // A snapshot of the world for drawing faces.
  FaceContext faceContext();

  // Moves between faces (wraps around, skips disabled faces).
  void stepFace(int direction);

  // Runs a Wi-Fi sync now, drawing progress. Returns a one-line summary.
  const char *syncNow(bool interactive);

  // The home city, from settings.
  const ZoneInfo &homeZone() const;
  TimeZoneRule homeRule() const;

  // Sets the clock from a local wall time in the home zone.
  void setLocalTime(const DateTime &wall);

  Canvas &canvas() { return canvas_; }

 private:
  void coldBoot();
  void minuteTick();
  void interactive(Button first);
  void housekeeping(bool isTick);
  void rollStepsIfNewDay();
  bool syncDue();
  void redraw(bool forceFull = false);
  void redrawIfMinuteChanged();

  Platform &platform_;
  PersistentState &state_;
  Canvas canvas_;
  static constexpr int kMaxDepth = 6;
  std::unique_ptr<Screen> stack_[kMaxDepth];
  int depth_ = 0;
  bool settingsDirty_ = false;
  bool leftMenus_ = false;  // a full refresh is due when back on the face
  char syncSummary_[40] = "";
  int64_t shownMinute_ = -1;  // UTC minute number last drawn on the face
  float batteryVolts_ = 0;    // read once per wake, before any refresh
};

}  // namespace liminal
