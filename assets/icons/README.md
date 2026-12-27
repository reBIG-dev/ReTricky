# Controller pictures

The pictures of controllers and their buttons: beside the controls in the
launcher and the F1 menu, and in the game itself in place of the Xbox's
(docs/graphics/controller-pictures.md). There is one folder for each controller
profile:

| Profile | Folder |
|------|------|
| Xbox | `xbox/` (not needed: the player's own copy of the game has these) |
| Xbox Alt | `xboxOG_alt/` |
| Xbox 360 | `xbox360/` |
| PS2 | `ps2/` |
| GC | `gamecubeOG/` |
| GC Alt | `gamecubeALT/` |
| Switch | `switch/` |

Each picture is a PNG with a see-through background, best at 128 x 128 pixels
or more. An empty border does not matter. It is named after the button of the
Xbox controller it stands for:

| File | Xbox | For example on a PS2 controller |
|------|------|------|
| `a.png` | A | Cross |
| `b.png` | B | Circle |
| `x.png` | X | Square |
| `y.png` | Y | Triangle |
| `white.png` | White | L1 |
| `black.png` | Black | R1 |
| `left_trigger.png` | Left trigger | L2 |
| `right_trigger.png` | Right trigger | R2 |
| `start.png` | Start | Start |
| `back.png` | Back | Select |
| `left_stick.png` | Left stick | Left stick |
| `right_stick.png` | Right stick | Right stick |
| `left_stick_click.png` | Left stick pressed in | L3 |
| `right_stick_click.png` | Right stick pressed in | R3 |
| `dpad_up.png`, `dpad_down.png`, `dpad_left.png`, `dpad_right.png` | D-pad | D-pad |

A stick can also have a picture for each direction, such as `left_stick_up.png`.
They are shown beside the controls.

Six folders have names of their own for some of these (the list is
`folderNames` in `input/src/button_icons.cpp`):

| Folder | Names |
|------|------|
| `xboxOG_alt/` | `A.png`, `B.png`, `X.png`, `Y.png`, `LT.png`, `RT.png` |
| `xbox360/` | The same, and `LB.png` and `RB.png` |
| `ps2/` | `cross.png`, `circle.png`, `square.png`, `triangle.png`, `L1.png`, `R1.png`, `L2.png`, `R2.png`, `L3.png`, `R3.png`, `select.png` |
| `gamecubeOG/` and `gamecubeALT/` | After the letters on them: `b.png` is the GameCube's B, where the Xbox has X, and `x.png` its X, where the Xbox has B. `right_shoulder.png` is Z, `left_shoulder.png` stands for the left bumper and `select.png` for Select, which it does not have, and `c_stick.png`, `c_stick_up.png` and so on are the C-stick |
| `switch/` | After the letters on them too: `a.png` is the Switch's A, where the Xbox has B, and `x.png` its X, where the Xbox has Y. Also `L.png`, `R.png`, `ZL.png`, `ZR.png`, `plus.png` (Start) and `minus.png` (Select) |

The game itself also shows these:

| File | Shows |
|------|------|
| `dpad.png` | The whole D-pad |
| `controller.png` | The whole controller, for the PS2, GameCube, Xbox 360 and Switch. The game draws lines to its buttons, so a new picture needs them in the same places as the old one. |
| `basic_controls.png` | The game's whole Basic Controls screen, 512 x 512. Not needed: without it, the controller is drawn on the player's own screen |

A picture that is missing in an Alt folder is taken from the other folder for that
controller. One that is still missing is taken from `xbox/`, and one that is missing there
from the player's own copy of the game, so a set can be added bit by bit.

## Pictures that can be shared

Everything in `gamecubeOG/` and `ps2/`, `left_shoulder.png` and `select.png` in
`gamecubeALT/`, and every `controller.png` were drawn for ReTricky. The controllers
have no logos. Those of the Xbox 360 and the Switch were made from `controller.svg`
beside them, at 1216 x 900 pixels. The others are drawn by scripts in
`tools/controller_icons`, which need Python and Edge or Chrome:

| Script | Draws |
|------|------|
| `draw_ps2_buttons.py` | The PS2's buttons |
| `draw_ps2_controller.py` | `ps2/controller.png` |
| `draw_gamecube_pictures.py` | The GameCube's buttons and `controller.png`, for `gamecubeOG/` and `gamecubeALT/` |

The button pictures in `xboxOG_alt/`, `xbox360/`, `switch/` and `gamecubeALT/`
are by Nicolae "Xelu" Berbece, from https://consolemods.org/wiki/Category:Button_Icons
(the Switch's from the artist's own page, https://thoseawesomeguys.com/prompts/),
and are in the public domain (CC0; see THIRD_PARTY.md). They can be in the
repository and in a release. Before adding a picture from there, read the licence
on its own page.

`buttons/` is not read by ReTricky and is left out of a release.

## Pictures from the game's discs

ReTricky does not need any. To see the ones of your own PS2 or GameCube disc,
`tools/console_pictures/read_console_pictures.py` reads them from your disc images into
`console-pictures/` in the repository's folder, which Git ignores.

Copied into `dist\icons\ps2` or `dist\icons\gamecubeOG` they take the place of
ReTricky's drawings until the next build. They belong to the game: **never commit or
share them, also not in a `dist` folder.** `buttons/ps2_buttons/` has the PS2's buttons
from its disc on the computer where ReTricky is made; it is ignored too.

`build-game.bat` copies this folder to
`dist\icons`, where pictures can be tried without building again. It writes over
pictures of the same name there, so put the final ones in this folder.
