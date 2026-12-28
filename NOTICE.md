# Notices

- **OutRun** is a game by Sega; "OutRun" is a trademark of SEGA Corporation. This repo and its releases **contain no
  game data**: no ROM, no music, no graphics. Each user must own a legal copy of the ROM set. `prepare.py` holds only each
  ROM's name, size and CRC-32 (which identify a file; they are not the file). Not affiliated with SEGA.
- **Cannonball** is by Chris White and the Cannonball team under its own licence (`licenses/Cannonball-license.txt`):
  redistribution and use are allowed, **not sold, not used in a commercial product or activity**; a modified build
  must come with the complete source (the release carries `cannonball-source-…-pinedra.tar.gz`); the notice and the
  disclaimer must be reproduced (they are in `licenses/`). `patches/` are modifications of it and follow that licence.
  `cannonball/port/res/` are Cannonball's own files (`libretro/cannonball`, `res/`).
- **`src/lr_pnd/`** is based on the libretro frontend of [rossops/BennuGD_MiSTer](https://github.com/rossops/BennuGD_MiSTer)
  (GPL-2.0): it is GPL-2.0-or-later (`src/lr_pnd/COPYING`). Its source is in this repo, and in every release package's tree it was built from.
- **`src/lr_pnd/libretro.h`** is the libretro API header, MIT-style licence, © The RetroArch team (the licence is in the file).
- **Pinedra GPU** is catallo's project (github.com/catallo/pinedra-gpu, LGPL-3.0). This is independent of it; the
  built program links nothing of it: it loads the runtime's SDL2 on the device.
- The scripts of this repo (`run.sh`, `prepare.sh`, `prepare.py`, `install.sh`, `build.sh`) are 0BSD.
