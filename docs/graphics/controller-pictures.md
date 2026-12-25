# The player's controller in the game's pictures

The Xbox version shows an Xbox controller and its buttons in many places. When
the player chooses another controller (docs/launcher.md), the game shows that
one. This is in `game/main/controller_pictures.cpp`.

## How it works

All these pictures come from six textures, each a sheet with small pictures.
`replaced_direct3d.cpp` recognises them by a hash of their contents:

| File in `data/textures` | Texture | Seen in |
|------|------|------|
| `hudgame.xsh` | `hud1` | Races |
| `hudtrick.xsh` | `hud1` | Lessons, with a controller to mark buttons on |
| `hud.xsh` | `xbox` | Tips |
| `fe_1.xsh` | `xbox` | Menus and Configure Controller |
| `loading.xsh` | `lcon` | The loading screen before the lessons |
| `splash.xsh` | `cont` | Basic Controls, the whole screen |

Such a sheet is drawn anew at eight times the size when it is first used, or when
another controller is chosen: the game's picture, enlarged, with the chosen
controller's buttons over the Xbox's. This takes up to a second or more on a
thread of its own (`game/main/controller_sheets.cpp`). Until it is done, one of four
times the size is shown (`TextureImage::meanwhile`), which is drawn at once. The large
one goes to the graphics card in parts, so the screen never stands still for it. Both
are kept until another controller is chosen, as the game loads its sheets anew for each
race. Basic Controls shows for half a
second only, right before the EA BIG video, so it is drawn as soon as ReTricky
starts. The game's files do not change. The new sheet is marked as
`TextureImage::redrawn`.

A sheet of the player's own (docs/graphics/own-pictures.md) comes before this one, so it
shows the buttons that are drawn on it, whatever controller is chosen.

The pictures come from `icons` beside the program (assets/icons/README.md). The
Xbox profile has none, so its buttons look as they always did. The Xbox Alt
profile changes the buttons and keeps the game's picture of the whole controller. GC Alt takes what it does not have from GC.

## Button prompts

The game shows which buttons to press as a row of loose pictures and letters, such
as "R1 + Square" for an uber trick, and leaves as much room as the Xbox's buttons
need. White and Black are small ovals there, but L1 and R1 are wide. So for a
profile with pictures of its own, `game/main/button_prompts.cpp` spaces every such
row anew at the end of the frame: its buttons are equally large whatever their
shape, with the same gap everywhere, and the row keeps its middle. In a line of
text, the text after the button moves along instead. All of it goes by the shapes
of the pictures, so new ones need no changes in the code. On a sheet of the
player's own, what is drawn in the button's place counts. An empty border around a
picture is cut off, so that it does not make the button smaller.

The menus have a line of text with one button beside it, as in "select", "back"
or "Are you sure?". The game draws these buttons about two pixels too high, and those of a
list not quite below each other. `button_prompts.cpp` puts each one level with the
small letters of its text, always as far from it, and the buttons of a list in one
column. The texts and the sizes stay. This goes for the Xbox's own buttons as well.
Which buttons they are is in docs/game/menu-buttons.md.

## The whole controller

The PS2, GameCube, Xbox 360 and Switch profiles also replace the controller itself. The lines
between it and the game's texts are part of the Xbox's picture, so ReTricky draws
its own. `kControllers` has the place of every button on these controllers;
`linesToPs2`, `linesToGameCube` and `linesToModern` (the Xbox 360's and the Switch's)
say how each line runs.

Every profile has the PS2 version's controls (docs/game/grabs.md): White and Black
grab, Y is the modifier and only X boosts. The game's lines for the Xbox controller
lead elsewhere, so on Configure Controller, the loading screen before the lessons and
Basic Controls the Xbox controller is drawn again too (`kXboxController`,
`linesToXbox` and `changeBasicControls`). Its picture without lines is the player's
own, from `hudtrick.xsh`.

In the lessons, the game puts a mark on the button to press. `markMove` finds
which button of the Xbox controller that is and moves the mark to the same button
on the controller shown.

Basic Controls is one picture. The PS2's and the GameCube's are whole screens from
those versions. For the Xbox 360 and the Switch, `eraseController` paints over the
Xbox controller in the player's own, and `drawModernBasicControls` puts the other one
there with its lines.
