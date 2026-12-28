#!/bin/bash
# build.sh - builds the program for Pinedra: Cannonball's libretro core (pinned upstream commit + our two patches)
# and lr_pnd, the frontend that runs it. Needs git, Docker and a checkout of Pinedra GPU's SDK (toolchain/sdk.sh runs
# the build in its container: Debian bullseye, GCC for the MiSTer's ARM, glibc 2.31 as on the MiSTer).
#
#     SDK=/path/to/pinedra-gpu/sdk ./build.sh [WORKDIR]      (WORKDIR must be inside your home folder: Docker shares it)
#
# Out: WORKDIR/dist/cannonball-pinedra-VERSION.tar.gz with the whole install tree, cannonball-collection-VERSION.tar.gz
# (the program alone, for Pinedra Collection) and
# cannonball-source-COMMIT-pinedra.tar.gz: the patched Cannonball source the binary is built from (its licence asks
# for the complete source of a modified build to go with it). No game data is built or carried.
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=${SDK:?set SDK to the Pinedra GPU SDK folder (the one with toolchain/sdk.sh)}
VER=$(cat "$HERE/VERSION")
COMMIT=2e3aa8b7cc447e803be93b2222eacdfacd4e5ddc        # libretro/cannonball, "engine: above 60 FPS ..."
W=${1:-$HERE/work}; mkdir -p "$W"; W=$(cd "$W" && pwd)
rm -rf "$W/cannonball-src" "$W/stage" "$W/dist"; mkdir -p "$W/dist" "$W/stage"
echo "== Cannonball at $COMMIT"
git clone -q https://github.com/libretro/cannonball.git "$W/cannonball-src"
git -C "$W/cannonball-src" checkout -q "$COMMIT"
for p in "$HERE"/patches/*.patch; do git -C "$W/cannonball-src" apply "$p"; echo "   applied $(basename "$p")"; done
rm -rf "$W/cannonball-src/.git"
tar czf "$W/dist/cannonball-source-${COMMIT:0:7}-pinedra.tar.gz" -C "$W" cannonball-src
echo "== build in the SDK container"
cp "$HERE/src/lr_pnd/main.c" "$HERE/src/lr_pnd/libretro.h" "$W/"
(cd "$W" && "$SDK/toolchain/sdk.sh" sh -c '
  set -e
  FL="-mcpu=cortex-a9 -mfpu=neon -mfloat-abi=hard -fsigned-char"
  # CFLAGS by environment: on the command line it would wipe the Makefile'"'"'s own += flags
  (cd cannonball-src && CFLAGS="$FL" make -j4 platform=unix CC=arm-linux-gnueabihf-gcc CXX=arm-linux-gnueabihf-g++ > ../core-build.log 2>&1)
  arm-linux-gnueabihf-gcc -O2 $FL -I"$SDK/include" -I"$SDK/include/SDL2" -o lr_pnd main.c -ldl -lpthread -lm
')
echo "== install tree"
S=$W/stage/cannonball-pinedra-$VER
mkdir -p "$S"
cp -R "$HERE/cannonball" "$HERE/cores.d" "$HERE/_Other" "$S/"
mkdir -p "$S/cannonball/port"
install -m 755 "$W/lr_pnd" "$S/cannonball/port/lr_pnd"
install -m 644 "$W/cannonball-src/cannonball_libretro.so" "$S/cannonball/port/cannonball_libretro.so"
install -m 755 "$HERE/install.sh" "$S/install.sh"
cp -R "$HERE/licenses" "$HERE/LICENSE" "$HERE/NOTICE.md" "$HERE/README.md" "$HERE/VERSION" "$S/"
chmod +x "$S/cannonball/run.sh" "$S/cannonball/prepare.sh" "$S/cannonball/port/prepare.py"
tar czf "$W/dist/cannonball-pinedra-$VER.tar.gz" -C "$W/stage" "cannonball-pinedra-$VER"
# the program alone, its files at the top: what Pinedra Collection downloads (ports/cannonball/source.txt) and unpacks into port/
tar czf "$W/dist/cannonball-collection-$VER.tar.gz" -C "$S/cannonball/port" lr_pnd cannonball_libretro.so prepare.py res
(cd "$W/dist" && shasum -a 256 *.tar.gz > SHA256SUMS && cat SHA256SUMS)
