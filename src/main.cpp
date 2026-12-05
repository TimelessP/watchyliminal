// main.cpp: what happens each time the watch wakes up.
//
//   power on / reset ──► cold boot ──┐
//   RTC alarm (GPIO27) ─► minute tick ┼─► App::onWake ─► arm next minute ─► deep sleep
//   button (ext1) ─────► button ─────┘
//
// Arduino's setup() runs once per wake and never returns: the watch goes
// back into deep sleep, and the next wake starts again from the top.
// Everything the app needs to remember lives in RTC memory (gState) or in
// flash (settings, step history).

#include <Arduino.h>
#include <esp_sleep.h>

#include <memory>
#include <new>

#include "app/app.h"
#include "platform/esp32/esp32_platform.h"
#include "platform/esp32/pins.h"
#include "ui/menu_ui.h"
#include "version.h"

using namespace liminal;

// The default 8 KB loop stack is tight for HTTP + JSON; the App itself is
// on the heap.
SET_LOOP_TASK_STACK_SIZE(16 * 1024);

namespace {

// PersistentState in RTC memory. It is stored as raw bytes on purpose: a C++
// object here would have its constructor run on *every* wake, wiping it.
// We construct it ourselves, on cold boot only.
RTC_DATA_ATTR alignas(PersistentState) uint8_t gStateStorage[sizeof(PersistentState)];
PersistentState &state() { return *reinterpret_cast<PersistentState *>(gStateStorage); }

const char *buttonName(Button b) {
  switch (b) {
    case Button::kMenu: return "MENU";
    case Button::kBack: return "BACK";
    case Button::kUp: return "UP";
    case Button::kDown: return "DOWN";
    default: return "-";
  }
}

// If this build does not match the board, say so plainly instead of
// half-working (on the wrong revision UP is dead and the battery reads
// nonsense: exactly the old firmware's symptoms).
void checkBoard(Esp32Platform &platform) {
  const uint8_t detected = platform.detectRevision();
  Serial.printf("board: built for v%d.%d, detected %d\n", LIMINAL_BOARD_REVISION / 10, LIMINAL_BOARD_REVISION % 10,
                detected);
  if (detected == LIMINAL_BOARD_REVISION) return;

  static Canvas canvas;
  const Theme t = Theme::forMode(false);
  canvas.clear(t.bg);
  char built[24], found[24];
  snprintf(built, sizeof built, "BUILT FOR V%d.%d", LIMINAL_BOARD_REVISION / 10, LIMINAL_BOARD_REVISION % 10);
  if (detected == 0) {
    snprintf(found, sizeof found, "NO CLOCK CHIP FOUND");
  } else {
    snprintf(found, sizeof found, "THIS WATCHY IS V%d.%d", detected / 10, detected % 10);
  }
  const char *lines[] = {built, found, "SEE README:", "BOARD REVISIONS"};
  drawMessage(canvas, "WRONG BUILD", lines, 4, nullptr, t);
  drawKeyHints(canvas, "MENU", "CONTINUE", nullptr, nullptr, t);
  platform.present(canvas, Refresh::kFull, false);

  // MENU is on the same pin on every revision.
  const ButtonEvent e = platform.nextButton(60000);
  if (e.button == Button::kMenu) return;
  // Otherwise sleep until MENU is pressed; that wake starts afresh.
  esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
  esp_sleep_enable_ext1_wakeup(pins::maskOf(pins::kMenu), ESP_EXT1_WAKEUP_ANY_HIGH);
  esp_deep_sleep_start();
}

}  // namespace

void setup() {
  Serial.begin(115200);
  const uint32_t startMs = millis();

  // Why are we awake?
  WakeReason reason = WakeReason::kColdBoot;
  Button wakeButton = Button::kNone;
  switch (esp_sleep_get_wakeup_cause()) {
    case ESP_SLEEP_WAKEUP_EXT0:
      reason = WakeReason::kMinuteTick;
      break;
    case ESP_SLEEP_WAKEUP_EXT1: {
      reason = WakeReason::kButton;
      const uint64_t bits = esp_sleep_get_ext1_wakeup_status();
      if (bits & pins::maskOf(pins::kUp)) wakeButton = Button::kUp;
      else if (bits & pins::maskOf(pins::kDown)) wakeButton = Button::kDown;
      else if (bits & pins::maskOf(pins::kMenu)) wakeButton = Button::kMenu;
      else if (bits & pins::maskOf(pins::kBack)) wakeButton = Button::kBack;
      break;
    }
    default:  // power on, reset button, new firmware
      new (gStateStorage) PersistentState();
      Serial.printf("\nLiminal %s for Watchy v%d.%d\n", LIMINAL_VERSION, LIMINAL_BOARD_REVISION / 10,
                    LIMINAL_BOARD_REVISION % 10);
      break;
  }

  static Esp32Platform platform;
  platform.begin(reason, wakeButton);
  if (reason == WakeReason::kColdBoot) checkBoard(platform);

  // Run the app. If the minute turns while it is busy, draw that minute too
  // before sleeping (a bounded loop: it can only happen once or twice).
  for (int pass = 0; pass < 3; ++pass) {
    {
      std::unique_ptr<App> app(new App(platform, state()));
      app->onWake(reason, wakeButton);
    }
    if (platform.armMinuteAlarm()) break;
    reason = WakeReason::kMinuteTick;
    wakeButton = Button::kNone;
  }

  Serial.printf("wake #%lu %s %s, awake %lu ms\n", static_cast<unsigned long>(state().wakeCount),
                reason == WakeReason::kColdBoot ? "boot" : reason == WakeReason::kMinuteTick ? "tick" : "button",
                buttonName(wakeButton), static_cast<unsigned long>(millis() - startMs));
  platform.deepSleep();
}

void loop() {}  // never reached: setup() ends in deep sleep
