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
  shader object (+0x28 + 16 n) is stream number, offset and format. Other
  draws (the riders) use the streams set with `SetStreamSource` (0x0016A3D0),
  which keeps 12 bytes per stream at 0x001748F8: the vertex size, then 8 bytes
  on, the vertex buffer. The riders' stream 1 has a vertex size of 0: one
  record of values (their matrices among them) that every vertex reads.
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
   coordinates ready to draw. This copies the Xbox exactly and needs no shader
   translation. It proved too slow and moved to the GPU (see Speed).
2. **Draw with the SDL3 GPU API**, with a depth buffer, one vertex layout and a
   small set of ReTricky's own shaders.
3. **Pixel shaders:** the Xbox's are register combiner settings, not programs.
   One pixel shader of ReTricky's own, driven by the combiner settings as
   uniforms, covers them.
4. Render states (blending, depth, culling, fog) from the game's deferred
   render-state table (see direct3d-replacement.md).

## Speed

Measured on the user's main PC on 2026-12-17: 12 to 14 frames a second in
the menus and 3 in the lounge and in a race. The title screen alone draws
about 850 draws and 74,000 vertices a frame, so running the programs is the
largest cost. What was done:

- **Groups of vertices.** `Program::runGroup` runs a program for up to 64
  vertices together, one instruction at a time for all of them, instead of the
  whole program for one vertex after another. Each register holds one value
  per vertex, so the sums are simple loops the compiler can turn into
  several-at-once processor instructions. About 8 times faster than one vertex
  at a time; a unit test (tests/unit/game/vertex_program_test.cpp) checks both
  give the same results on random programs. Programs that write constants
  still run one vertex at a time.
- **Reading vertices.** The memory a draw uses is checked once, then attributes
  and indices are read straight from it, and each vertex number is run once.
  Large draws are split between the processor's cores. Triangles with no area
  (strips use them to join pieces) are left out.
- **Textures.** A texture is checked for changes each frame with a quick hash
  of 256 small pieces of it, and in full only when that changes or once every
  60 frames, instead of hashing every byte of every texture every frame.
- **Pacing.** `Present` hands the frame over and does not wait for the
  window. The game keeps its own pace of at most 60 frames a second, the
  Xbox's rate, even on faster screens. If the window is still busy with an
  earlier frame, the new frame replaces the one waiting for it, so a slow
  window shows fewer frames but the game itself keeps its speed. (It used to
  wait until the window had taken each frame, which slowed the game down
  whenever the window fell behind.) The window uses the GPU's "mailbox"
  presentation where available: it shows the newest finished frame at each
  screen refresh without tearing, so a frame that takes the GPU slightly
  longer than one refresh does not halve the frame rate as plain vsync does.
  The first `window` line of the log names the GPU and the presentation used.
- **Textures on the GPU.** When the game replaces a texture's picture (its
  contents changed), the GPU copy of the old picture is released at once
  rather than after 300 unused frames.
- **Log.** Every 10 seconds the log gives two lines. The `direct3d` line has
  the frame rate, the average time per frame spent drawing, on textures and
  waiting for the next frame's time, and how many vertex programs ran on the
  GPU and on the processor. The `window` line has how many frames the window
  showed, its time per frame waiting for the screen and GPU, preparing and
  recording, and per frame the batches, program draws, triangle corners, data
  uploaded and texture uploads.

On the Linux VM (no GPU, game code built without optimisation) drawing at the
title screen went from about 300 to 140 ms a frame. That was still too slow,
so the programs now run on the GPU (next section).

## Vertex programs on the GPU

Chosen on 2026-12-17. Each 3D draw is handed to the window as a
`ProgramDraw` (game_window.h) instead of finished triangles:

- a copy of the vertex data the draw uses (each stream from its lowest to its
  highest vertex number), with where each attribute sits in it, its stride,
  its number type and component count;
- the values of attributes set with `SetVertexData4f` (the matrices);
- the program's instructions, exactly as the chip takes them (four words
  each), and the 192 constants. Both are shared between draws while they do
  not change;
- the triangles as vertex numbers (an index list).

