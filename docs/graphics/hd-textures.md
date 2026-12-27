# HD texture packs

A texture pack shows the courses, riders and menus with other pictures, usually much sharper than
the game's own. ReTricky reads packs from a folder: nothing has to be installed or imported.

## Using a pack

1. Download a pack and unzip it.
2. Put its folder in `mods\texturepacks`, beside `retricky.exe`. For example
   `mods\texturepacks\Bl4ckH4nd`. Its pictures can be in that folder or in folders inside it.
3. In the launcher, open **Settings**, **Graphics**, and choose it under **Texture Pack**. F1 in
   the game has the same row, to compare the pack with the game's own textures.

There can be as many packs as you like, each in a folder of its own. The row shows the names of
the folders. It is greyed out while there are none with a picture that ReTricky can use.

If you add a pack while ReTricky is open, come back to the launcher's window, or close the F1
menu and open it again. Where a pack has no picture, the game's own texture is shown.

The first time a pack is shown, its pictures appear one after another over some seconds, as each
has to be prepared for the graphics card. The result is kept in `user-data\texture-cache`, so the
next time is quick. That folder can grow to about the size of the pack. It is safe to delete.

## The pack by Bl4ckH4nd

Bl4ckH4nd has made an HD pack for the PlayStation 2 version of SSX Tricky, with pictures four
times as wide and high as the game's: https://www.patreon.com/cw/Bl4ckH4nd/posts

**The pack is Bl4ckH4nd's work.** It does not come with ReTricky, and ReTricky does not download
it. It does not belong in this repository or in a release. `mods` and `user-data` are in neither.

1,863 of the Xbox game's textures get a picture from it, from 1,861 of its files: all ten courses
with their skies, the riders in all their outfits, the crowd, the lounge, some of the menus'
panels, the riders' photos, the Trick Book and the loading screens' cards.

These keep the game's own:

- The race HUD's buttons, as the PS2's are other buttons.
- 175 photos of the Trick Book, which are other pictures on the PS2.
- The light and the bumps of the snow, which only the Xbox has in this form, and particles.
- Some boards and small textures that have no match in the pack.

About 1,740 of the pack's files cannot be used on any game but the PS2's in an emulator: they are
pictures of the screen that the emulator saved while its maker played.

## Making a pack

Make a folder in `mods\texturepacks` and put your pictures in it. Each file's name says which of
the game's textures it takes the place of. Two kinds of names work, and a pack can mix them:

- **The PS2's names**, as the emulator PCSX2 and Bl4ckH4nd's pack have them, such as
  `19b869a88b5364f5-799822e9860b7bca-00005ddb.png`. The names that work are those in
  `assets/texture-packs/bl4ckh4nd.txt`. ReTricky makes these pictures brighter, as the PS2 keeps
  its textures darker.
- **The Xbox's names**: the 16 digits in the second column of that list, such as
  `5f8b6db8f953f2a7.png`. These are shown as they are.

If a pack has both for one texture, the Xbox's name wins.

A picture can be a PNG file, or a DDS file with BC7. Its width and height must be multiples of 4,
up to 8192. Keep the shape of the original. The log says which pictures could not be used.

A picture for the menus in `user-data\pictures` (see own-pictures.md) wins over one of a pack.

## How it works

A PS2 emulator names a texture after two hashes of the PS2 game's data, which the Xbox's game
does not have. `assets/texture-packs/bl4ckh4nd.txt` says for each file which Xbox texture shows the
same thing, by the hash of that texture's contents. Players need nothing of the PS2's game.

`textures/` finds the packs and reads their pictures. It

- makes PS2 pictures brighter: the PS2 keeps the scene's textures at half the Xbox's brightness,
  and the menus' at four fifths,
- does the same for how solid they are, where the PS2's most is 128 and not 255,
- gives see-through parts the colours beside them, where the pack has black there and the Xbox's
  texture does not (a black rim would show around leaves and fences),
- adds up to five smaller mip levels, and makes BC7 of it all.

The result goes into the cache, in a folder with the pack's name, with the same saving time as the
picture it was made from. If the picture is saved again, it is prepared again. DDS files with the
Xbox's names that have mip levels need none of this and are read from the pack each time. Nothing
is added to the cache while the drive has less than 2 GB free.

In the game, `hd_textures.cpp` looks for a picture for the hash of each texture that is drawn, and
reads it on a few threads of its own. Until it is there the game's own is shown, so the game never
waits. Only 4 MB of new textures are sent to the graphics card in a frame.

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
