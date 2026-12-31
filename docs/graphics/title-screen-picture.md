# A title picture of your own

The first screen can show a picture of your own instead of the game's: the logo and
riders in the middle and the sides of a wide screen, all in one PNG file.

Save it as `mods\ui\title\titlescreen.png`, beside `retricky.exe`, and start the game. The
launcher makes the folder the first time it opens.

The row **Title Screen Artwork** (on the Graphics tab in the launcher, or F1 in the game) offers

- **Off:** the title screen as on the Xbox,
- **ReTricky:** the game's own picture, blended into a plain colour on wide screens,
- every PNG file in that folder, by its name, so you can have several and switch,
- the title screens in UI mods, such as those from the launcher's Community page
  (docs/game/mods.md says which pictures count),
- **In rotation:** another picture each time the game starts, once you have set that on the
  launcher's Mods screen (docs/game/mods.md).

Until you choose, your own picture is shown if there is one, `titlescreen.png` before others
and those in UI mods last,
and ReTricky's artwork if there is none.

A picture in the shape of your screen, such as 1920 x 1080 for 16:9, fills the screen; a little
is cut off at its edges. On a wider screen than the picture it is black at the sides.

If you save the file again while the title screen shows, the new picture appears after a
moment. Choose Off or ReTricky, or take the file away, for the game's own picture.

## One picture for every screen shape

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

3. Save it as `mods\ui\title\titlescreen.png`.

**The template holds artwork from your game disc**, also after editing or repainting it. Don't
share a picture with any of it: draw your own from scratch for that.

The picture is on the two doors in front of the lounge, which the camera sees from slightly
above, so it leans outwards a little towards the top. The right door is about 7% narrower than
the left one. The game's own picture is shown the same way.

Another size of the same shape works too. Where a picture is transparent, the game's
picture and ReTricky's artwork show through, so a file with only a new logo works too.

## How it works

`game/main/title_picture.cpp` finds and reads the file, and `title_filler.cpp` draws it on the
doors (see "Around the title picture" in 3d-drawing.md). It covers x from -620 to 1414 and y
from -100 to 540 in the doors' coordinates, four pixels to each: all that a 32:9 screen
shows. With a wider field of view its edges carry on mirrored.

A picture of any other shape is first put in the middle of one of that shape, 520 of its 640
units high, which is a little more than a screen shows. The space around it is black, or
transparent where the picture's edge is.
