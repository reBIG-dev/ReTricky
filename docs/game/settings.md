# The settings file

The game reads its settings from `user-data/game.toml` when it starts. If the
file is missing it writes one with the defaults, each with a line saying what
it does. Options given on the command line win over the file, so a shortcut
such as `start-retricky-16x9.bat` still works.

The launcher's settings screen edits this same file (docs/launcher.md); it can
also be edited by hand with any text editor. Both the game and the launcher
read and write it through `settings/` (GameSettings), where each setting's
name, default and note are written down once.

## What is in it

| Setting | Values | Default | Same as |
|---------|--------|---------|---------|
| `display.window` | `"windowed"` or `"borderless"` (whole screen, no border) | `"windowed"` | `--borderless` |
| `display.render_scale` | 100 to 400 (percent of the window's size) | 100 | `--render-scale` |
| `display.field_of_view` | 75 to 150 (percent of the game's own) | 100 | `--field-of-view` |
| `display.hud_size` | 50 to 150 (percent of the game's own race HUD) | 100 | `--hud-size` |
| `display.aspect` | `"4:3"`, `"16:9"`, `"21:9"`, `"32:9"` or any `"W:H"` | `"4:3"` | `--aspect` |
| `display.hud_aspect` | `"W:H"` or `"full"` | `"4:3"` | `--hud-aspect` |
| `display.menus` | `"tv"` or `"full"` | `"tv"` | `--full-menus` |
| `display.sun_glare` | `true` or `false` | `true` | `--no-sun-glare` |
| `display.sharper_textures` | `true` or `false` | `false` | `--sharper-textures` |
| `display.draw_distance` | `"original"`, `"far"` or `"max"` | `"original"` | `--draw-distance` |
| `display.show_screen_edge` | `true` or `false` | `false` | `--show-screen-edge` |
| `game.unlock_everything` | `true` or `false` | `false` | `--unlock-everything` |

## The format

The file is a small part of TOML: `[section]` lines, `name = value` lines
where the value is text in double quotes, `true`, `false` or a number, and
`#` comments. ReTricky's own reader (runtime/core/src/settings_file.cpp)
handles only this much, so no outside library is needed yet.

Mistakes do not stop the game. A setting it does not know, a value of the
wrong kind or a line it cannot read is noted in the log (area "settings")
with its line number, and the default is used instead.
