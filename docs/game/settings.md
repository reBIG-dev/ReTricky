# The settings file

The game reads its settings from `user-data/game.toml` when it starts. If the
file is missing it writes one with the defaults, each with a line saying what
it does. Options given on the command line win over the file, so a shortcut
such as `start-retricky-16x9.bat` still works.

The launcher's settings screen edits this same file (docs/launcher.md); it can
also be edited by hand with any text editor. Both the game and the launcher
read and write it through `settings/` (GameSettings), where each setting's
name, default and note are written down once. They can also be changed while
playing, with F1 (docs/game/settings-menu.md).

## What is in it

| Setting | Values | Default | Same as |
|---------|--------|---------|---------|
| `display.window` | `"windowed"` or `"borderless"` (whole screen, no border) | `"windowed"` | `--borderless` |
| `display.render_scale` | 75 to 200 (percent of the window's size) | 100 | `--render-scale` |
| `display.frame_rate` | 30 to 240, or 0 for no limit (the most frames shown a second; above 60, pictures in between are added) | 60 | `--frame-rate` |
| `display.steady_frame_rate` | `true` or `false` (`true` lowers the render scale by itself, to 75 at the lowest, while the graphics card cannot keep up) | `true` | `--no-steady-frame-rate` |
| `display.vsync` | `true` or `false` (`false` shows frames at once; can tear) | `true` | `--no-vsync` |
| `display.field_of_view` | 75 to 150 (percent of the game's own) | 100 | `--field-of-view` |
| `display.hud_size` | 50 to 150 (percent of the game's own race HUD) | 100 | `--hud-size` |
| `display.aspect` | `"4:3"`, `"16:10"`, `"16:9"`, `"21:9"`, `"32:9"` or any `"W:H"` | `"4:3"` | `--aspect` |
| `display.hud_aspect` | `"W:H"` or `"full"` | `"4:3"` | `--hud-aspect` |
| `display.race_hud` | `true` or `false` (`false` shows none of the race HUD) | `true` | `--no-race-hud` |
| `display.hud_countdown` | `true` or `false` (the numbers and GO at the start; only with `race_hud`) | `true` | `--no-hud-countdown` |
| `display.hud_score` | `true` or `false` (the score, with the points of each trick; only with `race_hud`) | `true` | `--no-hud-score` |
| `display.hud_timer` | `true` or `false` (the time of the race; only with `race_hud`) | `true` | `--no-hud-timer` |
| `display.menus` | `"tv"` ("ReTricky" on the settings screen: larger menus, and your own pictures where there are any; see docs/graphics/own-pictures.md) or `"full"` ("Off") | `"tv"` | `--full-menus` |
| `display.sun_glare` | `"xbox"`, `"ps2"` (half as strong) or `"off"` | `"xbox"` | `--sun-glare` |
| `display.title_artwork` | `"off"`, `"retricky"` (artwork around the game's picture on wide screens), `"rotation"` (pictures take turns, see docs/game/mods.md), or the name of a picture in `mods/ui/title`, or its place in `mods/ui` if it is in a mod. `""` is not chosen yet: such a picture if there is one, or else `"retricky"` (see docs/graphics/title-screen-picture.md) | `""` | `--title-artwork` |
| `display.cinematic_bars` | `true` or `false` (black bars during the look at the course before a race) | `true` | `--no-cinematic-bars` |
| `display.sharper_textures` | `true` or `false` | `false` | `--sharper-textures` |
| `display.show_frame_rate` | `true` or `false` (the number of pictures shown a second, in the window's top left corner and in the F1 menu) | `false` | |
| `display.draw_distance` | `"original"`, `"far"` or `"max"` | `"original"` | `--draw-distance` |
| `display.show_screen_edge` | `true` or `false` | `false` | `--show-screen-edge` |
| `display.soft_shadows` | `true` or `false` | `false` | `--soft-shadows` |
| `display.shadow_softness` | 0 to 100 (only with soft shadows) | 50 | `--shadow-softness` |
| `display.snow_look` | `"xbox"` or `"ps2"` (smooth snow) | `"xbox"` | `--snow-look` |
| `display.weather` | `"xbox"` or `"ps2"` (no thick fog while it snows) | `"xbox"` | `--weather` |
| `display.snowfall` | `"chance"` (as in the game, rare), `"always"` or `"never"` | `"chance"` | `--snowfall` |
| `display.lightmap_smoothing` | `true` or `false` | `false` | |
| `display.hd_text` | `true` or `false` (ReTricky's letters, or the player's own, in the menus and the race HUD) | `true` | `--no-hd-text` |
| `display.texture_pack` | The name of a folder in `mods/texturepacks`, or `""` for none (see docs/graphics/hd-textures.md) | `""` | `--texture-pack` |
| `game.unlock_everything` | `true` or `false` | `false` | `--unlock-everything` |
| `game.full_stats` | `true` or `false` (only with `unlock_everything`; see docs/game/cheats.md) | `false` | `--full-stats` |
| `game.broken_stats` | `0` (off), or `65` to `500` stat points (only with `full_stats`) | `0` | `--broken-stats 150` |
| `game.always_tricky` | `true` or `false` | `false` | `--always-tricky` |
| `game.always_boost` | `true` or `false` | `false` | `--always-boost` |
| `game.camera` | `"third"`; `"first"` (first person) is not ready and is ignored | `"third"` | `--first-person` |
| `game.camera_preset` | The name of a file in `mods/ui/camera`, its place in `mods/ui` if it is in a mod (such as `"camera/my-cameras/mine.toml"`), or `""` for the game's own cameras (see docs/game/camera-presets.md) | `""` | `--camera-preset` |
| `game.skip_intro_videos` | `true` or `false` (straight to the title screen when the game starts) | `false` | `--skip-intro-videos` |
| `game.discord` | `true` or `false` (show on Discord what you are playing; see docs/discord.md) | `false` | |
| `game.swap_menu_back` | `true` or `false` (in the menus, swaps Triangle with Circle on a PS2 controller and B with Y on the others; see docs/game/menu-buttons.md) | `false` | |
| `game.camera_button` | `"none"`, `"y"` or `"b"` (Triangle and Circle on a PS2 controller), `"left_stick_click"` or `"right_stick_click"`: goes to the next camera in a race (see docs/game/camera-presets.md) | `"none"` | |

Settings keep their section in the file, whichever tab the settings screens show them on.

## The controls

`game.controller_profile` says which controller the player has: `"xbox"` (the
default), `"xbox_alt"`, `"xbox360"`, `"ps2"`, `"gamecube"`, `"gamecube_alt"` or
`"switch"`. The alt ones only have other pictures. The profile decides which
section below is used and which controller is shown (see docs/launcher.md). The
defaults are the same for all (see docs/game/grabs.md).

`[keyboard]` and a section for each profile, such as `[controller_ps2]`, have a
line for each button and stick direction of the Xbox controller:

```
[keyboard]
a = "Space"
left_trigger = "Left Shift"

[controller_ps2]
white = "leftshoulder"
left_stick_up = "-lefty"
```

- Keys have SDL's names and go by their place on a US keyboard, so they are in
  the same place on any layout.
- Controller buttons have SDL's names too: `a`, `b`, `x` and `y` by position
  (`a` is the lowest), `leftshoulder` and `rightshoulder` (L1 and R1),
  `lefttrigger` and `righttrigger` (L2 and R2), `back`, `start`, `leftstick`
  and `rightstick` (pressing a stick in), `dpup` and so on, and `paddle1` to
  `paddle4`.

  A stick needs a direction: `-leftx` left, `+leftx` right, `-lefty` up,
  `+lefty` down, and the same with `rightx` and `righty`.
- `""` is none. A name the game does not know is noted in the log, and that
  control does nothing.
- `game.controls_version` is 2 since all profiles have the same defaults. In a file
  without it, each profile had its own; ReTricky then keeps only what differs from
  those, and uses the new defaults for the rest.
- Older files have one `[controller]` section. What was changed there goes to
  the profile that was chosen. The Keyboard profile there was becomes Xbox.
- Every connected controller uses the same buttons. The keyboard always plays
  as the first controller.
- A trigger keeps how far it is pressed, wherever it is used. A stick used as
  a button counts from halfway.

The list of controls and their defaults is in `settings/src/controls.cpp`; the
game reads them in `game/main/game_input.cpp`. The easiest way to change them
is the launcher's Controls tab or the game's settings menu.

## The format

The file is a small part of TOML: `[section]` lines, `name = value` lines
where the value is text in double quotes, `true`, `false` or a number, and
`#` comments. ReTricky's own reader (runtime/core/src/settings_file.cpp)
handles only this much, so no outside library is needed yet.

Mistakes do not stop the game. A setting it does not know, a value of the
wrong kind or a line it cannot read is noted in the log (area "settings")
with its line number, and the default is used instead.

The launcher marks a setting "(Experimental)" while the game's side of it is
not yet tested. Lightmap smoothing is read and saved, but the game does not
use it yet. `display.show_screen_edge` has no row either: it
shows menu pieces that are not meant to be seen, which only helps when looking
for mistakes. Edges are always smoothed; `display.smooth_edges` in an older
file is ignored.

Older files can also have `display.title_filler`, where `false` counts as title artwork `"off"`;
`display.hd_hud`, which counts for the text; and `display.hd_menus` and `display.hd_textures`, which
are ignored: the menus' pictures go with `display.menus`, and a texture pack is chosen by its name.

A row is greyed out while another setting makes it useless: Shadow Softness
without Soft Shadows, and the two stats cheats without Unlock everything
(`Setting::matters` in setting_list.cpp). So are Texture Pack and
Camera Presets while there are none to choose from. Settings can share a heading, such as
Cheats (`Setting::heading`). Discord Rich Presence is greyed out in a ReTricky
without an application on Discord (docs/discord.md).

Camera View (`game.camera`) has no row until first person is ready. Setting
`kFirstPersonReady` in game_settings.h to true brings the row back.
`--first-person` still shows the view as it is now.
