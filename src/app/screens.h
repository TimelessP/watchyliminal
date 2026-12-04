// screens.h: the interactive screens and what each button does on them.
//
//              UP            DOWN          MENU            BACK
//  Face        previous face next face     open menu       home face; on the
//                                                          home face: dark mode
//  Menu        move up       move down     choose          back one level
//  Picker      move up       move down     choose + back   back, no change
//  Editor      increase      decrease      next field/save previous / cancel
//  Message     -- any button closes --
//
// UP and DOWN repeat while held, so long lists scroll quickly.

#pragma once

#include <memory>

#include "app/app.h"
#include "core/buttons.h"
#include "gfx/canvas.h"

namespace liminal {

class Screen {
 public:
  virtual ~Screen() = default;
  virtual void draw(Canvas &c, App &app) = 0;
  // Handle one button event. May push/pop screens on `app`.
  virtual void onButton(const ButtonEvent &e, App &app) = 0;
  // How long the watch waits for the next press before giving up.
  virtual uint32_t idleTimeoutMs() const { return 30000; }
  virtual bool isFace() const { return false; }
};

// The bottom of the stack: shows the current face.
std::unique_ptr<Screen> makeFaceScreen();
// The main menu (Settings).
std::unique_ptr<Screen> makeMainMenu();
// A dismissable message.
std::unique_ptr<Screen> makeMessage(const char *title, const char *line1, const char *line2 = nullptr,
                                    const char *line3 = nullptr);

}  // namespace liminal
