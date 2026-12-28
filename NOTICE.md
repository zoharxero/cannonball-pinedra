# Notices

- **OutRun** is a game by Sega; "OutRun" is a trademark of SEGA Corporation. This repo and its releases **contain no
  game data**: no ROM, no music, no graphics. Each user must own a legal copy of the ROM set. `prepare.py` holds only each
  ROM's name, size and CRC-32 (which identify a file; they are not the file). Not affiliated with SEGA.
- **Cannonball** is by Chris White and the Cannonball team under its own licence (`licenses/Cannonball-license.txt`):
  redistribution and use are allowed, **not sold, not used in a commercial product or activity**; a modified build
  must come with the complete source (the release carries `cannonball-source-…-pinedra.tar.gz`); the notice and the
  disclaimer must be reproduced (they are in `licenses/`). `patches/` is a modification of it and follows that licence.
  The files of `res/` in the program package are Cannonball's own.
- **Pinedra GPU** is catallo's project (github.com/catallo/pinedra-gpu, LGPL-3.0). This is independent of it; the
  built program links nothing of it: it loads the runtime's SDL2 on the device.
- The scripts of this repo (`run.sh`, `prepare.sh`, `prepare.py`, `install.sh`, `build.sh`) are 0BSD.
- **Boost** 1.74 (Boost Software License 1.0): only its headers are used at build time; nothing of it is distributed.
