English · [한국어](tui-expressions_KO.md)

# Drawing parts of the terminal viewer

Parts drawn with characters. The layout stays as it is (left · middle · right); these widen how things are drawn inside it. In use now: the map (2D map view) and the graph of several rows (under the number of a topic and of an App link; left out in a low window). The rest is only in the gallery program (`tools/tui-gallery`).

Techniques inspired by [cli-kit](https://github.com/benjilx/cli-kit) (MIT). No code, glyph table or animation frame was copied; everything here is drawn anew.

## Rules

1. **Every picture has a number or a word beside it.** Color or shape never speaks alone.
2. **Things move only while real work runs.** No spinner on a lost connection. Charts advance when a new value arrives, not with the clock.
3. **Unchanged values write 0 bytes to the terminal.** People watch this over ssh.
4. **Readable without color and in ASCII.** Selection, focus and state also show as a character or as inverted text.
5. **Only characters the terminal draws itself**: box drawing, blocks, braille, plus the ● ○ ◐ ✓ ✗ ❯ ▲ already in use. Characters borrowed from another font (◉ ◎ ◷) are wider than a cell and overlap, and VTE 0.76 has no octants.
6. Colors come only from `core::Tone` and `core::palette`. Parts hold no sentences: the caller passes the text.

## Parts

| Part | File | Use |
|---|---|---|
| Big number (three rows) | `tui/views/big_number` | One value to read from afar: Hz, latency, battery |
| Trace · columns · heat strip | `tui/views/charts` — `trace` · `column_chart` · `heat_strip` | The last minute. A stopped value is a flat red line on the floor |
| Radar | `charts` — `radar` | The scan around the robot. One ring = 1 m |
| Tank | `charts` — `tank` | Big jobs with a known end (receiving a map, exporting a recording). Waves only while it runs |
| Rounded border with a title | `tui/views/panel` | Groups. Focus = accent color + inverted title, `progress` = the border is the progress bar |
| Checklist | `core/presentation/task_step` · `task_list` | Jobs with several steps: save → build the surface → done |
| Filter list | `core/presentation/filter_list` · `filter_list` | Picking a topic, map or App. Typing narrows it |
| Route map | `core/presentation/route_map` · `route_map` | TF tree, App links. The deepest branch runs straight down |
| Spinners | `tui/views/spinner` | Connecting, searching, saving and waiting each have their own shape |
| Changed row | `core/presentation/change_glow` | A state text that changed is inverted for 0.8 s |
| Color dots | `tui/painter/color_cell` — `ColorCanvas` | Small camera and depth pictures |
| Map | `tui/painter/dot_map_painter` | Below |

## Map

A character has only two colors (text and background). So **half blocks do not give more colors than quarter blocks**: top/bottom is one of the seven ways to split a quarter block. `DotMapPainter` computes the four dots of a character separately, then picks the split with the least color error. Two colors or fewer come out exactly; with three or more, the closest ones share a color.

The screen unit is one braille dot (half the width and a quarter of the height of a character, nearly square). The old `TuiMapPainter` used quarter blocks (1:2) as its unit, so its map looked stretched to twice the height. Only the tests use it now, to compare.

Who wins a character:

1. Text (names · ● · ┼) > braille (scan · path · arrow) > map colors. A later layer wins.
2. A character with braille has one background: the wall color if any part is wall, else the average of the four dots.
3. Without braille, the shape and color of walls come first; the rest is mixed into the other color.
4. No wall cell of the map is dropped: a dot looks at all it covers, not only at its center. The costmap never paints a wall.
5. A dot that covers unknown cells is darker by that share. It never pretends to be free.

On a terminal without color, walls are solid characters, unknown is ░ and free is blank; the heat strip becomes bar heights and the camera becomes shades (░▒▓█).

## Seeing them

```bash
cmake -S . -B build -G Ninja -DSRF_VIZ_TUI_PROJECT_DIR=$PWD/tools/tui-gallery -DSRF_BUILD_VIZ=OFF -DSRF_BUILD_VIZ_WEB=OFF
ninja -C build srf_viz_tui_gallery
./build/tui/project/srf_viz_tui_gallery --server 127.0.0.1:9000                   # v = the parts screen
./build/tui/project/srf_viz_tui_gallery --server 127.0.0.1:9000 --dump out        # no window: out/*.ansi
python3 tools/tui-gallery/vte_shot.py out/parts.160x48.ansi parts.png 160x48      # PNG drawn by VTE, the engine of gnome-terminal (nothing appears on the screen)
```

Tests: `tests/tui/test_expressions.cpp` (0 walls lost, 0 doors that look closed while a door is wider than two letters of the map — scan points on its frame fill their letter with wall — 0 unknown cells shown as free, widths, no color, 0 bytes when still) and `tests/tui/test_screen_facts.cpp` (a table of what each screen must show: 160×48, 80×24, without color). When a screen changes, add to the table and keep the rows it has.
