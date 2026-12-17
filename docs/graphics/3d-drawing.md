# Drawing the game's 3D

Notes on how SSX Tricky draws in 3D through its Direct3D, and how ReTricky
will draw it with the SDL3 GPU API (decided 2026-12-16). Addresses are in the
USA `default.xbe`.

## What the game hands to Direct3D

The title menu (the first 3D screen) draws with `DrawIndexedVertices`
(triangle strips, primitive 6) and `DrawVertices` (quad lists, primitive 8),
using programmable vertex shaders. A vertex shader handle with bit 0 set is a
shader object at `handle - 1`; an even handle is a fixed-function vertex format
(FVF), set up by 0x00169D70 into 0x001749B8.

### Vertex shader objects

Found by logging the objects behind the handles the game sets
(`SetVertexShader`, 0x0016A770):

| Offset | Meaning |
|--------|---------|
| +0x00 | Reference count |
| +0x04 | Flags (bit 1: the program must be loaded; bit 2: see 0x0016A460) |
| +0x10 | Program length in instructions |
| +0x14 | Program length in 32-bit words (4 per instruction, plus 3) |
| +0x2C + 16 n | Vertex attribute n (n = 0 to 15): offset in the vertex |
| +0x30 + 16 n | Vertex attribute n: format |

An attribute format is the graphics chip's: the low 4 bits are the type and
the next 4 bits the number of components (0 = attribute not used).

| Type | Meaning |
|------|---------|
| 0 | Bytes, read as a Direct3D colour (B, G, R, A) |
| 1 | Signed 16-bit, scaled to -1 to 1 |
| 2 | 32-bit float |
| 4 | Bytes, read in order (R, G, B, A) |
| 5 | Signed 16-bit, not scaled |
| 6 | Packed normal (11, 11, 10 bits) |

Examples from the title menu:

- The 2D shader (handle 0x002E36F1): position 4 floats at 0, colour at 16,
  texture coordinates 2 floats at 20. This is the layout ReTricky already draws.
- A 3D shader (handle 0x002E4E91): 3 floats at 0, 1 float at 12, 3 floats at
  16, 1 float at 28, 3 floats at 32, 2 scaled shorts at 44, and more.

### Where the rest of a draw comes from

- **Programs.** `CreateVertexShader` (0x0016A290, still the game's own code)
  stores the chip commands that load the program at +0x168 in the shader
  object, +0x14 words long: a header for method 0x0B00 before every 8
  instructions, then 4 words per instruction. `LoadVertexShader` (0x0016A460)
  copies them into the command buffer. game/main/vertex_program.cpp reads
  them back out and runs them.
- **Streams.** For 3D models the game calls `SetVertexShaderInput`
  (0x0016A8F0): shader handle, stream count, and an array of streams, 12 bytes
  each (vertex buffer, vertex size, offset). Each attribute entry in the
  shader object (+0x28 + 16 n) is stream number, offset and format.
- **Matrices.** The game sets almost no constants (13 registers from 0:
  colours, fog and scale values). Its matrices go in as vertex attributes that
  no stream supplies, with `SetVertexData4f` (0x00169D10): v11 to v14 hold the
  rows of the world-view-projection matrix, v9 a row used for fog distance,
  and v2, v4, v5 and v6 values for each object.
- **Viewport.** Every program ends by dividing the position by w and moving it
  into the viewport with constants -38 (scale) and -37 (offset), which
  Direct3D sets from `SetViewport`. ReTricky sets them the same way, so
  positions come out in pixels with depth from 0 to 1.

## Plan

1. **Run the game's vertex shader programs on the CPU.** Each vertex shader is
   a short program for the Xbox graphics chip (13 to 23 instructions in the
   title menu). ReTricky reads the program, then runs it for each vertex with
   the constants the game set, giving positions, colours and texture
   coordinates ready to draw. This copies the Xbox exactly, needs no shader
   translation, and is fast enough for the vertex counts of a 2001 game. It
   can move to the GPU later if a profile says so.
2. **Draw with the SDL3 GPU API**, with a depth buffer, one vertex layout and a
   small set of ReTricky's own shaders.
3. **Pixel shaders:** the Xbox's are register combiner settings, not programs.
   One pixel shader of ReTricky's own, driven by the combiner settings as
   uniforms, covers them.
4. Render states (blending, depth, culling, fog) from the game's deferred
   render-state table (see direct3d-replacement.md).

## Wider screens

Running the vertex programs on the CPU also gives one place to widen the
picture for 16:9, 21:9 and 32:9 (a separate setting for the menus, so the
whole venue shows in the lounge): scale the horizontal position of every 3D
vertex, and keep 2D screens and the HUD at 4:3, centred or pinned to the
edges. The game skips objects it thinks are off screen, so its view and
culling settings must be found and widened as well, or objects at the sides
will be missing.

## Drawing on the GPU

The window draws through the SDL3 GPU API (game/main/gpu_drawer.cpp):
Vulkan, Direct3D 12 or Metal, whichever the PC has. Every vertex reaches it
already in screen coordinates (x and y in pixels, depth from 0 to 1, and 1/w),
so one vertex shader serves both 2D and 3D; it multiplies back by w so
textures and colours keep their perspective. 3D draws test and write a depth
buffer; 2D draws do not.

The game is drawn into a 4:3 picture of its own, at the largest multiple of
640 x 480 that fits the window's height, then copied into the window with
black bars. If no GPU device can be made (a test machine without a GPU, for
example), the window falls back to SDL's simple renderer without depth
(game/main/software_drawer.cpp).

Shaders are written in HLSL in game/shaders/. After changing one, run
`python tools/shaders/compile_shaders.py <path to shadercross>`, which writes
the SPIR-V, DXIL and MSL forms to game/shaders/compiled/; the build turns
those into compiled_shaders.h (cmake/EmbedFiles.cmake).

## Status

2026-12-16: the programs run on the processor and the title screen's 3D is
drawn (seen on the Linux VM through the simple renderer). The GPU drawer
passes a depth and blending test with Vulkan (software driver). Still to do:
clipping triangles that cross the camera plane (they are skipped for now),
the pixel shader object layout, render states (the game's own blending,
depth, culling and fog settings), and the other vertex streams (stream 1 and
up) for draws that use `SetStreamSource`.
