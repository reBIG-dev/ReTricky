# A title picture of your own

The first screen can show a picture of your own instead of the game's: the logo and
riders in the middle and the sides of a wide screen, all in one PNG file.

## Making one

1. Run `retricky.exe --save-title-template` once. It saves
   `user-data\title\title-template.png`: the game's title picture, enlarged, with
   ReTricky's artwork around it.
2. Paint over the template, or start a new picture of the same size: 8136 x 2560
   pixels. Lay `assets/title/title-guides.png` over it while you work and hide it
   before you save. It shows

   - what each screen shape shows (4:3, 16:9, 21:9 and 32:9),
   - the middle line, where the picture splits in two and slides apart when the game
     starts,
   - where the menu's text goes. Keep the picture dark or calm there.

3. Save it as `user-data\title\title-screen.png`.
4. Start the game with **Title screen artwork** on (in the launcher, or F1 in the game).

If you save the file again while the title screen shows, the new picture appears after a
moment. Switch the setting off, or take the file away, for the game's own picture.

The picture is on the two doors in front of the lounge, which the camera sees from slightly
above, so it leans outwards a little towards the top. The right door is about 7% narrower than
the left one. The game's own picture is shown the same way.

Another size works if it has the same shape. Where the picture is transparent, the game's
picture and ReTricky's artwork show through, so a file with only a new logo works too.

## In a release

A title picture in `assets\title\title-screen.png` comes with ReTricky: `build-game.bat`
copies it into `dist\title` and `pack-release.bat` packs it. A player's own in `user-data`
still comes before it.

**Only put a picture there that is drawn for ReTricky altogether.** The template, the SSX
Tricky logo and the riders belong to the game, also after editing or repainting them. A
picture with any of that stays in `user-data`, which is never committed or packed.

## How it works

`game/main/title_picture.cpp` finds and reads the file, and `title_filler.cpp` draws it on the
doors (see "Around the title picture" in 3d-drawing.md). It covers x from -620 to 1414 and y
from -100 to 540 in the doors' coordinates, four pixels to each: all that a 32:9 screen
shows. With a wider field of view its edges carry on mirrored.
