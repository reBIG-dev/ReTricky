# Letters

New versions of the three sheets of letters that the game's menus and race HUD use.
Drawn from scratch for ReTricky.

`large`, `medium` and `small` are the game's three sizes of letters.

Each PNG is 2048 x 2048 pixels, white on a see-through background: the game adds the
colour itself. Every letter is at the same place as on the game's own sheet, in
proportion, as the game cuts them out by their place. The SVG of the same name is the
drawing to edit; the PNG is made from it.

## Using them

The game shows these by itself while **Text** is on ReTricky (on the Graphics tab in the
launcher, or F1 in the game), as it is from the start. Choose Off for the game's own letters.

`build-game.bat` copies the PNGs to `dist\mods\ui\letters\ReTricky`, and
`pack-release.bat` puts them in the same folder of the release. To use other letters, do not change those copies: put yours in
`user-data\pictures\letters` under the same names, and they are shown instead.
docs/graphics/own-pictures.md says how such pictures work.

The game's own sheets belong to the game: never put them in this folder.
