# Changelog

## 0.1.1 (2026-12-28)
- The window size comes from Pinedra Collection's settings (640 x 480 without); the picture follows it: widescreen off in a
  4:3 window, on in a wider one. `options.txt` still wins.
- Licences travel with the program-only package (`port/licenses/`), and the release's source tarball holds `lr_pnd` and the
  patches besides the patched Cannonball (Cannonball's licence and the GPL ask for the source with the binaries).
- `lr_pnd`'s header names its origin and licence (GPL-2.0).

## 0.1.0 (2026-12-28)
- First version: Cannonball (libretro, commit `2e3aa8b`) with two patches for Pinedra GPU, the `lr_pnd` frontend
  (video thread, GPU sprite layer with a texture cache), the ROM layout by CRC-32, install and build scripts.
