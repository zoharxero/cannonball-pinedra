# cannonball-pinedra — Cannonball (the OutRun engine) for Pinedra GPU (MiSTer)

Runs [Cannonball](https://github.com/djyt/cannonball), Chris White's enhanced engine for Sega's 1986 OutRun arcade game,
on a MiSTer with [Pinedra GPU](https://github.com/catallo/pinedra-gpu): the game's code runs natively on the ARM and the
GPU draws its sprites. Unofficial, independent of Pinedra, SEGA and the Cannonball authors.

> **You need your own copy of the game's ROMs** (OutRun Revision B arcade set). This repo and its releases contain no
> game data, no ROM and no music: `prepare.py` reads your zip and lays it out for the program.

## Features
- **Cannonball's own program, not an emulator core:** the SDL2 / OpenGL frontend of [djyt/cannonball](https://github.com/djyt/cannonball)
  compiled for the MiSTer's ARM and run on Pinedra's SDL2 (video, audio, gamepad). No libretro, no extra frontend.
- **60 fps**, in 4:3 (640×480) and in widescreen (1280×720). Measured on one SuperStation One with the SDK's `framepace`
  (20 s of the demo, at both sizes): every refresh shows a new frame, none repeated or skipped.
- **Analog controls:** left stick steers, triggers accelerate and brake; d-pad and buttons work too.
- **Its own entry in the MiSTer menu** (`_Other/Cannonball (Pinedra)`), like the other Pinedra ports.
- **Your ROMs by CRC-32, not by name:** any `.zip` with OutRun's Revision B ROMs works — MAME's, Cannonball's own
  layout, other dumps — and `prepare.py` says which file is missing or of another revision. Optional: the Japanese
  release's ROMs.
- **Insert coin from MiSTer's OSD** (F12) and the game's own button names (`osd.txt`, `buttons.txt`). Free play is a row of
  Pinedra Collection's game settings, when installed through it.
- **Cannonball's own menu** has the game's settings (video, sound, controls, engine, game modes); they are kept in
  `config.xml` in the game's data folder.
- **Leaves cleanly:** Quit to Pinedra Collection from the OSD ends the game; your high scores are kept.

## Build
```sh
SDK=/path/to/pinedra-gpu/sdk ./build.sh        # git, curl, Docker and Pinedra GPU's SDK; the work folder inside your home
```
It clones [djyt/cannonball](https://github.com/djyt/cannonball) at the pinned commit `27493eb`, applies `patches/`, fetches
Boost 1.74's headers (checked by SHA-256; nothing of Boost is linked), compiles in Pinedra's container and writes `work/dist/`:
the install package, the program-only package for Pinedra Collection, and the patched Cannonball source they were built from.

## What is here
| Path | What |
|---|---|
| `cannonball/` | The program's package: `run.sh`, `prepare.sh`, `osd.txt`, `buttons.txt`, `port/prepare.py` (ROM check by CRC-32) |
| `cores.d/`, `_Other/` | Pinedra's launcher entry and the MiSTer menu entry |
| `patches/` | Two patches to Cannonball: leave without touching OpenGL after the window is gone and Insert coin from the OSD; the D-pad steers in analog mode |
| `build.sh`, `install.sh` | Build the package; install it |
| `licenses/` | The text of Cannonball's licence |

## Credits
- **Cannonball** — Chris White and the Cannonball team ([djyt/cannonball](https://github.com/djyt/cannonball)): the game
  engine, its SDL2 / OpenGL frontend and the files in `res/`.
- **OutRun** — Sega (AM2), 1986. "OutRun" is a trademark of SEGA; this project is not affiliated with SEGA.
- **[Pinedra GPU](https://github.com/catallo/pinedra-gpu)** — catallo: the GPU runtime, SDK and drivers this runs on.

## Licences
Two, one per part; see `NOTICE.md`.
- The scripts (`run.sh`, `prepare.sh`, `prepare.py`, `install.sh`, `build.sh`): 0BSD (`LICENSE`).
- Cannonball and our two patches to it: **Cannonball's licence** (`licenses/Cannonball-license.txt`): free to use and
  redistribute, **not for sale nor for any commercial use**, a modified build needs its complete source with it.

## Extra music (optional, by hand)

Cannonball can play WAV files as extra tracks in the music select screen. They are not part of the layout and nothing here copies
them: you add them yourself. Tested here with four 44.1 kHz, 16-bit stereo recordings of 5 to 8 minutes.

1. Put the WAV files in the game's data folder, in `cannonball/` (`games/pinedra/cannonball/cannonball/` on the card or USB drive).
2. Edit `config.xml` in the data folder (the game keeps your settings there) and turn on the tracks:

   ```xml
   <custom_music>
       <track1 enabled="1"><title>MY TRACK</title><filename>../track1.wav</filename></track1>
   </custom_music>
   ```

   The file name is relative to the game's `res/` folder, hence `../`. Up to six tracks (`track1` to `track6`).
3. Set `<rate>44100</rate>` in the same file when your WAV files are 44.1 kHz. With the default `48000` Cannonball converts the
   whole file in memory, and a track of tens of megabytes does not fit the MiSTer: the game crashes at start.
4. The game halves the volume of a WAV track by design, so it sounds lower than the built-in music.

The game's own music (Magical Sound Shower, Passing Breeze, Splash Wave) needs no files: it is emulated from the ROMs.