gpu_drawer.cpp puts every draw's instructions, constants and vertex data into
one storage buffer per frame and the triangles into one index buffer, and
draws each with a set of uniforms saying where its parts are.
game/shaders/program.vert.hlsl reads the attributes from the storage buffer
(any alignment, every number type), then steps through the program one
instruction at a time, the same way vertex_program.cpp does, and multiplies
the position back by w so the GPU can clip triangles that reach behind the
camera (the processor version had to leave those out).

The processor version is still used when there is no GPU (SDL's simple
renderer), for programs that write constants (none seen yet), and when the
environment variable `RETRICKY_CPU_VERTEX_PROGRAMS` is set, which is handy for
comparing the two.

Checked: a test quad in a GPU test program (attributes of two number types,
one not on a 4-byte boundary, a constant) and the game on the Linux VM with a
software Vulkan driver: the menus look the same both ways and the lounge
matches the user's screenshot from their main PC. On the VM, the game's
drawing time fell from about 140 to 9 ms a frame. The software Vulkan driver
itself is far too slow to judge the GPU's side; that needs a real GPU.

## Each program its own shader

Measured on the user's main PC on 2026-12-17: the game itself kept up (55 to
59 frames a second), but the window showed only about 32 at character select
and in races, waiting 25 to 28 ms a frame for the GPU. That wait grew with
the number of triangle corners (about 4 ms at 27,000, 26 ms at 130,000 to
190,000), so the cost was program.vert.hlsl: for every vertex it reads each
instruction from memory, takes it apart and picks the operation, which is
slow work for a GPU.

Chosen on 2026-12-17: each vertex program gets a shader of its own
(game/main/program_shader.cpp). The program's instructions become plain HLSL
statements one after another, with the registers as ordinary variables, so
the GPU only does the sums. The shader has the same data, uniforms and output
as program.vert.hlsl and shares its helper functions (reading attributes and
constants, the longer operations), so a draw can use either.

The shaders are compiled while the game runs
(game/main/program_shader_cache.cpp). The first time a program is drawn, its
shader is queued and a background thread compiles it; until it is ready, that
program's draws use program.vert.hlsl. Then the shader is made on the window
thread. Pipelines for the new shaders are made at most 4 a frame, as making
one can take the driver a while; draws that would need more wait a frame on
the general shader. The log has a line for each shader made and for the first
one that fails, with the compiler's message; the `window` line counts how many
program draws used their own shader. Setting the environment variable
`RETRICKY_NO_PROGRAM_SHADERS` keeps every program on the general shader, to
compare the two.

Only Windows can compile shaders yet: it uses the shader compiler that is part
of Windows (`d3dcompiler_47.dll`, loaded while running, so nothing more ships
with ReTricky). It makes shader model 5.1 code, which SDL's Direct3D 12 driver
takes as "DXBC". So that a pipeline does not mix that with the shader model 6
code of the shaders built into ReTricky, screen.frag.hlsl is compiled the same
way when the game starts (its source is built into the program) and used for
these pipelines; if that fails, no program gets its own shader. On Vulkan and
Metal (Linux, macOS, or Windows set to Vulkan) every program keeps
program.vert.hlsl for now; doing the same there needs a compiler for those, or
writing SPIR-V or Metal directly.

Checked: 300 random programs (about a million output values, every attribute
type, odd addresses) give the same numbers through their own shaders as
through program.vert.hlsl and the processor version, apart from the sign of
zero in a reciprocal of -0 when the attribute types are mixed. In the GPU test
program (on Vulkan, with a test compiler standing in for the Windows one) the
whole path runs: the shader is compiled in the background, the draw switches
to it, and the picture is the same pixel for pixel. A unit test
(tests/unit/game/program_shader_test.cpp) checks what is written. The Windows
compiler itself could not be run here, so the first Windows log will show
whether everything compiles there.

Result on the user's main PC (GTX 1080 Ti, 2026-12-17): every shader
compiled (1 to 6 seconds each, in the background) and in races every program
draw used its own shader, but the window still showed about 25 frames a
second, waiting 30 to 35 ms a frame for the GPU at about 200,000 corners. So
the vertex programs were not what held the GPU back.

## Pixel shader registers

