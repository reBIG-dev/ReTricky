# Discord

With **Discord Rich Presence** on (Misc, in the launcher or in the game's own menu, F1), a player's
friends see on Discord that they are playing ReTricky:

| The player is | Discord shows |
|---|---|
| In a race or Time Challenge | "Race, Garibaldi", and below it "Moby, 1:23.4" with the time |
| In a showoff | "Showoff, Garibaldi", and below it "Moby, 1,245,200 points" |
| In freeride | "Freeride, Garibaldi", and the rider |
| In split screen | The same with both riders: "Moby, 1:23.4 / Zoe, 1:25.0" |
| Watching a replay | "Replay, Garibaldi", and the rider |
| In the lessons | "Trick Tutorial", and the rider |
| Choosing a character, an outfit or a board | "Character Select" |
| Anywhere else in the game | "In the menus" |
| In the launcher, with no game running | "In the launcher" |

While riding, the name above it is "ReTricky (Single Player)" or "ReTricky (Two Players)". The time
and the points follow every five seconds, because Discord takes no more changes than that.

With it goes how long the game, or the launcher, has been open, and:

- **A picture of the rider** in races, replays and lessons, in split screen the first player's.
  Elsewhere it is ReTricky's icon.
- **The icon of the course** in the corner of that picture. Its name shows with the mouse on it.
- **Two buttons**, Download ReTricky and Join our Discord. Discord shows them to everybody but the
  player.
- **The line in the list of members**: "Race, Garibaldi" while riding. Elsewhere it is the name
  ReTricky, as "In the menus" alone would not say of which game.

It is off until the player turns it on, and can be switched while playing. It needs the Discord app on
the same computer, not Discord in a web browser, and the game has to be started with the launcher.
Discord has a switch of its own, under Activity Privacy in its settings.

## How it works

1. **The game** looks once a frame at what is being played (`game/main/now_playing.cpp`). When that
   changes, it writes `user-data/now-playing.toml` on a thread of its own. With the setting off there
   is no such file.
2. **The launcher** reads that file once a second while the game runs (`launcher/game_presence.cpp`)
   and makes what Discord shows from it. While no game runs, also after a crash, it shows that the
   launcher is open, if the saved settings (`game.toml`) say so.
3. **`integrations/discord`** passes it on to the Discord app, on a thread of its own. Discord listens
   on a named pipe (`discord-ipc-0` to `9`) on Windows and on a Unix socket elsewhere. If Discord is
   not running, it is looked for again every 15 seconds.

The code is ReTricky's own, and none of it is in the game's program. ReTricky itself opens no
connection to the internet for this; the Discord app does the rest.

## The application on Discord

Discord takes the name after "Playing" from an application, made at
[discord.com/developers/applications](https://discord.com/developers/applications). Its number, the
Application ID, is in `settings/include/retricky/settings/discord_application.h`. It is not a secret.
Without a number the setting is greyed out.

The icon is `assets/branding/retricky-icon.png` on the main branch on GitHub. Discord fetches it by its
address, so moving that file takes the icon away.

The pictures of the riders and courses are not in the repository. They are on the application's page,
under Rich Presence, Art Assets, and the launcher only knows their names:

- `rider_` and the rider, such as `rider_moby`
- `track_` and the course, such as `track_aloha_ice_jam`

So they can be replaced there without a new version of ReTricky. A new rider or course also needs its
name in the lists in `launcher/game_presence.cpp`.

## Where the game keeps it

Read from the game's code (2026-12-29), at the addresses in `game/main/now_playing.cpp`:

- **The course** is a number at 0x001DEC90, in the order of the table at 0x001B6470. 9 is Big Air Dome,
  which no menu offers, and 10 is the course of the lessons.
- **The kind of event** is a number at 0x001DEC94: 1 freeride, 2 race, 3 showoff, 4 World Circuit race,
  5 World Circuit showoff, 6 the lessons, 7 time challenge. The game's own list of names (0x001B9DD0)
  also has 0, 8 and 9, which nothing seems to set. Two players have no number of their own.
- **A replay** is shown while the state of the race's replay object is from 1 to 9.
- **The rider** is a number at +0x50 in each of the riders of the race (0x001DE900).
- **The time** is the clock of the race, a float in seconds at +0x14 of what its riders share (+0x1C of
  the race object). At +0x1C there is what the race is doing: 1 shows the course, 3
  counts down to the start, 4 is the race and 5 comes after the finish. In a showoff that
  clock counts down. A rider's time at the finish is at +0x448 of the rider's object, in hundredths of
  a second, and -1 until then.
- **The points** are at +0x5710 of the rider's object.
- **The open menu** is the first in a list. The menus are at +0x730 of the game's main object, and the
  newest one at +0xBC of that. It starts with the address of its table of functions, which is
  different for each kind of menu: 0x001985D0 is the one that chooses a character.

In the menus the course and the event keep the values of the last race, so they only count while there
is a race object.
