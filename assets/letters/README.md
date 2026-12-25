# Letters

New versions of the three sheets of letters that the game's menus and race HUD use.
Drawn from scratch for ReTricky.

`large`, `medium` and `small` are the game's three sizes of letters.

Each PNG is 2048 x 2048 pixels, white on a see-through background: the game adds the
colour itself. Every letter is at the same place as on the game's own sheet, in
proportion, as the game cuts them out by their place. The SVG of the same name is the
drawing to edit; the PNG is made from it.

## Using them

**ReTricky does not load these by itself yet.** To see them in the game:

1. Copy `large.png`, `medium.png` and `small.png` to `user-data\pictures\letters`, beside
   the game. The names are already right: they are those of the originals that
   `save-original-pictures.bat` saves in `user-data\pictures\originals\letters`.
2. Start the game with **HD HUD and menus** on (in the launcher, or F1 in the game).

Take the files out of that folder for the game's own letters.
docs/graphics/own-pictures.md says how such pictures work.

They are not copied to `dist` and are not part of a release. The game's own sheets
belong to the game: never put them in this folder.