The next suspect is the pixel shader, which runs for every pixel of every
triangle. screen.frag.hlsl kept the combiner registers in an array and read
and wrote it with register numbers that are only known while drawing. A GPU
cannot keep an array indexed that way in its fast registers, so it moves it to
much slower memory, and the shader also copied the whole array once per
combiner stage. The registers are now separate variables, picked with
`switch` statements. Checked with 96 random combiner settings (one to four
stages, all input mappings, scaling, mux, dot products, two textures): the
picture is the same pixel for pixel as before.

Measured on the user's main PC the same night, by making the window small
during a race: at 640 x 480 the race kept 50 to 60 frames a second with the
GPU barely waiting, at 1280 x 960 about 30. So the cost is the work done for
each pixel.

## Each pixel shader its own shader

So each of the game's pixel shaders now gets a shader of its own as well
(game/main/combiner_shader.cpp), written and compiled the same way as the
vertex programs' (see Each program its own shader): the registers each stage
reads and writes, the input mappings, the scaling and the texture modes are
all known when the shader is written, so only the sums are left for the GPU.
The constant colours are left out of the shader (they stay uniforms), so pixel
shaders that differ only in them share one. Draws with no pixel shader set get
one too.

A draw uses the written shaders once both its vertex shader and its pixel
shader are ready; until then it uses the general ones. Draws of ready-made
vertices (2D, videos) use a copy of screen.vert.hlsl compiled the same way, as
a pipeline should not mix the two kinds of shader code. The Windows compiler
now optimises lightly: the GPU driver optimises again anyway, and the highest
level took up to 6 seconds per vertex shader and 19 seconds for the general
pixel shader.

Checked in the GPU test program (Vulkan, with a test compiler standing in for
the Windows one): 96 random combiner settings, and the earlier test scene
(blending, stencil, alpha test, dot products, the game's title-screen shader,
a vertex program), give the same picture pixel for pixel as the general
shaders. On the software GPU the random scene drew about four times faster.
Unit test: tests/unit/game/combiner_shader_test.cpp.

## Compiling the shaders sooner

With the pixel shaders done, races ran at 50 to 60 frames a second on
Windows, but a new vertex program still took 1 to 6.6 seconds to compile, and
its draws used the slower general shader until then. Three changes:

- **Fixed input formats.** The general vertex shader reads each input in
  whatever format the draw gives (floats, bytes, packed normals), choosing at
  run time. A program's own shader is now written for the formats its draws
  use, so each input is read one fixed way, which is much less code for the
  compiler. The formats are part of the shader's key (only those of inputs the
  program reads), so a program drawn with two different vertex layouts gets
  two shaders.
- **Several compiles at once.** Up to four worker threads (half the
  processor's cores, at least one) compile shaders side by side.
- **Saved shaders.** Each compiled shader is saved in
  `user-data/shader-cache`, named by a hash of the compiler version, the
  shader stage and the HLSL source, and read back the next time it is needed
  instead of being compiled again. A change to how ReTricky writes a shader
  changes its source, so old files are simply not used; the folder can be
  deleted at any time. The log says how many saved shaders were read back.

Checked in the GPU test program: the pictures with fixed formats, with saved
shaders read back, and with the general shaders are the same pixel for pixel,
and a second run compiles nothing.

## Less work per draw on the processor

In busy races the game thread spent 9 to 10 ms a frame handing about 1,000
draws to the window, enough to drop the game below 60 frames a second at
times. Measured on the Linux VM, the time was spread thinly: copying and
hashing the vertex program's commands on every draw, reading the pixel
shader's 60 words one at a time, working out the render states from the
settings map, checking every texture's whole memory range even when it was
already checked that frame, and a few short-lived lists per draw. Now:

- a program's commands are compared with the copy from last time in place;
- the pixel shader's settings are compared and copied in one go;
- the render states are only worked out again after a setting changes;
- a texture already checked this frame is found before anything else is read;
- the lists a draw needs are kept between draws, and each draw's vertex data
  is set aside in one piece.

On the VM's title screen this halved the time per draw (about 24 to 12
microseconds there; a Windows PC is several times faster). The `direct3d` log
line now also gives the longest frame in each 10 seconds, and the `window`
line the slowest frame and the time spent making new pipelines, to find the
cause of the occasional short stutter. At most two new pipelines are made per
frame (it was four), as making one can take the GPU driver several
milliseconds.

