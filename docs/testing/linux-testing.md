# Testing ReTricky on Linux

Thank you for testing. ReTricky for Linux is a test version until people with different
graphics cards have played it, so your report counts, also when everything works.

## What you need

- A 64-bit PC or a Steam Deck, with a Linux from 2022 or newer: Ubuntu 22.04, Debian 12,
  Fedora 36, SteamOS 3.5, or an up-to-date Arch.
- A graphics card with a Vulkan driver.
- Python 3.10 or newer (`python3 --version`). Most systems have it.
- A desktop that can show a window for choosing files. Most can. If yours cannot, the
  launcher asks you to install `zenity`.
- The image (.iso) of your own SSX Tricky disc: Xbox, USA.
- About 4 GB of free space.

## Installing

1. Download the Linux zip from the
   [page of version 1.0](https://github.com/reBIG-dev/ReTricky/releases/tag/v1.0).
   Unpack it into a folder of your own. On a Steam Deck, do this and the next steps
   in Desktop Mode.
2. Start `retricky-launcher`. If nothing happens, allow it to run: in the file's
   Properties, or with `chmod +x retricky-launcher retricky` in a terminal.
3. Press **Insert Disk** and choose your disc image. Copying the files and building the game
   takes a few minutes, once.
4. Press **Start Game**.

On a Steam Deck you can then add `retricky-launcher` to Steam as a non-Steam game, and
play in Gaming Mode.

## What to try

1. Does the launcher open, and is its text easy to read?
2. Does the installing finish? How long did it take?
3. Do the intro videos play, with sound?
4. Play one race to the end. Does it look right, and does it run smoothly?
5. Play one Showoff event.
6. Does your controller work? Do its buttons have the right pictures?
7. Change the window to full screen in the launcher's settings, and start the game again.
8. Press F1 in the game, change a setting, and close the menu.
9. Quit the game, start it again, and check that your progress was saved.

## Reporting

Please send:

- your Linux system and its version, and whether it uses Wayland or X11,
- your processor, graphics card and graphics driver,
- your controller,
- the number of each step above that went wrong, and what you saw,
- `logs/install.log`, `logs/launcher.log` and `logs/retricky.log`.

Never send the disc image, the `game-data` folder or `game-code.so`: they hold the game
itself.
