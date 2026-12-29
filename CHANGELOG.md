# Changelog

## 0.2.0 (2026-12-28)
- **Cannonball's own program instead of the libretro core.** The SDL2 / OpenGL frontend of djyt/cannonball (commit `27493eb`)
  with two small patches of ours replaces the libretro core and `lr_pnd`: no GPL-2.0 frontend remains, so the package is under
  Cannonball's licence and the scripts' 0BSD only.
- Measured 60 fps at 640×480 and at 1280×720 (`framepace`, no repeated or skipped frames). The GPU sprite layer is gone:
  not needed.
- Settings (video, sound, controls) are kept in `config.xml` in the game's data folder. Free play comes from a row of
  Pinedra Collection's game settings (`freeplay_cb`, on by default). Insert coin from the OSD and the button names stay.
- The D-pad steers in a race too (the game's analog mode ignored it): with the stick at rest, left or right gives full lock at once, as the libretro core did.
- The WAV music is no longer laid out; adding it by hand is in the README. `prepare.py` copies the ROMs and Cannonball's `res/` files only.

## 0.1.2 (2026-12-28)
- Analog controls: the left stick steers and the triggers (R2, L2) are the accelerator and the brake, read as an SDL game
  controller and given to the core as `RETRO_DEVICE_ANALOG`. The d-pad and the B / Y buttons still work.
- Insert coin from MiSTer's OSD (`osd.txt`, `pnd_gl_osd_pressed`) and the game's own names for the buttons (`buttons.txt`).
- The log is written in `/tmp` and copied to the data folder when the game ends (a card mounted sync takes about 13 ms
  for a line). Frame statistics go into it only when the Frame rate row is on.

## 0.1.1 (2026-12-28)
- The window size comes from Pinedra Collection's settings (640 x 480 without); the picture follows it: widescreen off in a
  4:3 window, on in a wider one. `options.txt` still wins.
- Licences travel with the program-only package (`port/licenses/`), and the release's source tarball holds `lr_pnd` and the
  patches besides the patched Cannonball (Cannonball's licence and the GPL ask for the source with the binaries).
- `lr_pnd`'s header names its origin and licence (GPL-2.0).

## 0.1.0 (2026-12-28)
- First version: Cannonball (libretro, commit `2e3aa8b`) with two patches for Pinedra GPU, the `lr_pnd` frontend
  (video thread, GPU sprite layer with a texture cache), the ROM layout by CRC-32, install and build scripts.