The Windows log then showed the window side steady (worst frame 10 to 25
ms) but a game frame of 50 to 300 ms every 10 to 30 seconds. Any game frame
of 50 ms or more is now logged ("Slow frame") with its drawing and texture
time, how long the game thread was without the CPU and how much of that it
waited for its turn (see runtime/kernel/src/guest_cpu.h), and which other
game thread kept it waiting longest and in what. The priorities the game
gives its threads are logged too: thread 4 asks for one step above normal
and thread 5 for the highest, so on the Xbox both ran before the main
thread whenever they were ready.

The next Windows log had no slow frames during races, but two at the start
of about 58 ms each, 40 ms of which went on textures: decoding new textures
the first time they are used. The decoder in xbox_texture.cpp worked out
where each pixel sits in a swizzled texture bit by bit, for every pixel. As
the bits of x and y never overlap, the place of a pixel is now its column's
start plus its row's start, each worked out once. A 512x512 32-bit texture
now takes about 1 ms instead of 4 (the result is byte for byte the same).
Any texture that still takes 4 ms or more to decode is logged with its size
and format.

None did: the 40 ms after each loading screen comes from the first frame
meeting a few hundred new textures at once, each a fraction of a
millisecond. So textures are now decoded on up to four worker threads
(texture_decoder.cpp). The game thread only copies the texture's bytes, as
the game may change them later, and hands the copy over; the window waits
for a texture's pixels when it first uploads it to the GPU. The game no
longer waits for decoding at all, and the decoding itself is spread over
several cores.

## Culling

SetRenderState_CullMode (0x167170) takes 0 (draw both sides), 0x900 or
0x901 (the chip's numbers for clockwise and counter-clockwise). Direct3D
compares the value with the front face setting (0x1748A8, set by the
function at 0x1671E0, which then sets the cull mode again) to choose between
culling front or back faces, which comes to the same thing either way:
triangles whose corners go round the given way on the screen are skipped.
The value is kept in the pipeline's render states (cullMode) and the GPU
drawer turns it into SDL's cull mode and front face. The game picks it per
material (two bits of a material flag word at 0xFAE16: 1 clockwise, 2
counter-clockwise, 0 both sides); the menus draw everything two-sided. The
software drawer, used only when no GPU is found, still draws both sides.

## Fog

Direct3D keeps its fog render states in its render state table (0x001746B0,
see direct3d-replacement.md): FOGENABLE at 0x001747F8, then FOGTABLEMODE,
FOGSTART, FOGEND and FOGDENSITY. The fog colour (0x00174888) is set by the
function at 0x00167120, which the game never calls. Before each draw the
original Direct3D turned these into graphics chip settings (0x0016CAA0); the
fog amount then comes from the fog distance the vertex program writes
(oFog.x):

| Table mode | Fog amount (1 = no fog, 0 = only the fog colour) |
|------------|--------------------------------------------------|
| None (0) | The distance itself: the program worked the amount out |
| Exponential (1) | e to the power of -(density x distance) |
| Exponential squared (2) | e to the power of -(density x distance) squared |
| Linear (3) | (end - distance) / (end - start); 8192 x (end - distance) if they are equal |

The chip only mixes in fog where a pixel shader reads the fog register (its
colour, with the amount as alpha), usually in the final stage. ReTricky
passes oFog to the pixel shaders, which work out the amount for each pixel
(fogAmount in screen.frag.hlsl and in the shaders combiner_shader.cpp
writes). The chip worked the exponential amounts out at each corner instead,
so they can differ a little inside large triangles. Draws with screen-space
vertices, and programs run on the processor, have no fog. The log names the
pixel shaders that use fog and the first fog settings the game makes.

## Textures: mip levels and sampling

An Xbox texture can carry mip levels: smaller copies, each half the size of
the one before, which the chip reads for ground and scenery far away so they
do not shimmer. The log's frame rate line says how many of the game's
textures have them. The format word gives their number (bits 16 to 19);
they follow the full-size picture in memory one after another, each swizzled
on its own, and compressed levels take at least one 4 x 4 block
(xbox_texture.h). ReTricky decodes every level and uploads them all to the
GPU. Before, only the full-size picture was used, so distant snow and
scenery could sparkle.

How each texture stage reads its texture comes from Direct3D's texture stage
states (table at 0x001744B0, see direct3d-replacement.md). The game sets them
once at start-up (0x001053A6 onwards) and then only the edge modes per
material (0x000FAE48):

| Stage | Filters | Mip levels |
|-------|---------|------------|
| 0 and 2 | Anisotropic (at most 1x, so in effect bilinear) | Blended between levels (trilinear) |
| 1 and 3 | The same | Not read: the full-size picture only |

Each material says whether its textures repeat past their edges or stop at
them (address mode 1 or 3, both directions). The GPU drawer makes one SDL
sampler for each combination it meets. SDL has no border colour, so
"border" reads as "clamp". With `--sharper-textures`, textures with mip levels
get 16x anisotropic filtering, so the ground stays sharp at shallow angles
further away than on the Xbox.

## Draw distance

The game sets up its camera with D3DX's D3DXMatrixPerspectiveFovLH
(0x0017770D; field of view, aspect, near and far distances), from the
renderer's camera set-up (0x000FFC2F; the far distance comes from the
camera, renderer +0x814). ReTricky replaces it (replaced_PerspectiveFov)
and multiplies the far distance by the chosen draw distance: 1 (original),
2 (far) or 4 (max), from `--draw-distance` or `display.draw_distance`. The
log names the far distances the game asks for. Whether the game also leaves
out scenery further away by its own checks is not known yet.

