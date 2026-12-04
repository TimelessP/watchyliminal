// script.cpp: run the real app on the simulator, pressing buttons as told.
//
//   .pio/build/sim/program script OUT_DIR "KEYS"
//
// KEYS is a string of single-letter commands (spaces are ignored):
//
//   M B U D   press MENU, BACK, UP or DOWN
//   u d       a held UP or DOWN (one auto-repeat event)
//   .         stop pressing: the current screen times out
//   w         go to sleep and wake on the next minute tick
//
// The watch cold-boots first. A press while "asleep" wakes it, exactly as on
// the real watch. Every frame the app presents is written to
// OUT_DIR/NNN-<what caused it>.pbm and listed on stdout, so a script doubles
// as a storyboard of how the interface behaves.

#include <stdio.h>

#include "app/app.h"
#include "pbm.h"
#include "sim.h"
#include "sim_platform.h"

namespace liminal {

namespace {

Button buttonFor(char k) {
  switch (k) {
    case 'M': return Button::kMenu;
    case 'B': return Button::kBack;
    case 'U': case 'u': return Button::kUp;
    case 'D': case 'd': return Button::kDown;
    default: return Button::kNone;
  }
}

}  // namespace

int runScript(const char *outDir, const char *keys) {
  SimPlatform sim;
  static PersistentState state;  // "RTC memory": survives sleep, like the real thing
  sim.onFrame = [&](const Canvas &c, Refresh r) {
    char path[512];
    snprintf(path, sizeof path, "%s/%03d-%s.pbm", outDir, sim.frames - 1, sim.lastInput);
    writePbm(c, path);
    printf("%03d  %-7s after %s\n", sim.frames - 1, r == Refresh::kFull ? "full" : "partial", sim.lastInput);
  };

  // Every wake builds a fresh App, as a real wake does.
  { App app(sim, state); app.onWake(WakeReason::kColdBoot, Button::kNone); }

  for (const char *k = keys; *k;) {
    if (*k == ' ' || *k == '.') { ++k; continue; }  // asleep already: nothing to time out
    if (*k == 'w') {
      sim.sleepUntilNextMinute();
      sim.lastInput = "tick";
      App app(sim, state);
      app.onWake(WakeReason::kMinuteTick, Button::kNone);
      ++k;
      continue;
    }
    // A press wakes the watch. Queue it and everything up to the next sleep;
    // the app drains the queue in one interactive session.
    for (; *k && *k != 'w'; ++k) {
      if (*k == ' ') continue;
      if (*k == '.') { sim.pause(); continue; }
      const Button b = buttonFor(*k);
      if (b == Button::kNone) {
        fprintf(stderr, "script: unknown key '%c'\n", *k);
        return 2;
      }
      sim.press(b, *k == 'u' || *k == 'd');
    }
    // Run sessions until the queue is used up: a pause lets the watch time
    // out and sleep, and the next press after it wakes it again.
    while (!sim.queueEmpty()) {
      const Button wake = sim.takeWakeButton();
      if (wake == Button::kNone) {  // a pause while asleep: nothing happens
        sim.takePause();
        continue;
      }
      App app(sim, state);
      app.onWake(WakeReason::kButton, wake);
    }
  }
  printf("script: %d frames, %d full refreshes, %d syncs\n", sim.frames, sim.fullRefreshes, sim.syncs);
  return 0;
}

}  // namespace liminal
