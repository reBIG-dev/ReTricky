# Camera presets

A camera preset gives races other cameras than SSX Tricky's own. Each preset is one text file,
which you can write yourself and share.

## Using one

1. Download one on the launcher's Community page. Or put a preset's file, such as
   `my-cameras.toml`, in `mods\ui\camera`, beside `retricky.exe`.
2. It is switched on in the launcher, under **Mods**, **UI**. Any number of presets can be, and only those
   are in the list of the next step.
3. In the launcher, or in the game with F1, open **Gameplay** and choose it under
   **Camera Presets**. It counts at once, also during a race.
4. In the pause menu's options, **1P Camera** (and **2P Camera** in split screen) goes through
   the preset's cameras by name.

**SSX Tricky** is the game's own four cameras. Replays, and shots the game directs itself, keep
their own cameras.

## Making one

Start from one of the files in
[assets/camera-presets](../../assets/camera-presets): `example.toml` shows what is possible, and
`ssx-tricky.toml` has the game's own cameras. They are only to start from: ReTricky does not come
with presets, so the list has just **SSX Tricky** until you add one. Change the file with any text
editor, such as Notepad, and save it with a name that ends in `.toml`. To see a change, choose another preset in F1 and then
yours again.

```toml
[preset]
name = "My cameras"
author = "Your name"

[camera1]
name = "Close Cam"
start_from = "near"
distance = 120

[camera2]
name = "Sky Cam"
start_from = "overhead"
angle = 70
```

- `[preset]` needs a `name`, of up to 40 letters. `author` can be left out.
- Each camera has a section of its own. Its name starts with `camera`, and each is different:
  `[camera1]`, `[camera2]` and so on. There can be as many as you like, in the order you want them.
- Each camera needs a `name`, of up to 20 letters. It is what the pause menu shows.
- Names can have the letters A to Z, numbers, spaces and simple signs.
- A line that starts with `#` is a note.

Everything else can be left out. It then stays as in the camera that `start_from` names: `"near"`,
`"medium"` (if there is no `start_from`), `"far"` or `"overhead"`.

| Setting | What it does | From | To |
|---|---|---|---|
| `distance` | How far the camera is from the rider | 30 | 5000 |
| `distance_with_boost` | Moves it further away while the rider boosts: all of this at full boost | 0 | 1000 |
| `height` | Raises the whole camera | -500 | 2000 |
| `angle` | How steeply it looks down on the rider: 0 is level, 89 almost straight above | -30 | 89 |
| `direction` | 0 is behind the rider, 180 in front, 90 and -90 the sides | -180 | 180 |
| `look_height` | How far above the rider's place it looks | -500 | 2000 |
| `tilt` | Turns the view up or down, after it has looked at the rider | -60 | 60 |
| `field_of_view` | How much is seen from the top of the picture to the bottom | 20 | 130 |
| `turn_smoothing` | How slowly it goes round when the rider turns. 1 is at once | 1 | 100 |
| `aim_smoothing` | How slowly it turns to look at the rider. 1 is at once | 1 | 100 |

Lengths are in the game's own units: its cameras are 150 (Near), 180 (Medium), 500 (Far) and 1000
(Overhead) from the rider. Angles are in degrees. The Field of View setting, under Display, still
widens or narrows every camera.