The field of view setting (`--field-of-view`, `display.field_of_view`, 75 to
150 percent) multiplies the angle the game passes in the same function, up
to about 172 degrees. The game may still leave out things it thinks are
outside its own, narrower view; the "Camera:" log line shows both angles.

## Render scale and the window

The game picture is drawn at a whole multiple of 640 x 480 (wider on wide
screens): the largest that is not taller than the picture is shown in the
window, times the render scale (`--render-scale`, `display.render_scale`,
100 to 400 percent), and never wider than 16384 pixels, the largest texture
Direct3D 12 makes. When the picture is at least twice as tall as it is
shown, it gets mip levels (SDL_GenerateMipmapsForGPUTexture after each
frame), each half the one before, and the level nearest the shown size is
copied to the window. Each step averages 2 x 2 pixels, so fine detail
becomes smooth edges instead of shimmering.

The window is a normal one unless `--borderless` or `display.window =
"borderless"` is given: then it covers the whole screen without a border at
the desktop's own resolution (SDL full screen without a display mode, so
the screen never switches modes). Alt+Enter switches between the two while
the game runs.

## The game's gamma ramp

The Xbox applied a gamma ramp as it sent the picture to the TV: each colour
channel's brightness (0 to 255) was looked up in a table of 256. The game
sets the table with SetGammaRamp from 0x000FE4F0, as a straight line:
brightness x (1.25 x level + 0.25), clamped at 255, where the level comes
from the course being raced (0x0009E2B9) or from the game's options. A level
above 0.6 brightens the whole picture, below it darkens it. In practice
(Windows log, 2026-12-21) the game sets it once, at start-up, so that
brightness 100 shows as 87: the Xbox picture was about 13% darker than
what is drawn.

The GPU drawer now shows the picture through the ramp (window.vert.hlsl and
window.frag.hlsl), when it copies it to the window; until the game sets a
ramp, the picture is copied as it is. Screenshots saved for testing are
taken before the ramp. The software drawer (no GPU) does not apply it. The
log shows each new ramp by what brightness 100 becomes.

## Wider screens

`--aspect W:H` (for example 16:9, 21:9 or 32:9) makes the picture wider than
the game's 640 x 480: game_window::pictureWidth() game pixels wide, with the
game's own 640 in the middle (game_window::sideMargin() on each side).

The game can already draw for a 16:9 TV. Its renderer has a display mode
(SetDisplayMode, 0x000F9EA0: normal, letterboxed or 16:9 TV) that stores how
much narrower a pixel is than on a 4:3 TV (renderer + 0x53C; 0.75 for 16:9).
Both of the game's camera setups divide the screen's shape by that number
before building the projection, so a smaller number gives a wider view
squeezed into the same 640 pixels, and the game's culling follows the view.
ReTricky replaces SetDisplayMode (replaced_functions.cpp) and sets that
number to 640 / pictureWidth, whatever mode the game asks for (it asks for
the normal one), and keeps the view's height.

