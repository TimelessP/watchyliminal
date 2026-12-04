// menu_ui.h: drawing helpers for menus, lists, editors and messages.
//
// Only drawing lives here; what a button does in a menu is decided in
// src/app/screens.cpp. Every menu-like screen shares this look:
//
//   SETTINGS                       <- title, Medium
//   ===============================    2 px rule
//   (TIME ZONE         LONDON)     <- selected row: solid pill, text knocked out
//    WORLD CLOCKS             >
//    SET TIME
//   ...                           |<- scroll bar when the list is long

#pragma once

#include "gfx/canvas.h"
#include "ui.h"

namespace liminal {

struct ListRow {
  const char *label;
  const char *value;  // right-aligned, may be nullptr or ""
};

constexpr int kListTop = 30;
constexpr int kRowHeight = 24;
constexpr int kVisibleRows = 7;

void drawTitle(Canvas &c, const char *title, const Theme &t);

// A scrolling list with one selected row. Rows are fetched through a
// callback so huge lists (80 cities) need no big array.
using RowFn = ListRow (*)(int index, void *user, char *valueBuf, int valueBufSize);
void drawList(Canvas &c, int count, int selected, RowFn row, void *user, const Theme &t);

// A centred message: title, up to 6 body lines, optional footer hint.
void drawMessage(Canvas &c, const char *title, const char *const *lines, int lineCount, const char *hint,
                 const Theme &t);

// A small hint along the bottom edge ("PRESS ANY BUTTON").
void drawHint(Canvas &c, const char *hint, const Theme &t);

// Button hints along the bottom edge, drawn as little keycaps:
//
//   [MENU] SAVE                [BACK] CANCEL
//
// MENU is the watch's bottom-left button, so its hint sits bottom-left.
// Pass nullptr for either side to leave it empty.
void drawKeyHints(Canvas &c, const char *leftKey, const char *leftAction, const char *rightKey,
                  const char *rightAction, const Theme &t);

}  // namespace liminal
