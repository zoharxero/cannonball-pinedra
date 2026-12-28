# cannonball-pinedra — Cannonball (the OutRun engine) for Pinedra GPU (MiSTer)

Runs [Cannonball](https://github.com/djyt/cannonball), Chris White's enhanced engine for Sega's 1986 OutRun arcade game,
on a MiSTer with [Pinedra GPU](https://github.com/catallo/pinedra-gpu): the game's code runs natively on the ARM and the
GPU draws its sprites. Unofficial, independent of Pinedra, SEGA and the Cannonball authors.

> **You need your own copy of the game's ROMs** (OutRun Revision B arcade set). This repo and its releases contain no
> game data, no ROM and no music: `prepare.py` reads your zip and lays it out for the program.

## Features
- **Native, no emulated hardware:** Cannonball's libretro core runs as an ARM program on Pinedra's SDL2 (video, audio, gamepad).
- **60 fps at 1280×720**, widescreen picture (398×224, 16:9) by default. Measured on one SuperStation One: about 10–11 ms of
  core time per frame in the demo, audio without gaps.
- **Sprites on the GPU:** the core hands its sprite list to the frontend, which draws it through a cache of decoded
  textures. The core's road, tiles and text stay as Cannonball draws them (`patches/0002-…`).
- **Video thread:** a second thread presents each frame at the vsync, so the game's code is not held by the display.
- **Its own entry in the MiSTer menu** (`_Other/Cannonball (Pinedra)`), like the other Pinedra ports.
- **Your ROMs by CRC-32, not by name:** any `.zip` with OutRun's Revision B ROMs works — MAME's, Cannonball's own
  layout, other dumps — and `prepare.py` says which file is missing or of another revision. Optional: the Japanese
  release's ROMs.
- **Gamepad ready:** B accelerates, Y brakes, X/A gears, L view, Select coin, Start start; Select+Start leaves.
- **Cannonball's own menu** has the game's settings (video, sound, controls, engine, game modes). To set a core option
  at start, put it in `options.txt` in the data folder (`key=value` a line, see `cannonball/options.txt.example`).
- **Data kept apart from the program:** scores, `save/` and `game.log` live in the data folder, which a reinstall does not touch.

## Status
Developed and used on one SuperStation One (Pinedra SDK 1.7.0). **Verified:** the ROM layout against two different
zips; the package started from a clean data folder on the MiSTer; the build from a fresh clone and the install script on the MiSTer (ROM zip → laid out → game starts from the menu). **Not verified:**
the extra WAV music tracks on a full session; a ROM zip of another revision on the device; other MiSTer boards; Pinedra
Collection's own installer (this repo is its own installer).

## Install
> **Meant for Pinedra Collection.** The way to install it is [Pinedra Collection](https://github.com/pinedra-collection/collection)
> (proposed there; not merged yet). `install.sh` below is the manual way for a card that already has Pinedra's
> runtime: it writes into `/media/fat/pinedra` and `/media/fat/games/pinedra`, which the
> [Pinedra SDK guide](https://github.com/catallo/pinedra-gpu/blob/main/sdk/docs/08-shipping.md) says belong to the collection
> and its updates. Do not use it on a card where Pinedra Collection is installed. A standalone package with its own copy of
> the core and driver (the guide's way for a port on its own) is not made yet.
> It runs on the GL core (the default): the frontend draws through the runtime's SDL2 renderer and has no shaders of its own.

From a release package (`cannonball-pinedra-X.Y.Z.tar.gz`), on the MiSTer or with the SD card mounted on a computer:
```sh
tar xzf cannonball-pinedra-0.1.0.tar.gz && cd cannonball-pinedra-0.1.0
sh ./install.sh "OutRun (CannonBall).zip"           # on the MiSTer (sh: a USB drive has no exec bit)
sh ./install.sh "OutRun (CannonBall).zip" /Volumes/SD  # or with the SD card mounted elsewhere
```
It copies the program to `pinedra/cannonball/`, the launcher entry and the menu entry, puts your zip in the game's data
folder (`games/pinedra/cannonball/`, on the USB drive if Pinedra finds one) and lays it out. Restart the MiSTer menu
and open `_Other/Cannonball (Pinedra)`. The first layout copies only the ROMs.

## Build
```sh
SDK=/path/to/pinedra-gpu/sdk ./build.sh        # git, Docker and Pinedra GPU's SDK; the work folder inside your home
```
It clones [libretro/cannonball](https://github.com/libretro/cannonball) at the pinned commit `2e3aa8b`, applies
`patches/`, builds the core and `src/lr_pnd/` in Pinedra's container and writes `work/dist/`: the install package and
the patched Cannonball source it was built from. Reference: the performance-profile build used on the author's device
(`-fprofile-use`) is not part of this script; it is about 3 % faster.

## What is here
| Path | What |
|---|---|
| `cannonball/` | The program's package: `run.sh`, `prepare.sh`, `port/prepare.py` (ROM check by CRC-32), `port/res/` (Cannonball's tilemap patches) |
| `cores.d/`, `_Other/` | Pinedra's launcher entry and the MiSTer menu entry |
| `patches/` | The two patches to Cannonball: raw palette output, and the sprite list for the GPU |
| `src/lr_pnd/` | The frontend: loads the core, video thread, GPU sprite layer, audio, gamepad |
| `build.sh`, `install.sh` | Build the package; install it |
| `licenses/` | The texts of Cannonball's licence and GPL-2.0 |

## Credits
- **Cannonball** — Chris White and the Cannonball team ([djyt/cannonball](https://github.com/djyt/cannonball)), the
  libretro integration by [libretro/cannonball](https://github.com/libretro/cannonball). The game engine and the files in `cannonball/port/res/`.
- **OutRun** — Sega (AM2), 1986. "OutRun" is a trademark of SEGA; this project is not affiliated with SEGA.
- **[Pinedra GPU](https://github.com/catallo/pinedra-gpu)** — catallo: the GPU runtime, SDK and drivers this runs on.
- **[BennuGD_MiSTer](https://github.com/rossops/BennuGD_MiSTer)** — rossops: `lr_pnd` is based on its libretro frontend (GPL-2.0).
- **libretro** — `src/lr_pnd/libretro.h`, the RetroArch team (MIT).

## Licences
Three, one per part; see `NOTICE.md`.
- The scripts (`run.sh`, `prepare.sh`, `prepare.py`, `install.sh`, `build.sh`): 0BSD (`LICENSE`).
- `src/lr_pnd/`: GPL-2.0 (a derivative of rossops' frontend), `src/lr_pnd/COPYING`.
- Cannonball and our patches to it: **Cannonball's licence** (`licenses/Cannonball-license.txt`): free to use and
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