The drawers then stretch the squeezed 3D scene back out from the middle of
the screen by game_window::sceneStretch() (pictureWidth / 640). A vertex
belongs to the 3D scene if its w is not 1: menus, the HUD and full-screen
pictures are drawn with w = 1 (orthographic matrices, or screen-space
vertices with 1/w = 1) and keep their shape, 4:3 in the middle. The same rule
is in program.vert.hlsl, the shaders program_shader.cpp writes, and
screen.vert.hlsl. Visibility tests (the sun's glare) are part of the 3D scene:
their box is stretched the same way and the pixels counted are divided by the
stretch, so the game gets counts in its own pixels.

Still to do: SDL's simple renderer (no GPU) always draws at 4:3.

The HUD is meant to get a shape of its own (4:3, 16:9, 21:9 or the whole
screen), separate from the screen's. Moving it means telling its parts apart
from the menus, which are drawn the same way. `--log-flat-draws` logs the flat
draws (w = 1) of one frame every 20 seconds, and of a frame whose number of
draw calls changed a lot from the one before (a new screen, at most once a
second, so brief screens such as the course screen while a race loads are
caught): where each is on the 640 x 480
screen, its vertex shader and texture, and the game code addresses on the
stack when it was drawn. On the title screen every letter of the menu text is
a draw of its own through vertex shader 002E36F1, all from the same game
functions (00100E8E, 000FFD9F, 001046E9 ...).

A race log showed that the game queues all its 2D pieces and draws them
later in one go (0x00105CE0), calling one function per kind of piece: a
letter (0x00100C10), a picture (0x001009D0; menu panels are several), the
glare's rays (0x00100B60), the sun test square (0x001000E0) and the
full-screen layer (0x00104330). So the stack tells the kind of piece, and
whether the race's 2D layer (0x000DDF30, return address 0x000DE1FA) or a
menu queued it, but not which HUD element it is.

Each piece (a line of text, or a picture) is drawn by one call of the
letter or picture function, which loops over a list of parts: the letter
function keeps the piece in edi and the current part in esi, the picture
function the current part in edi; each entry holds the next at +4. So at the
first part ReTricky walks the list, runs the program for all the piece's
vertices and decides once for the whole piece (replaced_direct3d.cpp,
placeTwoDPart). `--hud-aspect W:H` (or `full`) moves the race's pieces that
lie wholly in the left third of the 640 pixels to the left, and those wholly
in the right third to the right, by up to the side margin
(game_window::hudMove); text across the middle, such as trick names, stays.
Along the top (pieces ending above y = 120) pieces that touched or
overlapped in the last frame go together, judged by where they reach as a
whole: the boost bar is a row of pictures with its number over them, and
reaches further into the middle the more it fills (x = 323 to 461, or from
about 280), so it goes right as a whole with the score beside it.
While the race shows a menu (pause, or the tips before a race), the game
draws the HUD first and then the menu, starting with its panel: pictures
at least 200 pixels wide in the race's layer (the pause menu's dark band
runs from x = 9 to 633). So once a panel has been drawn in a frame,
everything after it belongs to the menu and stays in the middle, whole
(the "Pause" tab included), while the HUD drawn before it keeps its wide
places (the rider markers on the left bar included). The panel's pictures
at its left and right edges carry on to the sides of the screen, as the
menus' panels do (below).

Between screens the game slides its menu panels to just past the part of
the picture a TV shows, so their edges peek in at the top and bottom of a
PC screen. Pieces lying wholly within 20 game pixels of the top or bottom,
or reaching past the edge with at most 60 pixels inside, are left out
(menus start below that); `--show-screen-edge` draws them.

The menus' panels (pictures from x = 30 to 610 and, when in place, y = 22
to 458, outside the race) leave a border that a TV does not show. They are
carried on to the screen's edges, the sides of a wide screen included: for
each part of a panel picture that lies at an edge of the panel, the area
between it and the screen's edge is drawn too, showing the picture's column
(or row) 6 game pixels in from its edge (24 in the race's menus, past the
rounded ends of their bars), so the panel's bars carry on in their own
colours (drawToScreenEdges in replaced_direct3d.cpp). While a panel slides in or out it reaches the sides
only.

