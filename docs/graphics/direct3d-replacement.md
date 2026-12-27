# Replacing the game's Direct3D

Decided 2026-12-15: ReTricky draws the game by supplying its own versions of the
Direct3D functions the game calls, and renders through SDL3. The graphics chip
(NV2A) is not emulated.

## Why this works for SSX Tricky

- The game's own code (.text) never touches the graphics chip registers
  (0xFD000000 and up) and never touches the command buffer pointer. Only the
  Direct3D library (the D3D section, 0x00166F80 to 0x001777D8) does.
- The game calls 44 functions in the D3D, D3DX and XGRPH sections, from 480
  places.
- The game also writes some Direct3D state straight into memory, without a
  call. Our replacement must read these cells when it draws (see "State the game
  writes directly").

## Direct3D data in game memory

| Address | What it is |
|---------|------------|
| 0x001776C0 | Pointer to the device (always 0x00174B30 once created) |
| 0x00174B30 | The device. Offset 0 is the command buffer write pointer, offset 4 its limit |
| 0x00174B38 | Dirty flags for the deferred states below |
| 0x001746B0 | Deferred render states, 4 bytes each, indexed by state number |
| 0x001744B0 | Deferred texture stage states: (stage * 32 + state) * 4, numbered as below |
| 0x001776C8, 0x001776CC | Command buffer sizes (default 0x8000 and 0x80000) |

## Texture stage state numbers

The game's version of Direct3D numbers its texture stage states differently
from later ones: the colour and alpha operations come first.

| Numbers | States |
|---------|--------|
| 0 to 9 | COLOROP, COLORARG0, COLORARG1, COLORARG2, ALPHAOP, ALPHAARG0, ALPHAARG1, ALPHAARG2, RESULTARG, TEXTURETRANSFORMFLAGS |
| 10 to 12 | ADDRESSU, ADDRESSV, ADDRESSW (1 wrap, 2 mirror, 3 clamp, 4 border, 5 clamp to edge) |
| 13 to 15 | MAGFILTER, MINFILTER, MIPFILTER (0 none, 1 point, 2 linear, 3 anisotropic) |
| 16 to 18 | MIPMAPLODBIAS (a float), MAXMIPLEVEL, MAXANISOTROPY |

The numbers were worked out from the game's own calls: it sets states 0 to
7 to "texture times diffuse colour" at start-up, and states 10 and 11
together to 1 or 3 per material.

## State the game writes directly

The game writes to 0x00174794 to 0x001747D4 (inside the deferred render state
table) from functions 0x000B1370, 0x000FAAE0, 0x00104330, 0x00104880,
0x00104F00 and 0x001000E0. The values are already in the chip's encoding, for
example 0x302/0x303 for alpha blending and 0x203 for "less or equal".

## The functions the game calls

Names are worked out from what each function does (mostly the graphics chip
commands it emits). "?" marks a name that still needs checking.

Calling convention: "fast" means the arguments come in ecx and edx; "stack N"
means N bytes of arguments on the stack, removed by the function.

| Address | Calls | Arguments | Name |
|---------|------:|-----------|------|
| 0x00166FE0 | 53 | fast | SetRenderState_Simple: one chip setting (method in ecx, value in edx; see 3d-drawing.md) |
| 0x00167010 | 10 | fast | SetRenderState, deferred form (table at 0x001746B0) |
| 0x00167090 | 83 | fast + stack 4 | SetTextureStageState, deferred form (table at 0x001744B0) |
| 0x00167170 | 4 | stack 4 | SetRenderState_CullMode |
| 0x00167300 | 2 | stack 4 | ? (waits for idle, then sets 0x1D8C) |
| 0x00167450 | 3 | stack 4 | SetRenderState_FillMode |
| 0x00167C90 | 4 | stack 4 | SetRenderState_ZEnable |
| 0x00167D00 | 2 | stack 4 | SetRenderState_StencilEnable |
| 0x00167D80 | 2 | stack 4 | SetRenderState_StencilFail ? |
| 0x001688D0 | 5 | stack 16 | Present |
| 0x00168A60 | 8 | stack 24 | Clear |
| 0x00168E30 | 1 | stack 8 | SetGammaRamp (flags, ramp: 256 bytes each of red, green and blue) |
| 0x00169010 | 2 | stack 12 | GetVisibilityTestResult (index, pixel count out, time stamp out) |
| 0x00169100 | 5 | stack 4 | Reset (takes presentation parameters, then clears) |
| 0x00169420 | 2 | stack 12 | GetBackBuffer |
| 0x00169460 | 7 | stack 4 | SetViewport ? |
| 0x001695C0 | 17 | stack 8 | SetTexture |
| 0x00169720 | 1 | none | BeginVisibilityTest |
| 0x00169750 | 1 | stack 4 | EndVisibilityTest (index) |
| 0x00169A00 | 11 | stack 12 | DrawVertices |
| 0x00169AA0 | 7 | stack 12 | DrawIndexedVertices |
| 0x00169D10 | 42 | stack 20 | SetVertexData4f (one vertex attribute, 4 floats) |
| 0x0016A290 | 46 | stack 16 | CreateVertexShader |
| 0x0016A3D0 | 18 | stack 12 | SetStreamSource (stream, vertex buffer, vertex size; kept at 0x001748F8, 12 bytes a stream) |
| 0x0016A530 | 6 | stack 4 | SetShaderConstantMode ? |
| 0x0016A770 | 20 | stack 4 | SetVertexShader |
| 0x0016A850 | 7 | stack 12 | SetVertexShaderConstant |
| 0x0016A8F0 | 6 | stack 12 | SetVertexShaderInput (shader, stream count, streams) |
| 0x0016AB40 | 46 | stack 8 | CreatePixelShader |
| 0x0016AB90 | 20 | stack 4 | SetPixelShader |
| 0x0016ADA0 | 2 | none | (empty function) |
| 0x0016AF20 | 1 | stack 4 | Resource Release |
| 0x0016AF70 | 11 | stack 8 | Resource Register (sets the data address) |
| 0x0016B010 | 9 | stack 20 | CreateVertexBuffer |
| 0x0016B070 | 11 | stack 20 | VertexBuffer Lock |
| 0x0016B0C0 | 1 | stack 8 | SetPushBufferSize |
| 0x0016B0E0 | 1 | stack 24 | Direct3D_CreateDevice |
| 0x0016B180 | 1 | stack 4 | ? (always returns 1) |
| 0x0016B190 | 1 | stack 20 | CreateDepthStencilSurface ? |
| 0x0016B1C0 | 1 | stack 16 | Surface_LockRect (the video player locks the back buffer and writes frames into it) |
| 0x0017770D | 2 | stack 20 | D3DX function ? |
| 0x001777A1 | 3 | stack 28 | D3DX function ? |
| 0x00177890 | 1 | stack 8 | D3DX function ? |
| 0x00178164 | 3 | stack 32 | XGRPH function (texture swizzling ?) |

## Plan

1. Finish naming every function in the table above.
2. Replace Direct3D_CreateDevice and the other start-up functions, so the game
   gets past graphics set-up. Open an SDL3 window.
3. Replace resource creation (textures, vertex and index buffers), keeping the
   resource headers in game memory where the game reads them.
4. Replace state setting and drawing, then Present, and show the first frame.

## The back buffer and videos

Most of the game draws with triangles, but its video player (the EA logo and
intro movies, `data\video\*.mpc`) decodes each frame on the CPU: it clears the
screen, gets the back buffer, locks it with `Surface_LockRect` and writes 640 x
480 X8R8G8B8 pixels straight into it, then calls Present.

ReTricky's back buffer is therefore a real surface: a header (Data, Format and
Size set as for a linear X8R8G8B8 surface with a pitch of 2,560 bytes) and 1.2
MB of contiguous memory. When the game has locked it since the last Present,
Present shows its pixels as a full-screen picture.

