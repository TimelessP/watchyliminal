# Design notes

Liminal's look comes from a few rules: a 200×200 screen of black and white
pixels, read at arm's length, often in poor light, for a second at a time.

## Principles

1. **The time is the hero.** On the home face, the time takes the full
   width in 66-pixel digits. Everything else is secondary and smaller.
2. **One typeface, five sizes.** Every character on the watch comes from
   *Liminal Rounded*, so faces and menus feel like one object.
3. **Ink and paper.** Two logical colours (`fg` and `bg` in `src/ui/ui.h`)
   swap in dark mode. Only things that are white or black in reality
   ignore the theme: the Moon's lit side and daylight on the time face's
   sun bar are always white.
4. **Quiet structure.** Hairlines and dithered grey tones separate areas;
   there are no boxes around content. Corners are rounded everywhere: the
   glyphs, the selection pill and the progress bars.
5. **Nothing moves unless it changed.** Digits are tabular (all the same
   width), so a new minute never shifts the layout.

## Liminal Rounded

![Font specimen](images/font-specimen.png)

"Large and easy to read, almost rectangular but with rounded corners."
Each glyph is a *skeleton*, a few strokes through points in a unit box,
written in [`assets/fonts/liminal.glyphs`](../assets/fonts/liminal.glyphs).
[`tools/fontgen/build_fonts.py`](../tools/fontgen/build_fonts.py) draws
the strokes at each size with that size's thickness, rounds the corners
(shapely buffers with fillets), and snaps the result to whole pixels. One
design therefore gives crisp bitmaps at every size.

| Size | Cap height | Stroke | Used for |
|---|---|---|---|
| Hero | 66 px | 11 px | the time (digits and `:` only) |
| Large | 30 px | 5 px | big numbers, titles, editors |
| Medium | 16 px | 3 px | menus, labels, values |
| Compact | 13 px | 2 px | the calendar grid (narrower) |
| Small | 10 px | 2 px | captions, units, hints |

Choices worth knowing:

- **Capitals only.** At these sizes capitals are clearer than lowercase.
  Lowercase text is drawn as capitals.
- **Look-alikes are kept apart**: 5 and S, 2 and Z, 0 and O, 1 and I,
  8 and B each differ in a deliberate detail.
- **Small sizes get simpler shapes** where a full design would clog (the
  glyph file's `when=small` variants).
- `°` is in the font (encoded as character 127; `drawText` maps the UTF-8
  degree sign to it).

## Layout grid

- 8 px margins on all sides (`kMargin`); content is 184 px wide.
- Vertical spacing in multiples of 4 px.
- Page pips at the very bottom show which face is showing; the current
  one is a dash.
- Menus show seven 24 px rows under a title rule. The selected row is an
  inverted pill, and a thin scrollbar appears when a list is longer than
  the screen.
- Editors show their button hints as keycaps along the bottom edge.
  `[MENU] NEXT` sits bottom left, next to the physical MENU button.

## Icons

![Icon sheet](images/icon-sheet.png)

Icons are hand-tuned pixel art in plain text files
([`assets/icons/*.txt`](../assets/icons)): `#` is ink, `.` is paper. That
makes them easy to edit and to review in a diff.
`tools/icongen/draft_icons.py` drew the first drafts from geometry, which
were then corrected by hand. Weather icons follow the
[WMO weather codes](https://open-meteo.com/en/docs) that Open-Meteo
returns, grouped into nine skies.

## The faces

- **Time.** The time, plus the three facts people check most often (steps,
  weather, the next sunrise or sunset). The daylight bar shows the shape of
  the day: night is dithered grey and daylight is white. You can see at a
  glance how much light is left, which matters in a British December.
- **Calendar.** A plain month grid in the Compact size, so two-digit dates
  stay readable. Today is a filled tile and weekends are lightly shaded.
  The year and ISO week number share the header.
- **Sun & Moon.** Sunrise, sunset and day length, with the change since
  yesterday: in winter it is cheering to see "+1M 49S". The Moon is drawn
  as it looks, with a curved terminator. Its dark side is a sparse dither,
  so the outline stays visible on either theme, and it is mirrored for the
  southern hemisphere.
- **Activity.** Today's steps large, then eight days as bars with today's
  weekday letter highlighted. Battery voltage is shown in full because
  people who own a Watchy like to know.
- **World.** Four rows, each a city, its time, its offset from home and
  its weekday. The weekday matters across the date line.
- **Picture.** The last page of the cycle: a full-screen image that makes
  the watch someone's own. It has no page pips, so nothing interrupts the
  picture.

## Refreshing the e-paper

E-paper keeps its image without power. A *partial* refresh changes only
what changed, in about 0.45 s and without flashing, but leaves faint ghosts
over time. A *full* refresh flashes black and white for about 2.6 s and
leaves a clean slate. Liminal uses partial refreshes and does a full one:

- every 31st refresh (about every half hour of minute ticks),
- when returning from the menus to a face,
- whenever dark mode is switched (inverting the whole screen partially
  ghosts badly).