A TV did not show the border, so by default the menus (outside races) are
shown 480 / 436 times larger, from the middle of the screen, through the
viewport constants they are placed with (zoomFromTheMiddle): their panels
then reach the top and bottom of the screen, as they did on a TV, and only
the sides are filled in. `--full-menus` shows them whole and fills in the
border instead. On solid panel pictures (textured, vertex alpha 255,
outside races) each area reaches 2 game pixels over the picture's edge,
covering the light bevel the panels have along it. Elsewhere the areas meet
the edge exactly: many menu pictures are see through (such as the dark shade
over a menu's background, untextured, which fills the 4:3 picture), and an
area reaching over the edge darkened it twice, showing a line down the
screen there. Beside the race's menus the bars above and below the dark band
carry on only from their yellow line inwards (from 58% of the way down the
top bar, to 52% of the way down the bottom one), leaving out the dark
see-through strip outside the line.

Shown larger like a TV, what the bottom panel of the menus holds crowds
the line across it (y = 392), which it already reached into: the list of
buttons at the right (select, previous, options: text from x = 506, button
pictures ending at 591, from y = 378) and, at the left, the description of
what is picked or a rider's stats (from y = 384). These pieces are shown at
75% (shrinkIfInBottomPanel in replaced_direct3d.cpp): the button list
(lines within x 495 to 600, y 370 to 450, at most 25 high) from the point
(591, 456), the rest (within x 40 to 495, y 380 to 452, under 200 wide, so
not the panel itself) from (60, 456), so they sit under the line and stay
lined up with each other. `--full-menus` leaves them as the game drew them. Plain (untextured)
pictures may sit up to 8 pixels off the panel's edge and still reach out:
the yellow course screen shown while a race loads is drawn from plain
pictures, and its dark border is a drop shadow 7 pixels right of and below
the shapes it follows (from x = 37, some to 617).

These areas are drawn from vertices worked out on the processor, in among
draws whose programs the GPU runs. SDL's Direct3D 12 drawer takes the
distance between vertices from the pipeline in use when a vertex buffer is
first used after being bound; after a program draw (which reads no vertex
buffer) that is 0, and every vertex was read as the first, so on Windows
they drew nothing. The vertex buffer is now bound again for each such batch
at its first vertex (gpu_drawer.cpp, drawReadyMadeVertices).

## The sun's glare

The game's only visibility tests are for the sun: it draws a small quad
where the sun is, counts the pixels that pass the depth test, and makes the
glare brighter the more it saw. `--no-sun-glare` switches the glare off by
answering every test with 0 pixels (visibilityTestResult in
replaced_direct3d.cpp), as if the sun were behind a mountain.

Both the test square and the glare's rays are flat draws (w = 1), placed
where the game worked out the sun to be on its own 640 x 480 screen. On wide
screens they would stay put while the 3D scene is stretched, so the glare
shone from the wrong place and the test counted the wrong pixels (the glare
flickered at 32:9). Draws made by the two game functions that draw them
(0x001000E0 for the test, 0x00100B60 for the rays, told apart by the return
address on the stack) are stretched like the 3D scene, by widening the
viewport constants their programs use. The test's box and pixel count stay
in the game's own pixels, as before. The same is done for the game's
full-screen layer (a 640 x 480 quad drawn from 0x00104610), which it uses
for fades and for the white-out when looking into the sun: stretched, it
covers the whole wide screen instead of a 4:3 box in the middle.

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

## Pixel shaders (register combiners)

The Xbox has no pixel shader programs. A "pixel shader" is a set of settings
for the graphics chip's register combiners, as Direct3D's `D3DPIXELSHADERDEF`
holds them (60 words). A pixel shader handle is the object's address; the word
at +8 points at its definition, which follows the object.

| Words | Meaning |
|-------|---------|
| 0 to 7 | Alpha inputs of stages 0 to 7 |
| 8, 9 | Final stage inputs A to D, and E to G |
| 10 to 17, 18 to 25 | Constant colours C0 and C1 of each stage |
| 26 to 33 | Alpha outputs |
| 34 to 41 | Colour (RGB) inputs |
| 42 to 44 | Compare mode, final stage constants C0 and C1 |
| 45 to 52 | Colour outputs |
| 53 | Number of stages, and flags |
| 54 | Texture stage modes, 5 bits each |
| 55 to 59 | Dot product mapping, input texture, constant mappings |

Each stage works out A x B and C x D (or their dot products) from chosen
registers (vertex colours, textures, constants, fog, and the spare registers
R0 and R1), and writes the products or their sum. The final stage gives
A x B + (1 - A) x C + D for the colour and G for the alpha; the game uses it
for fog, with a vertex colour or a pass-through texture stage carrying the fog
colour and amount. game/shaders/screen.frag.hlsl carries out these settings,
which the GPU drawer passes it as uniforms for each draw.

The title screen's lounge, for example, uses four stages: a bump map (texture
2) dotted with a light direction carried in the diffuse colour, mixed with the
base texture (texture 0) times a light map (texture 1).