## Visibility tests

When a race starts, the game draws a small quad where the sun is between
BeginVisibilityTest and EndVisibilityTest, then asks GetVisibilityTestResult
how many of its pixels were drawn, to fade the sun's glare.

The original function read the count from memory the graphics chip writes
and returned "not finished yet" until it got there, and the game kept
asking, so loading Snowdream stopped the game. ReTricky replaces all three,
and the result is always ready at once.

Each test gets a serial number, and its draws are marked with it. The window
draws each marked draw a second time, before its normal drawing, into a
picture of its own (`visibility.frag.hlsl` marks each pixel) against the
depth buffer as it stands, so pixels behind buildings and mountains are left
out.

It reads back the part of that picture the draw can reach and, once the GPU
has finished, counts the marked pixels and hands the count back
(`game_window::visibilityTestPixels`). The GPU draws a few frames behind the
game, so GetVisibilityTestResult answers with the newest count there is for
the same light (light_visibility.h).

- The game's index does not say which light it is: it is given anew in each
  frame. The tests are matched by where they are on the screen, as a light moves
  only a little from one frame to the next.
- While newer counts are missing, the last one stays.
- A light that was never counted is taken as hidden. When it counted as fully in
  view, the sun's rays flashed through rocks every few pictures.

Where the GPU can't count (the software drawer, or a draw whose program runs on
the processor), the answer is the quad's area on the screen: ReTricky runs the
draw's program on the processor and adds up the pixels its triangles cover inside
the viewport.
