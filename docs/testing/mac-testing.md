# Testing ReTricky on a Mac

Thank you for testing. ReTricky for Mac is a test version until people with different Macs
have played it, so your report counts, also when everything works.

## What you need

- A Mac with macOS 13 (Ventura) or newer, with Apple silicon or an Intel processor.
- The image (.iso) of your own SSX Tricky disc: Xbox, USA.
- About 4 GB of free space.

## Installing

1. Download the Mac zip from the
   [page of version 1.0](https://github.com/reBIG-dev/ReTricky/releases/tag/v1.0).
   Unpack it and move ReTricky to your Applications folder. It can only update itself
   from there.
2. Open it. macOS says that it could not check ReTricky, because it is not signed with a
   paid Apple account. Close that message.
3. Open **System Settings**, **Privacy & Security**, scroll down to the line about ReTricky
   and press **Open Anyway**. This is needed once for each download.
4. Press **Insert Disk** and choose your disc image. Copying the files and building the game
   takes a few minutes, once.
5. Press **Start Game**.

Your saves, settings, mods and logs are not beside the app. In the Finder, choose **Go**,
**Go to Folder** and type `~/Library/Application Support/ReTricky`.

On most Mac keyboards, F1 (settings) and F2 (screenshot) need the **fn** key held down.

## What to try

1. Does the launcher open after **Open Anyway**, and is its text sharp?
2. Does the installing finish, without another message from macOS? How long did it take?
3. Does the game's window come to the front by itself?
4. Do the intro videos play, with sound?
5. Play one race to the end. Does it look right, and does it run smoothly?
6. Play one Showoff event.
7. Does your controller work? Do its buttons have the right pictures?
8. Change the window to full screen in the launcher's settings, and start the game again.
9. Press F1 in the game, change a setting, and close the menu.
10. Quit the game, start it again, and check that your progress was saved.

## Reporting

Please send:

- your Mac's model and chip, and its version of macOS (Apple menu, About This Mac),
- your controller,
- the number of each step above that went wrong, and what you saw,
- `install.log`, `launcher.log` and `retricky.log` from the `logs` folder.

Never send the disc image, the `game-data` folder or `game-code.dylib`: they hold the game
itself.