## Render states

Most render states reach ReTricky through `SetRenderState_Simple`
(0x00166FE0), which takes the graphics chip's own setting: its method number
(in the low bits of ecx, with the count of values in the top bits) and a value
in edx. The values are the chip's, which are OpenGL's numbers. Those used so
far:

| Method | Setting |
|--------|---------|
| 0x0300 | Alpha test on |
| 0x0304 | Blending on |
| 0x033C, 0x0340 | Alpha test function and reference (0 to 255) |
| 0x0344, 0x0348 | Blend factors for what is drawn, and for the picture |
| 0x034C, 0x0350 | Blend constant colour, blend equation |
| 0x0354 | Depth test function |
| 0x0358 | Colour write mask (bit 24 alpha, 16 red, 8 green, 0 blue) |
| 0x035C | Depth write on |
| 0x0360 to 0x0378 | Stencil write mask, function, reference, read mask, and the operations for fail, depth fail and pass |

Depth test on or off comes from `SetRenderState_ZEnable`, stencil test on or
off from `SetRenderState_StencilEnable`. The GPU drawer makes a pipeline for
each combination it meets. The game's shadows use the stencil: they mark the
stencil, then darken the picture where it is marked with a full-screen quad
(blend factors zero and source alpha). Without blending this quad showed as a
yellow layer over everything.

Culling and fog are handled (see Culling and Fog). Not handled yet: the
states the game writes straight into the deferred render state table
(0x001746B0).

## Status

2026-12-16: the programs run on the processor and the title screen's 3D is
drawn (seen on the Linux VM through the simple renderer). The GPU drawer
passes a depth and blending test with Vulkan (software driver).

2026-12-17: pixel shaders (register combiners) with four texture stages,
render states (blending, alpha test, depth and stencil), and streams set with
`SetStreamSource`. Checked with a GPU test program (combiners, dot products,
blending, stencil and alpha test) and in the game on the Linux VM with a
software Vulkan driver: intro videos, menus and the title screen draw, and the
yellow layer is gone. Not yet compared with the real game picture by picture.
Still to do: clipping triangles that cross the camera plane (they are skipped
for now), culling, fog, and pixel shader constants set while drawing.

2026-12-17 evening: speed work (see Speed), then the vertex programs moved
to the GPU (see Vertex programs on the GPU), which also clips triangles that
cross the camera plane. Not yet measured on Windows. Still to do: culling,
fog, and pixel shader constants set while drawing.

2026-12-17 night: on Windows the window kept 32 frames a second at
character select and in races, limited by program.vert.hlsl on the GPU, so
each program now gets a shader of its own (see Each program its own shader).
Windows only for now.
Measured: that did not raise the frame rate, so the pixel shader's registers
were moved out of an array (see Pixel shader registers).
A test with a small window then showed the cost is per pixel, so each pixel
shader now gets a shader of its own too (see Each pixel shader its own
shader).
Then the GPU waited about 0.2 ms a frame, so the work moved to the
processor side: shaders compile sooner and are saved (see Compiling the
shaders sooner), and each draw costs less (see Less work per draw on the
processor).
