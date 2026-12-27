# Your own pictures in the menus and the race HUD

The game's letters and 2D pictures were made for a 640 x 480 screen and look soft on a large
one. Each of them can be replaced by a PNG file of your own at a much higher resolution.
Where you have none, the game's own picture is shown.

ReTricky comes with new versions of the three sheets of letters, drawn for it
(`assets/letters/README.md`), so those are sharp without any files of yours.

## Making one

1. Start `save-original-pictures.bat` in the `dist` folder once (or run
   `retricky.exe --game-data game-data --save-pictures`). It saves the game's own pictures in
   `user-data\pictures\originals`, 484 files in these folders:

   | Folder | What is in it |
   |------|------|
   | `letters` | The three fonts: large, medium and small |
   | `menus` | Panels, logo, icons, controller, Basic Controls |
   | `race` | The race HUD: medals, the TRICKY meter, course badges, buttons |
   | `rider-profiles` | The riders' photos, four each |
   | `trick-book` | The riders' portraits and a photo for each trick |
   | `loading` | The loading screens, with a card for each course, rider and mode |
   | `tips`, `trick-tutorial`, `dvd-content` | The pictures of those screens |

2. Draw your own version, 8 times as wide and high for a 4K screen: 2048 x 2048 for a picture
   of 256 x 256, 1024 x 1024 for one of 128 x 128. Any size up to 8192 x 8192 works.
3. Save it under the same name in the same folder, but without `originals`:
   `originals\rider-profiles\mac-1.png` is replaced by `rider-profiles\mac-1.png`.
4. Start the game with **Menus** on ReTricky, on the Graphics tab of the settings (in the
   launcher, or F1 in the game). Switch it to Off and back to compare: that changes the size
   of the menus too.

Letters have a switch of their own there: **Text**.

Letters of your own are shown instead of ReTricky's. For the game's own letters beside your
other pictures, copy the files from `originals\letters` to `letters`.

If you save a file again while the game runs, the new picture appears after a moment. Take
the file away for the game's own, or ReTricky's in the case of letters.

## What to keep in place

- Many files are sheets with several small pictures or letters, and the game cuts them out by
  their place. Keep each at the same place and size in proportion. It helps to enlarge the
  original first and draw over it.
- Keep what is transparent transparent.
- The game colours the letters itself: draw them white. It also decides how far apart they
  are, so they must stay as wide as they are.
- Some photos are shown wider or narrower than their file. Look at them in the game.
- A sheet with buttons shows the ones you draw, also when another controller is chosen in
  the launcher.

Saving the originals again leaves the files that are there alone.

**Everything in `user-data` stays on your PC.** It is never committed or packed. The originals
belong to the game, also after editing or repainting them, and must not be shared.

## How it works

`game_pictures.cpp` lists the pictures and reads them from the game's files. It also works out
the hash of the texture the game makes of each: its pixels in the order the Xbox's graphics
chip keeps them (compressed ones as they are, fonts with 4 bits a channel).

`replaced_direct3d.cpp` sees which draws come from the game's own letter and picture functions, and `useOwnPicture` asks
`own_pictures.cpp` for the player's version by the texture's hash. It looks
for ReTricky's letters in `mods/ui/letters/ReTricky` beside the program, and then for all
pictures in `user-data/pictures`, whose files win.

It looks for new or changed files once a second and reads them on a thread of its own; until one is read, the game's own is shown. The
size of a texture does not matter to the game, as places on it go from 0 to 1.

Each picture gets smaller mip levels, down to the game's own size, for smaller screens. Wholly
transparent pixels take the colour of the shapes beside them, as the black or white that
drawing programs save there would show as a rim.

A picture of your own also wins over one of a texture pack (see hd-textures.md).

The title screen's logo and riders are on doors in the 3D world and have a picture of their
own: see title-screen-picture.md. The videos are not covered, and neither are the 3D world and the
riders, which can have HD textures.
