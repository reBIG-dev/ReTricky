# SMAA

Enhanced Subpixel Morphological Antialiasing by Jorge Jimenez, Jose I.
Echevarria, Belen Masia, Fernando Navarro and Diego Gutierrez, from
https://github.com/iryoku/smaa at commit
71c806a838bdd7d517df19192a20f0c61b3ca29d. MIT licence: see LICENSE.txt.

ReTricky smooths the edges of everything it draws with it (see "Smooth edges
(SMAA)" in docs/graphics/3d-drawing.md).

- SMAA.hlsl is the original file, unchanged except for line endings.
- smaa_area.bin and smaa_search.bin are the bytes of the areaTexBytes and
  searchTexBytes arrays in the original Textures/AreaTex.h (160 x 560, two
  bytes a pixel) and Textures/SearchTex.h (64 x 16, one byte a pixel),
  unchanged. They are kept as plain bytes so the build can embed them.
