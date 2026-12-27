# HD textures by Bl4ckH4nd

Bl4ckH4nd has made an HD texture pack for the PlayStation 2 version of SSX Tricky. ReTricky can
import it: the courses, riders and menus are then shown with those pictures, four times as wide
and high as the game's own.

## Using it

1. Download the pack from Bl4ckH4nd (https://www.patreon.com/cw/Bl4ckH4nd/posts) and unpack it.
2. In the launcher, open **Settings**, then the **Graphics** tab. Under **Texture Pack**, choose
   **Import HD Textures from "Bl4ckH4nd"** and the folder of the pack.
3. When it is done, play. The row **Texture Pack** on the same tab (also under F1 in the game)
   switches between the game's own textures and the HD ones, to compare them.

The import takes a few minutes and 800 MB. It leaves the pack as it is, and ReTricky does not need
the pack afterwards.

**The pack is Bl4ckH4nd's work.** It does not come with ReTricky, and ReTricky does not download it.
Neither the pack nor what is imported from it belongs in this repository or in a release.
`user-data`, where the import goes, is in neither.

## What is covered

1,863 of the Xbox game's textures get an HD picture, from 1,861 of the pack's files: all ten
courses with their skies, the riders in all their outfits, the crowd, the lounge, some of the
menus' panels, the riders' photos, the Trick Book and the loading screens' cards.

These keep the game's own:

- The race HUD's buttons, as the PS2's are other buttons.
- 175 photos of the Trick Book, which are other pictures on the PS2.
- The light and the bumps of the snow, which only the Xbox has in this form, and particles.
- Some boards and small textures that have no match in the pack.

About 1,740 of the pack's files cannot be used on any game but the PS2's in an emulator: they are
pictures of the screen that the emulator saved while its maker played.

A picture of the player's own (see own-pictures.md) wins over one of the pack's.

## How it works

A PS2 emulator names a texture after two hashes of the PS2 game's data, which the Xbox's game
does not have. `assets/texture-packs/bl4ckh4nd.txt` says for each file which Xbox texture shows the
same thing, by the hash of that texture's contents. Players need nothing of the PS2's game.

The import (`textures/`) reads the pack's DDS files, which hold BC7 blocks, and

- makes them brighter: the PS2 keeps the scene's textures at half the Xbox's brightness, and
  the menus' at four fifths,
- does the same for how solid they are, where the PS2's most is 128 and not 255,
- gives see-through parts the colours beside them, where the pack has black there and the Xbox's
  texture does not (a black rim would show around leaves and fences),
- adds up to five smaller mip levels, and saves them as BC7 again.

The files go to `user-data/textures/bl4ckh4nd`, each named after the Xbox texture's hash.

In the game, `hd_textures.cpp` looks for a file with the hash of each texture that is drawn, and
reads it on a thread of its own. Until it is there the game's own is shown, so the game never waits.
Only 4 MB of new textures are sent to the graphics card in a frame.

The card reads BC7 blocks as they are, which takes a quarter of the memory of plain pixels. If more
than 512 MB is in use, textures not drawn for 5 seconds are forgotten. Without a graphics card that
reads BC7, the game's own textures are shown.

## How the list was made

Both versions keep their textures in the same files, in the same order and under the same names
(`.ssh` on the PS2, `.xsh` on the Xbox). With a copy of both discs, a script

1. worked out the emulator's two hashes for each PS2 texture and found the pack's file with that
   name (2,175 files). Where the emulator had kept only the colours in use, the file was found by its
   texture hash and the closest colours,
2. took the Xbox texture at the same place,
3. compared the two pictures at a small size, once with the brightness set right, and left out 177
   pairs that did not show the same thing.
