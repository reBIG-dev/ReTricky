# Drawing the game's 3D

Notes on how SSX Tricky draws in 3D through its Direct3D, and how ReTricky
will draw it with the SDL3 GPU API (decided 2026-12-16). Addresses are in the
USA `default.xbe`.

## In this document

**How the game draws**

- [What the game hands to Direct3D](#what-the-game-hands-to-direct3d)
- [Plan](#plan)
- [Drawing on the GPU](#drawing-on-the-gpu)
- [Pixel shaders (register combiners)](#pixel-shaders-register-combiners)
- [Render states](#render-states)
- [Culling](#culling)
- [Textures: mip levels and sampling](#textures-mip-levels-and-sampling)
- [Points: falling snow and other particles](#points-falling-snow-and-other-particles)
- [Clearing part of the screen](#clearing-part-of-the-screen)
- [Corners level with the camera](#corners-level-with-the-camera)

**Speed**

- [Speed](#speed)
- [Vertex programs on the GPU](#vertex-programs-on-the-gpu)
- [Each program its own shader](#each-program-its-own-shader)
- [Pixel shader registers](#pixel-shader-registers)
- [Each pixel shader its own shader](#each-pixel-shader-its-own-shader)
- [Compiling the shaders sooner](#compiling-the-shaders-sooner)
- [Less work per draw on the processor](#less-work-per-draw-on-the-processor)
- [Frames a second](#frames-a-second)
- [More than 60 frames a second](#more-than-60-frames-a-second)
- [Steady frame rate](#steady-frame-rate)
- [The graphics card's memory](#the-graphics-cards-memory)

**How the world looks**

- [Fog](#fog)
- [Weather](#weather)
- [Snow look](#snow-look)
- [Soft shadows](#soft-shadows)
- [Smooth edges (SMAA)](#smooth-edges-smaa)
- [See-through and shiny outfits](#see-through-and-shiny-outfits)
- [The glare of the sun, flares and lamps](#the-glare-of-the-sun-flares-and-lamps)
- [The game's gamma ramp](#the-games-gamma-ramp)

**The camera and the screen**

- [Draw distance](#draw-distance)
- [First person](#first-person)
- [Render scale and the window](#render-scale-and-the-window)
- [Wider screens](#wider-screens)
- [Around the title picture](#around-the-title-picture)

**Finding faults**

- [Logging the 3D draws](#logging-the-3d-draws)
- [Slow pictures in the log](#slow-pictures-in-the-log)
- [Status](#status)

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

  Other draws (the riders) use the streams set with `SetStreamSource`
  (0x0016A3D0), which keeps 12 bytes per stream at 0x001748F8: the vertex
  size, then 8 bytes on, the vertex buffer. The riders' stream 1 has a vertex
  size of 0: one record of values (their matrices among them) that every
  vertex reads.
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
   title menu).

   ReTricky reads the program, then runs it for each vertex with the constants
   the game set, giving positions, colours and texture coordinates ready to
   draw. This copies the Xbox exactly and needs no shader translation. It
   proved too slow and moved to the GPU (see Speed).
2. **Draw with the SDL3 GPU API**, with a depth buffer, one vertex layout and a
   small set of ReTricky's own shaders.
3. **Pixel shaders:** the Xbox's are register combiner settings, not programs.
   One pixel shader of ReTricky's own, driven by the combiner settings as
   uniforms, covers them.
4. Render states (blending, depth, culling, fog) from the game's deferred
   render-state table (see direct3d-replacement.md).

## Speed

Measured on a Windows PC (GTX 1080 Ti) on 2026-12-17: 12 to 14 frames a second in
the menus and 3 in the lounge and in a race. The title screen alone draws
about 850 draws and 74,000 vertices a frame, so running the programs is the
largest cost. What was done:

- **Groups of vertices.** `Program::runGroup` runs a program for up to 64
  vertices together, one instruction at a time for all of them, instead of the
  whole program for one vertex after another. Each register holds one value
  per vertex, so the sums are simple loops the compiler can turn into
  several-at-once processor instructions.

  About 8 times faster than one vertex at a time; a unit test
  (tests/unit/game/vertex_program_test.cpp) checks both give the same results
  on random programs. Programs that write constants still run one vertex at a
  time.
- **Reading vertices.** The memory a draw uses is checked once, then attributes
  and indices are read straight from it, and each vertex number is run once.
  Large draws are split between the processor's cores. Triangles with no area
  (strips use them to join pieces) are left out.
- **Textures.** A texture is checked for changes each frame with a quick hash
  of 256 small pieces of it, and in full only when that changes or once every
  60 frames, instead of hashing every byte of every texture every frame.
- **Pacing.** `Present` hands the frame over and does not wait for the
  window. The game keeps its own pace of at most 60 frames a second, the
  Xbox's rate, even on faster screens.

  If the window is still busy with an earlier frame, the new frame replaces
  the one waiting for it, so a slow window shows fewer frames but the game
  itself keeps its speed. (Waiting until the window has taken each frame
  would slow the game down whenever the window falls behind.)

  The window uses the GPU's "mailbox" presentation where available: it shows
  the newest finished frame at each screen refresh without tearing, so a
  frame that takes the GPU slightly longer than one refresh does not halve
  the frame rate as plain vsync does. The first `window` line of the log
  names the GPU and the presentation used.
- **Textures on the GPU.** When the game replaces a texture's picture (its
  contents changed), the GPU copy of the old picture is released at once
  rather than after 300 unused frames.
- **Log.** Every 10 seconds the log gives two lines. The `direct3d` line has
  the frame rate, the average time per frame spent drawing, on textures and
  waiting for the next frame's time, and how many vertex programs ran on the
  GPU and on the processor.

  The `window` line has how many frames the window showed, its time per frame
  waiting for the screen and GPU, preparing and recording, how long the
  graphics card worked on each, and per frame the batches, program draws,
  triangle corners, data uploaded and texture uploads.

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

The vertex data and vertex numbers of all of a frame's draws are kept
together, in one list each (`ProgramDrawData`), which the game's drawing code
fills directly.

gpu_drawer.cpp puts that vertex data, then every draw's instructions and
constants, into one storage buffer per frame and the triangles into one index
buffer, and draws each with a set of uniforms saying where its parts are.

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
matches a screenshot from a Windows PC.

On the VM, the game's drawing time fell from about 140 to 9 ms a frame. The
software Vulkan driver itself is far too slow to judge the GPU's side; that
needs a real GPU.

## Each program its own shader

Measured on the same Windows PC on 2026-12-17: the game itself kept up (55 to
59 frames a second), but the window showed only about 32 at character select
and in races, waiting 25 to 28 ms a frame for the GPU.

That wait grew with the number of triangle corners (about 4 ms at 27,000, 26
ms at 130,000 to 190,000), so the cost was program.vert.hlsl: for every
vertex it reads each instruction from memory, takes it apart and picks the
operation, which is slow work for a GPU.

Chosen on 2026-12-17: each vertex program gets a shader of its own
(game/main/program_shader.cpp). The program's instructions become plain HLSL
statements one after another, with the registers as ordinary variables, so
the GPU only does the sums.

The shader has the same data, uniforms and output as program.vert.hlsl and
shares its helper functions (reading attributes and constants, the longer
operations), so a draw can use either.

The shaders are compiled while the game runs
(game/main/program_shader_cache.cpp). The first time a program is drawn, its
shader is queued and a background thread compiles it; until it is ready, that
program's draws use program.vert.hlsl. Then the shader is made on the window
thread.

Pipelines for the new shaders are made at most 4 a frame, as making one can
take the driver a while; draws that would need more wait a frame on the
general shader.

The log has a line for each shader made and for the first one that fails, with
the compiler's message; the `window` line counts how many program draws used
their own shader. Setting the environment variable
`RETRICKY_NO_PROGRAM_SHADERS` keeps every program on the general shader, to
compare the two.

Linux has nothing to compile shaders with yet. Windows uses the shader compiler that is
part of Windows (`d3dcompiler_47.dll`, loaded while running, so nothing more ships
with ReTricky). It makes shader model 5.1 code, which SDL's Direct3D 12 driver
takes as "DXBC".

So that a pipeline does not mix that with the shader model 6 code of the
shaders built into ReTricky, screen.frag.hlsl is compiled the same way when
the game starts (its source is built into the program) and used for these
pipelines; if that fails, no program gets its own shader.

On a Mac, SDL's Metal driver takes shaders as text in Metal's own language, which macOS
compiles. That language is close to HLSL, so `game/main/metal_shader.cpp` changes the text
of these shaders to it. `tests/unit/game/metal_drawing_test.cpp` compares their pictures
with those of the general shaders. Metal would let its compiler assume that no number is
infinite; `cmake/ExactShaderMaths.cmake` turns that off in SDL.

On Vulkan (Linux, or Windows set to Vulkan) every program keeps program.vert.hlsl for
now; doing the same there needs a compiler for SPIR-V, or writing it directly.

Checked: 300 random programs (about a million output values, every attribute
type, odd addresses) give the same numbers through their own shaders as
through program.vert.hlsl and the processor version, apart from the sign of
zero in a reciprocal of -0 when the attribute types are mixed.

In the GPU test program (on Vulkan, with a test compiler standing in for the
Windows one) the whole path runs: the shader is compiled in the background,
the draw switches to it, and the picture is the same pixel for pixel.

A unit test (tests/unit/game/program_shader_test.cpp) checks what is written.
The Windows compiler itself could not be run here, so the first Windows log
will show whether everything compiles there.

Result on that PC (GTX 1080 Ti, 2026-12-17): every shader
compiled (1 to 6 seconds each, in the background) and in races every program
draw used its own shader, but the window still showed about 25 frames a
second, waiting 30 to 35 ms a frame for the GPU at about 200,000 corners. So
the vertex programs were not what held the GPU back.

## Pixel shader registers

The next suspect is the pixel shader, which runs for every pixel of every
triangle. screen.frag.hlsl kept the combiner registers in an array and read
and wrote it with register numbers that are only known while drawing.

A GPU cannot keep an array indexed that way in its fast registers, so it moves
it to much slower memory, and the shader also copied the whole array once per
combiner stage. The registers are now separate variables, picked with `switch`
statements.

Checked with 96 random combiner settings (one to four stages, all input
mappings, scaling, mux, dot products, two textures): the picture is the same
pixel for pixel as before.

Measured on that PC the same night, by making the window small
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

Only draws that use the alpha test get a shader that can throw pixels away
(`discard`). Such a shader makes the graphics card work out a pixel's colour
before it knows whether the pixel is hidden; the others let it skip hidden
pixels first. The ground, for one, has no alpha test.

A draw uses the written shaders once both its vertex shader and its pixel
shader are ready; until then it uses the general ones. Draws of ready-made
vertices (2D, videos) use a copy of screen.vert.hlsl compiled the same way, as
a pipeline should not mix the two kinds of shader code.

The Windows compiler now optimises lightly: the GPU driver optimises again
anyway, and the highest level took up to 6 seconds per vertex shader and 19
seconds for the general pixel shader.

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
  run time.

  A program's own shader is now written for the formats its draws use, so each
  input is read one fixed way, which is much less code for the compiler. The
  formats are part of the shader's key (only those of inputs the program
  reads), so a program drawn with two different vertex layouts gets two
  shaders.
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
times.

Measured on the Linux VM, the time was spread thinly: copying and hashing
the vertex program's commands on every draw, reading the pixel shader's 60
words one at a time, working out the render states from the settings map,
checking every texture's whole memory range even when it was already checked
that frame, and a few short-lived lists per draw. Now:

- a program's commands are compared with the copy from last time in place;
- the pixel shader's settings are compared and copied in one go;
- the render states are only worked out again after a setting changes;
- a texture already checked this frame is found before anything else is read;
- the lists a draw needs are kept between draws, and each draw's vertex data
  is set aside in one piece.

On the VM's title screen this halved the time per draw (about 24 to 12
microseconds there; a Windows PC is several times faster).

The `direct3d` log line now also gives the longest frame in each 10 seconds,
and the `window` line the slowest frame and the time spent making new
pipelines, to find the cause of the occasional short stutter. At most two new
pipelines are made per frame (it was four), as making one can take the GPU
driver several milliseconds.

The Windows log then showed the window side steady (worst frame 10 to 25 ms)
but a game frame of 50 to 300 ms every 10 to 30 seconds.

Any game frame of 50 ms or more is now logged ("Slow frame") with its
drawing and texture time, how long the game thread was without the CPU and
how much of that it waited for its turn (see
runtime/kernel/src/guest_cpu.h), and which other game thread kept it waiting
longest and in what.

The priorities the game gives its threads are logged too: thread 4 asks for
one step above normal and thread 5 for the highest, so on the Xbox both ran
before the main thread whenever they were ready.

The next Windows log had no slow frames during races, but two at the start
of about 58 ms each, 40 ms of which went on textures: decoding new textures
the first time they are used. The decoder in xbox_texture.cpp worked out
where each pixel sits in a swizzled texture bit by bit, for every pixel.

As the bits of x and y never overlap, the place of a pixel is now its
column's start plus its row's start, each worked out once. A 512x512 32-bit
texture now takes about 1 ms instead of 4 (the result is byte for byte the
same). Any texture that still takes 4 ms or more to decode is logged with
its size and format.

None did: the 40 ms after each loading screen comes from the first frame
meeting a few hundred new textures at once, each a fraction of a
millisecond. So textures are now decoded on up to four worker threads
(texture_decoder.cpp).

The game thread only copies the texture's bytes, as the game may change them
later, and hands the copy over; the window waits for a texture's pixels when
it first uploads it to the GPU. The game no longer waits for decoding at
all, and the decoding itself is spread over several cores.

On 2026-12-22 a busy race (Snowdream with snow, 32:9, everything drawn) ran at
35 frames a second on the Linux VM, held back by the processor. Then:

- a frame's vertex data and vertex numbers are written straight into one list
  each, whose memory is used again for later frames, instead of new lists for
  every draw;
- textures are found in a hash table, and the draw's caller is looked up on
  the stack once;
- points are drawn by the GPU;
- gpu_drawer.cpp does not set a pipeline or textures that are already set;
- three small helpers in the translated game code are quicker (HEADER_CHANGES
  in tools/lifter/lift.py), and so are checking a page of the game's memory
  and the count of its loops.

The same scene then reached 57 frames a second, close to the limit of 60, and
the drawing code took 6 ms a frame instead of 11.

## Frames a second

The game moves its world in steps of 1/60 of a second. A timer counts them
(0x000B26B0), and the main loop (0x000AA1A0) runs one update for each step
that has passed, then draws. So the game keeps its speed when frames are slow,
but has no more than 60 different pictures a second to show. The default limit
is 60 for that reason (`--frame-rate`, 30 to 240 or `unlimited`).

`--no-vsync` shows each frame as soon as it is ready, where the graphics
driver allows it.

## More than 60 frames a second

With a limit above 60, the window shows pictures in between two of the game's
frames. The game still draws 60 a second.

A thread of its own (BlendingThread in game_window.cpp) works out the way from
each frame to the next, and the window thread shows it while the game works on the
one after. So what is seen is about one frame (1/60 second) behind, and the time
to work it out. With a limit of 60 or less nothing is worked out in between and
nothing is delayed.

FrameBlender (game/main/frame_blender.cpp) works out what is where:

- Scenery is found in the frame before by the address of its vertices, which
  stay the same. Only the camera moves: the rows of the matrix in inputs 11 to
  14 of the vertex programs.
- Riders are drawn from new addresses every frame, and the people in the crowd
  all have the same vertices. They are found by their shape, textures and
  nearest place in the world, the nearest two first. That place comes from the
  object's matrix with the camera's taken out of it. Their vertices or bone
  matrices move.

  Someone in the crowd who was not within 100 units in the frame before has
  just come into view, and stands still while the camera moves. Without this
  rule someone new was taken for another person far away, and slid across the
  course.
- Nearest does not work for the riders' bodies: at 150 km/h a rider gets 70
  units further each frame, more than one foot is from the other, and with
  broken stats more than twice that. So the blender remembers how far each
  draw moved in the last frame (FrameBlender::Step), and looks for it where it
  would be by now.

  A draw that is new is expected to move like the nearest one that is known.
  With a fixed limit of 100 units, whole riders or parts of them would stand
  still for a frame at high speed, away from the rest of the body and the
  shadow.
- What has never moved is scenery. When a tree goes out of view and another one
  close to it comes into view, they are two trees and neither moves.
- An object whose picture changed but which stayed in its place, such as the
  screen showing a track's preview, is the same object. Without this
  rule, the screen would move with the camera on its own way at every new
  picture of the video, a rounding error away from the panels it lies on, and
  they would show through it in blocks.
- For two shapes to be the same object, each of their vertices has to move about
  as far as the whole does (150 units more or less, for a board in a fast spin).
  Otherwise pieces whose number of vertices happened to be equal were stretched
  across the picture.
- The shape a rider keeps the light from (drawn into the stencil buffer for its
  shadow) has another outline every frame, but each of its vertices is one of
  the rider's or straight below one. It moves as far as that one does. A vertex
  that belongs to none moves as far as the others do on average; standing still,
  it drew a long dark spike.
- What was not in the frame before stands still while the camera moves. If it
  takes the place of something that moved, such as the simpler shape of a rider
  further away, it moves on like that did.
- Menus and the race HUD (drawn by the game's letter and picture functions)
  stay as they are in the game's frame.
- The same two functions also draw things in the world: tracks in the snow,
  spray, and the streaks behind spinning boards. They are told apart by the
  last row of the matrix, which is the same everywhere on a flat piece. The
  view moves past these like past everything else. In a track only the newest
  end moves, because the rest lies in the snow. A streak follows its board as a
  whole, because it fades by the place in the strip.
- A puff of spray is four corners in one place, turned to face the camera.
  Riders leave dozens of them close together, so a puff is the one that was
  near and about as large in the frame before.
- The falling snow is about a hundred blocks, each 350 units wide. They all share
  a few lists of random numbers, so neither their vertices nor their order tells
  which is which. A block is the one that was less than half a block away in the
  frame before. Paired by their order, blocks took each other's places as the view
  moved on: whole clouds of large flakes flashed up on every course.
- Smoke, flames and fireworks are bursts of particles, drawn as points like the
  snow. A burst is the same one if it has the same place, speed and random numbers
  and is not younger.

  Smoke and flames never end: every frame the oldest particles go, new ones come
  in at the end and all others move up, so the list of random numbers starts a
  little further on. earlierAge in frame_blender.cpp finds how far.

  A particle's way follows from its age, so only the age moves. If the list had to
  be exactly the same, smoke and flames would stand still in the pictures in
  between, and a new burst could take the place of another near it.
- All clouds of mist on a course share one shape and are told apart by the place
  and size they are given, neither of which changes. Paired by their order,
  they took each other's places and sizes for a moment whenever one came into view
  or left it: a bank of mist flashed up, or was gone, for a single picture.
- What has no pair moves with the camera and with nothing else. It never takes
  other numbers from another draw. The puffs' program gets the camera in other
  inputs than most (kCameraInputs in frame_blender.cpp). Without
  those, each new puff would be seen from the next frame's camera and jump, which
  makes the spray look like flickering fog.
- When the camera jumps to another place, the new view is shown at once. Jumps
  are told by the camera itself: in 35,000 frames of races and replays it never
  moved more than 184 units or turned more than 18 degrees in one frame, so more
  than 400 units or 20 degrees is a jump (kFurthestCameraMove and
  kFurthestCameraTurn).

  The place of the scenery on the screen does not tell enough. It misses jumps
  to a camera that sees the same things in much the same place, or that shares
  little with the one before, as replays often have.

  For one picture the view is then half way between the two cameras, or the
  curved ice is gone: the roof over the start of Aloha Ice Jam flickers. It also
  takes a camera close to large things for a jump, and so stutters. Megaplex
  carries riders to another place at once, and the camera catches up in about 15
  frames of up to 8,000 units each; those count as jumps too.

PicturePace (picture_pace.h) says how far on the way a picture is, from when
the frames arrived. With vertical sync the pictures are timed by the screen's
refresh rate, or by the limit if that is lower.

The drawer uses the textures, triangles and settings of the first picture of a
frame again for the ones after it (GpuDrawer::prepareMoved), and counts the
game's visibility tests only in the first.

Compared with real frames: with the first and third of three frames in a row
drawn half way, the picture differs from the game's own second frame by 1 to 4
levels of brightness on average in fast races, against 16 to 24 for the third
frame itself.

The log says every 10 seconds how many draws were found ("Pictures in
between") and how many frames were shown.

## Culling

SetRenderState_CullMode (0x167170) takes 0 (draw both sides), 0x900 or 0x901
(the chip's numbers for clockwise and counter-clockwise).

Direct3D compares the value with the front face setting (0x1748A8, set by
the function at 0x1671E0, which then sets the cull mode again) to choose
between culling front or back faces, which comes to the same thing either
way: triangles whose corners go round the given way on the screen are
skipped.

The value is kept in the pipeline's render states (cullMode) and the GPU
drawer turns it into SDL's cull mode and front face. The game picks it per
material (two bits of a material flag word at 0xFAE16: 1 clockwise, 2
counter-clockwise, 0 both sides); the menus draw everything two-sided. The
software drawer, used only when no GPU is found, still draws both sides.

## Fog

Direct3D keeps its fog render states in its render state table (0x001746B0,
see direct3d-replacement.md): FOGENABLE at 0x001747F8, then FOGTABLEMODE,
FOGSTART, FOGEND and FOGDENSITY.

The fog colour (0x00174888) is set by the function at 0x00167120, which the
game never calls. Before each draw the original Direct3D turned these into
graphics chip settings (0x0016CAA0); the fog amount then comes from the fog
distance the vertex program writes (oFog.x):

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
writes).

The chip worked the exponential amounts out at each corner instead, so they
can differ a little inside large triangles. Draws with screen-space
vertices, and programs run on the processor, have no fog. The log names the
pixel shaders that use fog and the first fog settings the game makes.

## Textures: mip levels and sampling

An Xbox texture can carry mip levels: smaller copies, each half the size of
the one before, which the chip reads for ground and scenery far away so they
do not shimmer. The log's frame rate line says how many of the game's
textures have them.

The format word gives their number (bits 16 to 19); they follow the
full-size picture in memory one after another, each swizzled on its own, and
compressed levels take at least one 4 x 4 block (xbox_texture.h). ReTricky
decodes every level and uploads them all to the GPU. With only the full-size
picture, distant snow and scenery would sparkle.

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
renderer's camera set-up (0x000FFC2F; the far distance comes from the camera,
renderer +0x814).

ReTricky replaces it (replaced_PerspectiveFov) and multiplies the far
distance by the chosen draw distance: 1 (original), 2 (far) or 4 (max), from
`--draw-distance` or `display.draw_distance`. The log names the far distances
the game asks for.

A change shows from the next frame on, also in the middle of a race. The game
draws more scenery for it, but at most places on a course hills and walls
hide all of that: at the start of Garibaldi, original and max give the same
picture.

The field of view setting (`--field-of-view`, `display.field_of_view`, 75 to
150 percent) multiplies the angle the game passes in the same function, up
to about 172 degrees. The game may still leave out things it thinks are
outside its own, narrower view; the "Camera:" log line shows both angles.

## First person

The game has a view from the rider's eyes ("chase eyes", camera mode 3 in its
table of camera names at 0x001B8928), used only while a button is held:
sub_000783D0, a method of each player's race camera called every frame,
switches to it and back.

ReTricky replaces that function (replaced_EyesView); with `--first-person`
the eyes view is the usual one and holding the button shows the view from
behind. Replays and shots the game directs are left alone.

This is not finished, so the settings do not offer it: `game.camera = "first"` is
ignored until `kFirstPersonReady` in game_settings.h is set to true.

The eyes view is wide: about 70 degrees from top to bottom (1.228 radians in
the log's "Camera:" line), 86 degrees across on a 4:3 TV. The game keeps the
height of its view on wider screens, so at 32:9 it would be 136 degrees
across and look like a fisheye.

While the eyes view shows, replaced_PerspectiveFov shows no more across than
a 16:9 screen would (about 102 degrees) and less from top to bottom instead.
The field of view setting still widens or narrows it from there.

## The graphics card's memory

ReTricky shares the card's memory with every other program, and an editor or a
video recorder can fill it. Windows then moves things to the PC's memory, and
the card reads and writes them there through its connection to the PC.

On one PC (GTX 1080 Ti, connection at PCIe generation 1 with 8 lanes, 9.3 of
11 GB in use) about one full-size picture's worth was moved. The card stayed
99% busy but drew a third of its power: it waited. Pictures took 30 to 80 ms,
and under 8 ms once Windows had moved it back, two minutes later.

So on Windows:

- What is drawn into, and the buffers the card reads, get the highest
  residency priority: the last things Windows moves. SDL has no setting for
  it, so cmake/KeepPicturesOnTheCard.cmake adds it to SDL's source as it is
  unpacked.
- The game reserves the memory it cannot do without (card_memory.h,
  GpuDrawer::reserveCardMemory). A warning in the log says when less could be
  reserved.
- Every 10 seconds the log says how much of the card's and of the PC's memory
  the game uses.

### Pictures with many changes of texture

SDL's Direct3D 12 drawer lists the samplers (how a texture is read) of each
draw that has other textures than the one before. That list has 2048 places
and each draw takes four, so it is full after 512 changes. Busy races go over:
measured with the settings at their most, pictures took 1300 to 2370 places.

A large picture takes that many for each of its strips, which can fill the
list several times. A draw that is lost is then missing from one strip only,
as a block of the ground that is exactly as wide as the strip.

SDL then starts new lists in the middle of the picture, without telling the
draws that follow where their vertices are in them, so they read the wrong
data until the next change of pipeline.

A picture has only a few different groups of samplers, so
cmake/ReuseSamplers.cmake changes SDL to use the places of a group again. The
list then never fills up. If it did, everything the next draw reads would be
listed anew.

many_textures_test.cpp draws 4096 squares with 4096 changes of texture and
checks that none is missing. It needs Windows and a real graphics card:
Windows' software drawer shows all squares without the change too.

## Soft shadows

The game draws shadows with the stencil buffer: the shapes of the shadows
mark it, then one full-screen layer multiplies the picture by its alpha where
it is marked (blending GL_ZERO, GL_SRC_ALPHA with the stencil test on).

With `--soft-shadows` (`display.soft_shadows`) gpu_drawer.cpp draws such a
layer into a picture of its own instead, the shadow mask: one byte a pixel,
the factor the layer darkens it by, and 1 where there is no shadow. Then
(game/shaders/shadow_*.frag.hlsl):

1. the mask is blurred across and then down with a Gaussian curve, 0.75 to 4
   game pixels wide for `--shadow-softness` 0 to 100, into a picture of the
   game's own resolution;
2. the game's picture is multiplied by the result, only where there is shadow.

The picture itself is never copied. At a render scale of 200% on a wide
screen it is 50 MB, and copying it and drawing it again for every shadow layer
cost the graphics card more than the shadows did.

The log says "Shadow layer found" the first time one is softened. F10
switches soft shadows on and off while playing, to compare the two.

## Smooth edges (SMAA)

gpu_drawer.cpp smooths the jagged edges of everything drawn with SMAA
(third_party/smaa, MIT licence), once a frame after the game's last draw. It
runs SMAA's three steps as full-screen passes over the picture that is shown
(game/shaders/smaa_*.hlsl, all built on game/shaders/smaa.hlsli, which fits
SMAA.hlsl to SDL's texture and uniform slots):

1. edges: finds edges from the brightness of neighbouring pixels;
2. weights: works out how much of each side of an edge to blend, using
   SMAA's two lookup pictures (embedded from smaa_area.bin and
   smaa_search.bin);
3. blend: mixes each pixel with its neighbours by those weights.

The result is what the window shows. Above a render scale of 100% the steps run on the
picture after it was shrunk to the window's size, not on all its pixels: up to four times
less work, for edges that shrinking has already smoothed.

The log says "Smooth edges (SMAA) are on" when the first frame is smoothed. It costs so
little that there is no setting for it; only the benchmark (docs/game/benchmark.md) turns
it off, to measure it. The HUD is drawn into the same picture, so its letter edges are
smoothed too.

## Snow look

The Xbox's snow looks bumpy and grainy because of a normal map: a texture
that says which way each spot of the surface leans. The ground (drawn by the
call that returns to 0x000F93B4) and the models standing on it (0x000F925D)
use pixel shader 0x002E6E10, which reads:

- texture 0, the picture of the surface. The snow's own is smooth;
- texture 1, the baked light;
- texture 2, the normal map, 128 x 128, from the course's `_B.xsh` file. The
  shader compares it with the direction of the light, which each vertex
  carries as its colour, and darkens what leans away.

The shader's four stages (register combiners) work like this:

1. picture x baked light;
2. the result x (1 + the vertex's second colour), which brightens it, often
   to plain white;
3. a bluish 60% of that, (0.6, 0.6, 0.7), for places in shadow;
4. a mix of 2 and 3 by how much the normal map leans towards the light.

The PS2 game does less. Its course files hold the same snow pictures, with
their tracks and blue tints, and no normal maps. Its light maps store the
light as a dark layer to blend over the picture, which comes out as picture
x light: stage 1 and nothing else.

So `--snow-look ps2` (`display.snow_look = "ps2"`) draws those surfaces with
a copy of the pixel shader that has only its first stage (drawSnowLikeThePs2
in replaced_direct3d.cpp). The snow is smooth, a little darker, and shows
its own tracks and tints. Rock and wood drawn by the same shader change with
it. `xbox` is the default.

## Weather

When it snows during a race, the Xbox game draws thick fog and leaves out
the sky. The function at 0x000FD3E0 sets a course's fog when it loads:

    thickness = weather x the course's own value x 30 x 0.00002 + 0.00001

where weather is 1 if it snows and 0 if not, the course's own value is also
how many snowflakes there are, and the 30 is a number in the game's
memory (0x001C0A30) that only this function reads. Above 0.00002 the game
also skips the sky and fills the background with the fog's colour.

`--weather ps2` (`display.weather = "ps2"`) writes 0 over the 30
(game_cheats.cpp), so a snowy course gets the fog of a clear one and its sky
shows, as on the PS2. The snowflakes are drawn separately and still fall.
When the choice changes during a race, ReTricky calls the function again, so
the fog follows at once.

Whether it snows is a dice roll. The function that sets up a race (around
0x000ACE50) rolls for it each time: a chance of 3 in 100 on Garibaldi and of
2 and 5 in 100 on two other courses, a chance from the course's own data on
two more, and none on the rest. It never snows in split screen, nor in the
game modes it numbers 2 and 4. The result is the byte at 0x78 of the race
object. So `--weather` shows no difference in most races.

`--snowfall always` or `never` (`display.snowfall`) changes the result. The
game's next step after the roll is to set the snow's wind (0x000DE8B0);
ReTricky supplies that function itself and changes the byte there. The game
reads the byte every frame, so a choice made during a race makes it start or
stop snowing. The log
says for each course whether it snows and what the game rolled.

The loading screen has a thread of its own, so frames go by while the game
still sets up the race. "Next event" leads from one race straight to another,
often at the same address, and nothing may be changed there until the new race
is ready for it. ReTricky waits until the race object has its falling snow
(address at 0x80), which the function that sets the fog reads.

## Corners level with the camera

A vertex program divides a corner's place by w, its distance in front of the
camera, and the shader multiplies by w again to give the graphics card what it
needs (see "Vertex programs on the GPU").

A piece of ground the rider is on reaches behind the camera, so now and then
one of its corners is exactly level with the camera and its w is exactly 0. In
a race that happens every few seconds, on any course: the numbers are large,
so they are rounded in steps, and 0 is one of them.

The program does not divide by 0: like the Xbox's chip, its reciprocal is at most
1.884467e19. But multiplying by 0 afterwards would make the corner (0, 0, 0, 0). Graphics
cards draw that in the exact middle of the screen, so a long wedge of one flat colour
goes from there to the edge, for a single picture.

(Drawers without a graphics card leave the whole triangle out instead.) wToMultiplyBy in
program.vert.hlsl, and in the shaders program_shader.cpp writes, therefore multiplies by
1 / 1.884467e19 in that case, which gives the corner's place back exactly.
corner_beside_camera_test.cpp draws such a piece of ground and compares it with one whose
corner is a hair's breadth further away.

## Points: falling snow and other particles

The falling snow and the game's other particles (drawn by the function at
0x001001F0) are point lists: one vertex for each flake. The graphics chip
draws a point as a square facing the screen, as wide as the vertex program's
point size output says (at most 64 pixels), with texture 3 across it.

PC graphics cards have no such points, so each is drawn as two triangles.
replaced_direct3d.cpp lists their corners (addPointCorners): the vertex number
times 4, plus 1 for the right side and 2 for the bottom.

The vertex shader runs the program for the point, then moves its position to
that corner (pointCorner and movedToCorner in program.vert.hlsl, and in the
shaders written for each program). When the programs run on the processor,
addPoint does the same there.

The course's file says for each of its smokes and flames which picture its
particles have, their colour and how they are blended. Flames add light (source
alpha, one).

Aloha's smoke only darkens what is behind it (zero, one minus source alpha), so
it is black, although it is also given a light grey colour that this way of
blending ignores. The PS2 disc has the same numbers for it, and its game sets
the chip to do the same (ALPHA 0x46).

## Clearing part of the screen

In the shots that introduce a course, the game draws the scene and then paints
black bars above and below it, by clearing two small viewports. A clear covers
no more than the viewport, so once something has been drawn, a clear of a
smaller viewport fills that area with a plain picture (fillViewport in
replaced_direct3d.cpp) instead of emptying the frame, which lost the scene.

## See-through and shiny outfits

Some outfits and boards (such as the Master outfits) reflect what is around
them. The game does this with its front buffer, the picture last shown: its
code near 0x0010077A asks for it with GetBackBuffer(-1), marks it as a
texture and sets it as texture 0. On ReTricky that is the window's own back
buffer header (a linear 640 x 480 picture, read in pixels), so
currentDrawSetup in replaced_direct3d.cpp marks those stages in
DrawSettings.previousPicture instead of decoding a texture.

gpu_drawer.cpp keeps a copy of each frame's finished picture while such
draws are coming (keepPictureForNextFrame) and gives it to them, stretched
over the whole picture, as the game's screen is. The first frame of a run
reads black.

Two kinds of draw read it:

- pixel shaders 0x002E5C00 and 0x002E5AF0 add the picture times a bump
  texture (minus a half) to the material, which is the reflection;
- pixel shader 0x002E5D10 draws the picture bent through the material, which
  makes it see-through.

## Logging the 3D draws

`--log-scene-draws` logs every 3D draw (every draw of a vertex program) of one frame
every 20 seconds, and of a frame when a new screen shows, like `--log-flat-draws`: its
vertex and pixel shader, blending, depth writes, alpha and stencil tests, fog mode, the
texture of each stage (address, size, format, mip levels, address and filter modes) and
the game code addresses on the stack, and its vertex inputs (format, stream and offset
of each, and each stream's stride).

Each pixel shader's 60 setting words are logged the first time it is seen. It is for
finding which draws make the snow, the falling snow and fog, and the baked light, for
the PS2-look settings.

## Slow pictures in the log

A picture that takes longer than 20 ms to prepare, record and hand over is
logged ("Slow picture"), with how long each step took and how much was sent.
At most five are logged every 10 seconds (GpuDrawer::logIfSlow).

## Render scale and the window

The game picture is drawn as tall as it is shown in the window times the
render scale (`--render-scale`, `display.render_scale`, 75 to 200 percent),
and as many times wider than 640 x 480 (wider on wide screens), but never
smaller than 640 x 480 and never wider than 16384 pixels, the largest texture
Direct3D 12 makes.

A picture larger than it is shown is then shrunk to that size in one step
(GpuDrawer::putPartInPlace). At 200% each new pixel is the average of 2 x 2,
so fine detail becomes smooth edges instead of shimmering.

### What is sent to the graphics card

The vertices, triangles and constants of a picture in a race are about 4 MB. On
the test computer (GTX 1080 Ti) the card's time for a picture grew by about
0.7 ms with each MB sent, whatever the render scale, so sending all of it took
over half of that time. A slow connection between the
computer and the card makes this worse; that one ran at PCIe 1.0 speed with 8
lanes.

Most of it is the same in every picture. The course does not change at all,
and of a rider's vertices only some attributes do, such as the positions. So
vertex_store.cpp decides what is sent.

An object that is the same in two pictures in a row, or is drawn in eight in a
row, is copied into a part of the buffers that stays on the card, and its
draws read it there from then on. If it differs later, only the attributes
that differ are sent. The programs' constants are sent for every picture.

- What is on the card is compared byte for byte with what the game draws, so a
  picture never shows old vertices.
- An object that differs from what is kept, but has stopped changing, is
  copied anew.
- The place of an object that was not drawn for 240 pictures is used for
  others. Without room, an object is sent for every picture.
- What is kept is never forgotten all at once to make room, as up to 6 MB would then go to the
  card again within one picture.

In saved pictures of a race, 4.3 MB became about 0.6 MB, and the drawn picture
stayed exactly the same.

New textures go to the card through one buffer of 8 MB that is used again in
each picture (GpuDrawer::uploadRows). Its rows are laid out as Direct3D 12
wants them. Without this, SDL makes two buffers for each mip level of a texture.

### Large pictures

The benchmark on one PC (GTX 1080 Ti, 3840 x 1080, 9.5 of the card's 11 GB in
use by all programs) measured the same paused race at each render scale:

| Render scale | Picture | Frames a second |
|--------------|---------|-----------------|
| 100% | 3839 x 1080 | 373 |
| 125% | 4798 x 1350 | 374 |
| 150% | 5758 x 1620 | 6 |
| 175% | 6717 x 1890 | 4 |
| 200% | 7677 x 2160 | 4 |

The card was 100% busy but used a third less power, as if it was waiting for
memory, and its time grew with the number of pixels drawn into, not with what
was drawn. Why is not known: Windows did not say that the picture was outside
the card's memory.

So nothing much larger than what ran well there is drawn into any more. A
picture of more than 6.5 million pixels is drawn as upright strips of at most
about that many. The game's draws are recorded once for each strip, into the
same texture, with the viewport moved left by where the strip starts.

After each strip, its texture is shrunk into its place in the picture that is
shown. The strips overlap by 12 of the game's pixels, because soft shadows blur
across that far. A visibility test counts only the columns a strip fills, so
the sum is that of the whole picture. Draws that read the front buffer read the
picture at the size it was shown.

In case another PC's limit is lower, large_picture_check.h watches how long the
card takes. When it needs more than 30 ms for a picture, strips of half the size
are tried, and kept if that is more than twice as fast.

The log says so, and names the number of parts. It goes by the middle one of
nine pictures: a single long stop, such as while a race loads, says nothing
about the card. An average would be misled by such a stop, and twice as many
strips mean that every draw is recorded twice as often.

The percentage is for each side, so 200% already draws four times the pixels.
More is not offered, as it is too much for a wide screen: at 300% one course fell
to 8 frames a second at 3840 x 1080 on a GeForce GTX 1080 Ti. A settings file that
asks for more than 200 gets 200.

The window is a normal one unless `--borderless` or `display.window =
"borderless"` is given: then it covers the whole screen without a border at
the desktop's own resolution (SDL full screen without a display mode, so
the screen never switches modes). Alt+Enter switches between the two while
the game runs.

## Steady frame rate

The work of the graphics card grows with the number of pixels, so a render
scale that suits one course can be too much for another. With
`display.steady_frame_rate` (on by default; `--no-steady-frame-rate`) the
render scale goes down by itself when that happens (steady_frame_rate.h).

gpu_timer.cpp measures how long the card works on each picture. About twice a
second the pictures shown are judged. If they took more than 6% longer than
the frame rate limit (or the screen, if it is slower) allows, and the card was
busy for 90% of that time, the scale goes down by up to 30%, but not below
75%.

If the processor is what is late, fewer pixels would not help, and the scale
stays. It goes up again by a quarter after a pause of a second or more, when
something has loaded, or when for four seconds the card would have needed less
than 60% of the time for the larger picture.

If it then has to go down again, the next wait is four times as long, so it
does not keep going up and down. The log names each change and gives the
card's working time per picture.

## The game's gamma ramp

The Xbox applied a gamma ramp as it sent the picture to the TV: each colour
channel's brightness (0 to 255) was looked up in a table of 256. The game
sets the table with SetGammaRamp from 0x000FE4F0, as a straight line:
brightness x (1.25 x level + 0.25), clamped at 255, where the level comes
from the course being raced (0x0009E2B9) or from the game's options.

A level above 0.6 brightens the whole picture, below it darkens it. In
practice (Windows log, 2026-12-21) the game sets it once, at start-up, so
that brightness 100 shows as 87: the Xbox picture was about 13% darker than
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

While the game shows the course before a race, black bars close in above and
below the picture until 3/4 of its height is left. For every step the game
calls another method (SetDisplaySettings, 0x00103D40) with the bars' height,
the picture's height and the two numbers above, all counting down from 1 to
0.75.

The picture shrinks to fit between the bars and the smaller pixel width
squashes it: on the Xbox by a quarter, and on a wide screen more, as it
replaces ReTricky's own number.

ReTricky replaces this method too. It keeps its own pixel width, and narrows
the camera's view (from top to bottom) as much as the picture, so everything
stays the same size and the bars cover the picture. `display.cinematic_bars =
false` (`--no-cinematic-bars`) leaves the bars out.

The drawers then stretch the squeezed 3D scene back out from the middle of the
screen by game_window::sceneStretch() (pictureWidth / 640). A vertex belongs
to the 3D scene if its w is not 1: menus, the HUD and full-screen pictures are
drawn with w = 1 (orthographic matrices, or screen-space vertices with
1/w = 1) and keep their shape, 4:3 in the middle.

A corner of the scene can have a w of exactly 1 by chance, but only so close
to the camera that its depth is below 0, which tells it apart. The same rule
is in program.vert.hlsl, the shaders program_shader.cpp writes, and
screen.vert.hlsl.

Visibility tests (for the glare of the sun, flares and lamps) are part of the
3D scene: their box is stretched the same way and the pixels counted are
divided by the stretch, so the game gets counts in its own pixels.

Still to do: SDL's simple renderer (no GPU) always draws at 4:3.

The HUD is meant to get a shape of its own (4:3, 16:9, 21:9 or the whole
screen), separate from the screen's. Moving it means telling its parts apart
from the menus, which are drawn the same way.

`--log-flat-draws` logs the flat draws (w = 1) of one frame every 20 seconds,
and of a frame whose number of draw calls changed a lot from the one before (a
new screen, at most once a second, so brief screens such as the course screen
while a race loads are caught): where each is on the 640 x 480 screen, its
vertex shader and texture, and the game code addresses on the stack when it
was drawn.

On the title screen every letter of the menu text is a draw of its own through
vertex shader 002E36F1, all from the same game functions (00100E8E, 000FFD9F,
001046E9 ...).

A race log showed that the game queues all its 2D pieces and draws them later
in one go (0x00105CE0), calling one function per kind of piece: a letter
(0x00100C10), a picture (0x001009D0; menu panels are several), the glare's rays
(0x00100B60), the sun test square (0x001000E0) and the full-screen layer
(0x00104330).

So the stack tells the kind of piece, and whether the race's 2D layer
(0x000DDF30, return address 0x000DE1FA) or a menu queued it, but not which HUD
element it is. The trick tutorial's menus and HUD come from another call in
that function (return address 0x000DE218) and are treated as a race's.

Each piece (a line of text, or a picture) is drawn by one call of the letter or
picture function, which loops over a list of parts: the letter function keeps
the piece in edi and the current part in esi, the picture function the current
part in edi; each entry holds the next at +4. So at the first part ReTricky
walks the list, runs the program for all the piece's vertices and decides once
for the whole piece (replaced_direct3d.cpp, placeTwoDPart).

`--hud-aspect W:H` (or `full`) moves the race's pieces to the sides by up to
the side margin (game_window::hudMove): those in the left third of the 640
pixels to the left, those in the right third to the right.

Text across the middle, such as trick names, stays. Which pieces belong
together is only known once all of a frame's pieces are, so they are moved when
the frame is finished (placeRaceHud, with the rules in game/main/race_hud.h):

- A box at the top, such as the one with the points of a trick or the time at
  a checkpoint, is three pictures side by side, drawn in any order. They and
  the letters inside move together. The box flies from the middle to the score
  at the right, so it moves out bit by bit on the way (from x = 330 to 540).
- Other pieces along the top go by where their middle is.
- The trick tutorial shows a controller at the top left. The buttons it lights
  up move with it, though some lie past the left third.
- The speed and the time grow for a moment when they change, and "mph" then
  reaches out of the left third. A piece that starts further left than x = 120
  goes to the left even so.

A picture that covers the whole screen, such as the white flash when a rider is
put back on the course, reaches all four edges of the screen.

While the race shows a menu (pause, or the tips before a race), the game draws
the HUD first and then the menu, starting with its panel: pictures at least 200
pixels wide in the race's layer (the pause menu's dark band runs from x = 9 to
633).

The box with a trick's points can be wider than that with five digits or more,
but stays away from the sides of the screen. So once a panel has been drawn in
a frame, everything after it belongs to the menu and stays in the middle, whole
(the "Pause" tab included), while the HUD drawn before it keeps its wide places
(the rider markers on the left bar included).

The panel's pictures at its left and right edges carry on to the sides of the
screen, as the menus' panels do (below). The dark panel has two narrower
pictures as well (x = 151 to 491), above and below the band, between the curves
of the yellow lines. The game draws the three in any order. The narrow ones
never carry on, or a dark strip would show outside the lines.

Between screens the game slides its menu panels to just past the part of
the picture a TV shows, so their edges peek in at the top and bottom of a
PC screen. Pieces lying wholly within 20 game pixels of the top or bottom,
or reaching past the edge with at most 60 pixels inside, are left out
(menus start below that); `--show-screen-edge` draws them.

The menus' panels (pictures from x = 30 to 610 and, when in place, y = 22 to
458, outside the race) leave a border that a TV does not show.

They are carried on to the screen's edges, the sides of a wide screen
included: for each part of a panel picture that lies at an edge of the
panel, the area between it and the screen's edge is drawn too, showing the
picture's column (or row) 6 game pixels in from its edge (24 in the race's
menus, past the rounded ends of their bars), so the panel's bars carry on in
their own colours (drawToScreenEdges in replaced_direct3d.cpp).

A photo cannot be carried on that way: it would show as coloured streaks. Two
menus have one at the left edge of their panel, told from the panels' pictures by
its texture, which it shows whole (keepPhotosWhole in replaced_direct3d.cpp).

In the rider profile, a photo 163 wide is torn along its right edge, where a
plain panel starts. On wide screens the panel is drawn to the left of the photo
too, and the pieces of the torn edge (12 wide) once more on the photo's left
edge, as in a mirror. The bar behind the rider's rank ends with the photo.

In the trick book, the rider's portrait fades out over the 14 pixels at its left
edge, where it is cut off, and the pattern of hexagons behind it (six pictures
side by side) is repeated to the sides of the screen. Without room beside the
panel, as on a 4:3 screen, all of this stays as the game draws it.

The course screen, shown while a race or the trick tutorial loads (return address
0x00135BAD), gets the same care (widenCourseScreen). Its two rows of hexagons are
repeated to the sides. Its black frame ends at the right with slanted corners,
meant for the edge of a 4:3 screen; on wide screens they are left out and the
frame carries on level, as at the left.

The loading screen after starting ("Basic controls") is one picture, with a rider
whose arm is cut off at the right. It fades out there over 40 pixels, into its
own background as it is at its left edge. The bottom panel's shrinking (below)
does not apply to these screens: it made a piece of the frame disappear and most
of the row of riders smaller than the rest.

While the menus change from one screen to the next, the top and bottom panels
slide out and in with everything on them. How far they are out is read from the
panels' own pictures (MenuSlide in replaced_direct3d.cpp), and each piece on
them is treated as it is with the panel in its place: it is carried on to the
edges, shown larger or smaller, and left out just as it is at rest.

If these rules went by where a piece is at that moment, parts would change size
or disappear on the way. As a PC shows the whole picture, the panels slide 22
game pixels further out than the game moves them.

A TV did not show the border, so by default the menus (outside races) are
shown 480 / 436 times larger, from the middle of the screen, through the
viewport constants they are placed with (zoomFromTheMiddle): their panels
then reach the top and bottom of the screen, as they did on a TV, and only
the sides are filled in.

`--full-menus` shows them whole and fills in the border instead. On solid
panel pictures (textured, vertex alpha 255, outside races) each area reaches
2 game pixels over the picture's edge, covering the light bevel the panels
have along it.

Elsewhere the areas meet the edge exactly: many menu pictures are see
through (such as the dark shade over a menu's background, untextured, which
fills the 4:3 picture), and an area reaching over the edge darkened it
twice, showing a line down the screen there.

Beside the race's menus the bars above and below the dark band carry on only
from their yellow line inwards (from 58% of the way down the top bar, to 52%
of the way down the bottom one), leaving out the dark see-through strip
outside the line.

The title screen is left as `--full-menus` shows it: its menu lies on the
title picture, which is part of the 3D scene and not shown larger, so a larger
menu would slip off its place there (onTitleScreen in replaced_direct3d.cpp).

Shown larger like a TV, what the bottom panel of the menus holds crowds the line across it (y
= 392), which it already reached into: the list of buttons at the right (select, previous,
options: text from x = 506, button pictures ending at 591, from y = 378) and, at the left, the
description of what is picked or a rider's stats (from y = 384).

These pieces are shown at 75% (shrinkIfInBottomPanel in replaced_direct3d.cpp): the button
list (lines within x 495 to 600, y 370 to 450, at most 25 high) from the point (591, 456), the
rest (within x 40 to 495, y 380 to 452, under 250 wide, so the stat bars, up to 204 wide, but
not the panel itself, whose pictures are 290 wide) from (60, 456), so they sit under the line
and stay lined up with each other.

`--full-menus` leaves them as the game drew them. Plain (untextured) pictures may sit up to 8
pixels off the panel's edge and still reach out: the yellow course screen shown while a race
loads is drawn from plain pictures, and its dark border is a drop shadow 7 pixels right of and
below the shapes it follows (from x = 37, some to 617).

These areas are drawn from vertices worked out on the processor, in among
draws whose programs the GPU runs. SDL's Direct3D 12 drawer takes the
distance between vertices from the pipeline in use when a vertex buffer is
first used after being bound; after a program draw (which reads no vertex
buffer) that is 0, and every vertex was read as the first, so on Windows
they drew nothing.

The vertex buffer is now bound again for each such batch at its first vertex
(gpu_drawer.cpp, drawReadyMadeVertices).

## The glare of the sun, flares and lamps

The sun, every flare and every lamp have a glare. For each the game draws a
small quad where it is (0x000E08C0 for the sun, 0x000E1670 for the others),
counts the pixels that pass the depth test, and makes the glare brighter the
more it saw.

`--sun-glare off` (`display.sun_glare`) takes away only the sun's: it writes 0
to the first number of the course's glare settings (race object + 0x2C), which
says that the course's sun has none, as on a night course. Answering the tests
with 0 pixels, or making the strength below 0, put out the flares and lamps
too, and flares were then only black smoke.

The PS2 version has the same glare: the same class (cLensFXObjNode), the same
shapes, and layers with the same strengths, which each course sets. One number
differs. Both versions multiply the strengths by a value in the glare's object
that is 2.0 on the Xbox (offset 0x50D8, set at 0x000E2438) and 1.0 on the PS2
(offset 0x2FD8, set at 0x001CBD98).

So `--sun-glare ps2` writes 1.0 there, which halves the glare of flares and
lamps too, as on the PS2 (game_cheats.cpp). This comes from reading both
programs; it has not been compared with a PS2 side by side.

Both the test square and the glare's rays are flat draws (w = 1), placed
where the game worked out the sun to be on its own 640 x 480 screen.

On wide screens the 3D scene is stretched, so they must be too: otherwise the
glare shines from the wrong place, in a 4:3 box in the middle, and the test
counts the pixels somewhere else than where the sun is. They are told apart
by the return address on the stack (0x001000E0 draws the test, 0x00100B60 the
rays).

Their programs write the position just as it is in the vertices, so the
viewport constants change nothing. ReTricky moves the corners themselves, in
its copy of the vertices (stretchGlare in replaced_direct3d.cpp). The test's box
and pixel count stay in the game's own pixels.

The game's full-screen layer (a 640 x 480 quad drawn from 0x00104610), which it
uses for fades and for the white-out when looking into the sun, does use the
viewport constants. Those are widened (stretchFullScreenLayer), so it covers the
whole wide screen.

How much of a light is in view is known a few frames late; see "Visibility
tests" in direct3d-replacement.md.

## Around the title picture

The title picture is not a flat picture: it is on a pair of 3D doors in front
of the lounge, seen from slightly above, which slide apart when the game
starts. That is why its sides lean. A 4:3 screen never showed past the doors,
so on wide screens there is only black beside and above them.

game/main/title_filler.cpp fills that space with a plain colour (`display.title_artwork`,
`--title-artwork`; never at 4:3). It is worked out while the game runs, once,
on several threads, so ReTricky ships no picture.

Next to the title picture it has the average colour of the picture's own side, left
and right. Further out that turns slowly into one orange, `kPlainColour`. The
picture's edges fade into it, and its bottom fades to black like the picture's.

A vignette darkens the edges of the screen, most of all the corners. It is an oval in
the screen's shape (`vignette` in title_filler.cpp), and also covers the title picture
where that comes near an edge.

The painting takes about a second, so it starts with the game: the picture is read
straight from data/models/ssxfe.big (game/main/game_archive.cpp) instead of
waiting for the game to draw it. If it is not found there, the artwork is painted
once the title screen shows, and fades in.

A wide field of view makes the doors smaller, so more is painted around them, by
the screen's shape and `display.field_of_view` (`Layout` in title_filler.cpp).

Each door is two panels of two triangles, known by the hash of their textures.
When one is drawn, its program is also run on the processor for its corners,
and since everything on a door is in proportion before the division by w, the
artwork's corners beside the door are worked out from those.

So it belongs to the doors: it leans as they do and slides away with them. It
is drawn right after the game's full-screen shadow layer, over everything
solid, with its depth written so that the lounge's smoke stays behind it.

A picture file can replace all of this, the title picture included
(game/main/title_picture.cpp). It is drawn over the doors in the same way, at 4:3 too.
See docs/graphics/title-screen-picture.md.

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
R0 and R1), and writes the products or their sum.

The final stage gives A x B + (1 - A) x C + D for the colour and G for the
alpha; the game uses it for fog, with a vertex colour or a pass-through
texture stage carrying the fog colour and amount.
game/shaders/screen.frag.hlsl carries out these settings, which the GPU drawer
passes it as uniforms for each draw.

The title screen's lounge, for example, uses four stages: a bump map (texture
2) dotted with a light direction carried in the diffuse colour, mixed with the
base texture (texture 0) times a light map (texture 1).

A stage that a pixel shader reads with no texture set reads 0 (black), as Direct3D on PCs does (assumed
to match the Xbox chip); without a pixel shader a missing texture is white, so the draw shows its vertex
colour.

The shiny outfits' pixel shader (0x002E5C00) reads texture 0, which is not set for materials that reflect
nothing: it adds texture 0 times a bump texture (minus a half) to the colour, so reading white there took
brightness off them. When texture 0 is set, it is the game's front buffer (see "See-through and shiny
outfits").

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

The game leaves blending switched on for nearly every draw, with factors that
do nothing: one and zero for solid things, zero and one for the shapes that
only mark the stencil. Blending makes the graphics card read the picture back,
so the drawer switches it off for those (leaveOutNeedlessBlending in
gpu_drawer.cpp), and the shapes that only mark the stencil write no colour.

Culling and fog are handled (see Culling and Fog). Not handled yet: the
states the game writes straight into the deferred render state table
(0x001746B0).

## Status

2026-12-16: the programs run on the processor and the title screen's 3D is
drawn (seen on the Linux VM through the simple renderer). The GPU drawer
passes a depth and blending test with Vulkan (software driver).

2026-12-17: pixel shaders (register combiners) with four texture stages,
render states (blending, alpha test, depth and stencil), and streams set with
`SetStreamSource`.

Checked with a GPU test program (combiners, dot products, blending, stencil
and alpha test) and in the game on the Linux VM with a software Vulkan driver:
intro videos, menus and the title screen draw, and the yellow layer is gone.

Not yet compared with the real game picture by picture. Still to do: clipping
triangles that cross the camera plane (they are skipped for now), culling,
fog, and pixel shader constants set while drawing.

2026-12-17 evening: speed work (see Speed), then the vertex programs moved
to the GPU (see Vertex programs on the GPU), which also clips triangles that
cross the camera plane. Not yet measured on Windows. Still to do: culling,
fog, and pixel shader constants set while drawing.

2026-12-17 night: on Windows the window kept 32 frames a second at character
select and in races, limited by program.vert.hlsl on the GPU, so each
program now gets a shader of its own (see Each program its own shader).

Windows only for now. Measured: that did not raise the frame rate, so the
pixel shader's registers were moved out of an array (see Pixel shader
registers).

A test with a small window then showed the cost is per pixel, so each pixel
shader now gets a shader of its own too (see Each pixel shader its own
shader). Then the GPU waited about 0.2 ms a frame, so the work moved to the
processor side: shaders compile sooner and are saved (see Compiling the
shaders sooner), and each draw costs less (see Less work per draw on the
processor).
