# Sound

SSX Tricky was built with the Xbox version of DirectSound, which plays sound on
the Xbox's audio chip. ReTricky replaces the 16 DirectSound functions the game
calls (`game/main/replaced_directsound.cpp`, listed in `tools/lifter/lift.py`)
and plays the sound through SDL3.

## How the game plays sound

The game mixes all of its sound itself: music, speech, effects and the sound of
its videos. At start-up it creates six buffers of 16-bit, 48 kHz mono samples,
each 4800 bytes long (50 ms), and gives each one speaker of a 5.1 system with
SetMixBinVolumes (0 dB on that speaker, silent on the others).

In the order it creates them they go to the centre, front right, back right,
back left, front left and low-frequency speakers. It starts all six looping and
then keeps asking the first one where it is (GetCurrentPosition, write position
only) and writes its new mix into all six just behind that point.

It also creates about 250 Xbox ADPCM buffers (format 0x0069) through
DirectSoundCreateBuffer. None of them was played in the menus or the intro.

## What ReTricky does

- SDL3 opens the default sound device for stereo floats at 48 kHz and asks for
  more sound about every 10 ms.
- Each time, every playing buffer is read straight from game memory at its own
  position, at its own sample rate, and its six speaker volumes are folded into
  left and right: front speakers to their side, centre and the low-frequency
  speaker to both, back speakers to their side a little quieter. The mix is
  turned down a little (0.7) so loud moments don't clip.
- Each buffer's position moves on by what was read. GetCurrentPosition answers
  with that position for both the play and the write position, so the game
  writes just behind what the sound device has taken.
- Without a sound device, positions move on with the clock, so the game still
  sees its sound play at the right speed.
- Buffers in another format than 16-bit PCM keep time but are not heard; the
  log says so once ("A sound in format N is not played yet").

## Testing without speakers

SDL can write its output to a file instead: set `SDL_AUDIO_DRIVER=disk` and
`SDL_DISKAUDIOFILE=<file>`, and the file gets raw stereo 32-bit floats at
48 kHz.

## Not done yet

- Xbox ADPCM decoding, if the game turns out to play such buffers.
- Real 5.1 output for surround systems.
- A volume setting in the launcher.
- Four buffer methods (0x00178E3D, 0x00178E79, 0x00178ED5, 0x00179375) are not
  named yet; the game only passes them 0 so far.
