# Camera presets

A camera preset gives races other cameras than SSX Tricky's own. Each preset is one text file,
which you can write yourself and share.

## Using one

1. Put the file, such as `my-cameras.toml`, in `mods\ui\camera`, beside `retricky.exe`.
2. In the launcher, or in the game with F1, open **Gameplay** and choose it under
   **Camera Presets**. It counts at once, also during a race.
3. In the pause menu's options, **1P Camera** (and **2P Camera** in split screen) goes through
   the preset's cameras by name.

**SSX Tricky** is the game's own four cameras. Replays, and shots the game directs itself, keep
their own cameras.

## Making one

Start from one of the files in
[assets/camera-presets](../../assets/camera-presets): `example.toml` shows what is possible, and
`ssx-tricky.toml` has the game's own cameras. Change it with any text editor, such as Notepad, and
save it with a name that ends in `.toml`. To see a change, choose another preset in F1 and then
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
| `distance_with_speed` | Moves it further away as the rider goes faster | 0 | 1000 |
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

If a preset is not in the list, something in its file is wrong, such as a number out of range.
`logs\retricky.log` and the launcher's log say what, for example `camera2.angle should be a number
from -30 to 89`.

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
| 0xD0 | `distance_with_speed` | Multiplied by a number of the rider's that seems to be the speed |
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

Three more replaced functions go to the next camera (`sub_0007B410`), tell the pause menu which one
is in use (`sub_00078200`) and give it the name to show (`sub_000AA490`).

The chosen number is kept with the player's profile. If a preset does not have it, its first camera
is used.