If a preset is not in the list, it is switched off under Mods, UI, or something in its file is wrong, such as a number out of range.
`logs\retricky.log` and the launcher's log say what, for example `camera2.angle should be a number
from -30 to 89`.

## Sharing one

1. Make the folders `mods\ui\camera\my-cameras`, one in the other, with a name of your own for the last.
   Put your preset's file in it: `mods\ui\camera\my-cameras\my-cameras.toml`.
2. If you like, put a picture beside it, `preview.png`. The launcher shows it on the Mods screen.
3. Zip the folder `mods`, and share the zip. It needs nothing else.

On TrickyHub, upload it as a UI mod. Players who download it on the launcher's Community page have it
under **Camera Presets** at once (docs/game/mods.md says how it is found, and which other zips work).
Others unpack it into ReTricky's folder, where `retricky.exe` is, so that the file ends up in
`mods\ui\camera\my-cameras`.

Give the folder and the file a name of their own, such as your name and the preset's: when unpacked by hand,
files with the same names as those there already would take their place. Fill in `author`, so players see whose it is in the log.

## How it works

`settings/src/camera_presets.cpp` reads the files and checks everything in them, as they can come
from anyone. `game/main/camera_presets.cpp` is the game's side. What follows was found by reading
the game's code.

The game keeps its cameras in `data/camera/commonob.cml`, each with a name and a list of numbers.
"1P Camera" is a number from 0 to 3:

| Number | Shown as | View (camera + 0x428) | The camera's name |
|---|---|---|---|
| 0 | Near Cam | 2 | `chase board` |
| 1 | Medium Cam | 4 | `chase near` |
| 2 | Far Cam | 5 | `chase far` |
| 3 | Overhead Cam | 6 | `chase over` |

Any other number shows the Medium Cam, which is why a preset can have more than four cameras.
The numbers of a camera are read by `sub_00075DE0` (where it is) and `sub_00077880` (where it looks,
and the field of view), and `sub_00078DE0` smooths the movement:

| Offset | Setting | In the game |
|---|---|---|
| 0x14 | `turn_smoothing` | The way still to go is divided by this each frame |
| 0x94 | `height` | |
| 0xCC | `distance` | |
| 0xD0 | `distance_with_boost` | Multiplied by the strength of the boost (rider + 0x160): 1, 0.6 or 0.25 by how full the boost bar is, or 0 |
| 0xDC | `direction` | Radians |
| 0x100 | `angle` | Radians, negative above the rider. The slope is added, between the limits at 0x10C and 0x110 |
| 0x130 | `look_height` | |
| 0x138 | `tilt` | Radians |
| 0x140 | `field_of_view` | Radians. The picture shows 0.875 of it from top to bottom |
| 0x144 | `aim_smoothing` | As 0x14 |

ReTricky replaces the function that finds a camera's numbers by name (`sub_00074F90`). Just before
the game places a player's camera, the preset's numbers are written over those of the view in use,
and the game's own are put back for everything else. In split screen this happens for each player in
turn, so both can use a different camera of the preset.

Choosing **SSX Tricky** puts back every number that was written over, exactly as the game loaded it
from the disc.

While the game is paused, it does not place the cameras (`sub_0007BCE0` skips them), so a change of
preset would not be seen until the race goes on. After a change, ReTricky therefore brings each
player's camera up to date itself (`showChange`), with the same method the pause menu calls after
"1P Camera" (`sub_0007ADF0`). A change also skips the glide to the new view. A number that the new
preset does not have becomes its first camera, or in SSX Tricky the Medium Cam.

Three more replaced functions go to the next camera (`sub_0007B410`), tell the pause menu which one
is in use (`sub_00078200`) and give it the name to show (`sub_000AA490`).

## The first SSX's cameras

A preset with these cameras does not come with ReTricky: it is a mod of its own. It was made from
the PlayStation 2 disc of SSX (USA, SLUS-20095). Its cameras are in
`data/camera/commonob.cm2`, and the disc also has the text file they were made from,
`commonob.cam`, which names each number. Both agree.

The records are those of SSX Tricky with one number fewer, so from 0x94 on each is 4 bytes
earlier. The names of the cameras and the views' numbers (2, 4, 5 and 6) are the same. So is what
the code does with distance, boost, angle, look height, tilt and both smoothings (at `0x160D98`,
`0x163F68` and `0x15BF40` in the first game's program).

| | Near | Medium | Far | Overhead |
|---|---|---|---|---|
| Distance | 100 (Tricky: 150) | 180 | 300 (500) | 800 (1000) |
| Further away at full boost | 40 (0) | 30 | 0 | 0 |
| Height | 0 | 35 | 0 | 0 |
| Angle, in radians | -0.45 (-0.5) | -0.5 | -0.7 | -0.85 |
| Look height | 0 | 100 | 100 | 100 |
| Tilt, in radians | 0.13 (0.27) | -0.23 (-0.16) | 0.03 | 0.15 |
| Field of view, in radians | 1.8 (1.2) | 1.65 | 1.65 | 1.65 |
| Turn smoothing | off (6) | 16 | 15 | 15 |
| Aim smoothing | 3 (4) | 5 | 5 | 25 |

What a preset cannot copy:

- The first SSX also smooths where the camera is. Each frame it goes only 1/2 (Near and Medium) or
  1/8 (Far and Overhead) of the way, and all but Near take the average of the last five frames.
  SSX Tricky's code has the same average for all four cameras in a simpler form, and no longer uses
  the other number. At speed, the first game's Far and Overhead Cams fall further behind the rider
  than the preset's.
- The Medium Cam leaves out things nearer than 30, and SSX Tricky's nearer than 15.
- The weakest boost counts for 0.22 there, and 0.25 in SSX Tricky.

Not confirmed: how much of the field of view the PlayStation 2 shows from top to bottom. This only
matters for the Near Cam, as the others have the same number as SSX Tricky's.

## A button for the next camera

**Change camera button** on the Controls tab, in the launcher or F1, chooses a button that goes to
the next camera while you ride, and from the last to the first. It works with a preset and with
SSX Tricky's own cameras, and "1P Camera" shows the same camera. Each player's button changes their
own camera. **None**, the default, leaves the game as it was.

Only buttons that a race can do without can be chosen. On a PS2 controller:

| Button | In a race |
|---|---|
| Cross | Crouch and jump |
| Square | Boost and tweak |
| L1, L2, R1, R2 | Grabs |
| D-pad and left stick | Steer, crouch, brake, spin and flip |
| Right stick | Push opponents |
| Select | Back on the course |
| Start | Pause |
| **Triangle** | **Can be chosen.** Otherwise it is held for late tricks with the left stick, or in the second set of controls for the view from the rider's eyes |
| **Circle, left stick click, right stick click** | **Can be chosen.** Otherwise they do nothing |

While Triangle changes the camera, it does nothing else. Late tricks are then on the D-pad only,
where they always are (docs/game/grabs.md), and the second set of controls has no button for the view
from the rider's eyes.

They go by their place: Triangle is Y and Circle is B on an Xbox controller. A key works too: the one that has
that button on the Controls tab. For Triangle that is R and for Circle Escape at first, and the stick clicks have none
until you choose one.

The game lists what each button does in `data/config/btnmap0.dat` and `btnmap1.dat`, the two sets of
controls. The list has a `CameraToggle`, without a button, and no code asks for it. So ReTricky looks
at the player's controller itself, at the point in each frame of a race where the game looks at the
button for the view from the rider's eyes (`sub_0002D600`, which calls the replaced `sub_000783D0`). In the
controller's object, +0xC has the buttons held now and +0x8 those held a frame earlier. Triangle
is 0x20 there, Circle 0x40, the left stick click 0x4000 and the right one 0x2000. The change itself is that of
"1P Camera" (`sub_0007B410`).

Nothing happens in menus, while the game is paused, and in replays and other shots the game directs.

## Which camera is kept

The chosen number is kept with the player's profile. If a preset does not have it, its first camera
is used.
