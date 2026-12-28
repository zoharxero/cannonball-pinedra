#!/bin/bash
# build.sh - builds Cannonball (Chris White's OutRun engine, its own SDL2 / OpenGL program) for Pinedra: the upstream source at a
# pinned commit, one patch of ours, compiled in the Pinedra SDK's container. Needs git, curl, Docker and a checkout of Pinedra
# GPU's SDK (toolchain/sdk.sh runs the build in its container: Debian bullseye, GCC for the MiSTer's ARM, glibc 2.31).
#
#     SDK=/path/to/pinedra-gpu/sdk ./build.sh [WORKDIR]      (WORKDIR must be inside your home folder: Docker shares it)
#
# Out: WORKDIR/dist/cannonball-pinedra-VERSION.tar.gz with the whole install tree, cannonball-collection-VERSION.tar.gz (the
# program alone, for Pinedra Collection) and cannonball-source-COMMIT-pinedra.tar.gz: the source the binary is built from (patched
# Cannonball and the patches: Cannonball's licence asks for the complete source of a modified build to go with it). No game data.
set -e
export COPYFILE_DISABLE=1                      # no macOS ._ files in the archives
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=${SDK:?set SDK to the Pinedra GPU SDK folder (the one with toolchain/sdk.sh)}
VER=$(cat "$HERE/VERSION")
COMMIT=27493ebf62be3498dff93ed6a45e8e2db819bae1        # djyt/cannonball, master
BOOST=boost_1_74_0                                    # its headers only (crc, property_tree): nothing of it is linked
BOOST_URL=https://archives.boost.io/release/1.74.0/source/$BOOST.tar.bz2
BOOST_SHA=83bfc1507731a0906e387fc28b7ef5417d591429e51e788417fe9ff025e116b1
W=${1:-$HERE/work}; mkdir -p "$W/cache"; W=$(cd "$W" && pwd)
rm -rf "$W/cannonball-src" "$W/patches" "$W/stage" "$W/dist" "$W/boost" "$W/obj"; mkdir -p "$W/dist" "$W/stage" "$W/obj"
echo "== Cannonball at $COMMIT"
git clone -q https://github.com/djyt/cannonball.git "$W/cannonball-src"
git -C "$W/cannonball-src" checkout -q "$COMMIT"
for p in "$HERE"/patches/*.patch; do git -C "$W/cannonball-src" apply "$p"; echo "   applied $(basename "$p")"; done
rm -rf "$W/cannonball-src/.git"
mkdir -p "$W/patches"; cp "$HERE"/patches/*.patch "$W/patches/"
tar czf "$W/dist/cannonball-source-${COMMIT:0:7}-pinedra.tar.gz" -C "$W" cannonball-src patches
echo "== Boost headers"
if [ ! -f "$W/cache/$BOOST.tar.bz2" ]; then
    curl -fL --retry 2 -m 900 -o "$W/cache/$BOOST.tar.bz2.part" "$BOOST_URL"
    mv "$W/cache/$BOOST.tar.bz2.part" "$W/cache/$BOOST.tar.bz2"
fi
echo "$BOOST_SHA  $W/cache/$BOOST.tar.bz2" | shasum -a 256 -c --quiet
tar xjf "$W/cache/$BOOST.tar.bz2" -C "$W" "$BOOST/boost" && mv "$W/$BOOST" "$W/boost"
echo "== build in the SDK container"
# every source of src/main but the Windows-only DirectX one's body (its non-Windows stubs are in the same file), the OpenGL ES
# and the software renderers: video.cpp takes the OpenGL one with WITH_OPENGL
(cd "$W" && "$SDK/toolchain/sdk.sh" bash -c '
  set -e
  cd cannonball-src
  FL="-std=gnu++14 -O2 -mcpu=cortex-a9 -mfpu=neon -mfloat-abi=hard -w -DWITH_OPENGL -I../boost -I$SDK/include -I$SDK/include/SDL2 -Isrc/main"
  for f in $(find src/main -name "*.cpp" | grep -v "rendergles\|rendersurface" | sort); do
    arm-linux-gnueabihf-g++ $FL -c $f -o ../obj/$(echo $f | tr / _).o &
    while [ $(jobs -r | wc -l) -ge 4 ]; do sleep 0.2; done
  done
  wait
  arm-linux-gnueabihf-g++ ../obj/*.o -o ../cannonball -L$SDK/lib -lSDL2 -lGL -lpthread -ldl -lm
')
[ -x "$W/cannonball" ] || { echo "the build made no program"; exit 1; }
echo "== install tree"
S=$W/stage/cannonball-pinedra-$VER
mkdir -p "$S"
cp -R "$HERE/cannonball" "$HERE/cores.d" "$HERE/_Other" "$S/"
mkdir -p "$S/cannonball/port/res"
install -m 755 "$W/cannonball" "$S/cannonball/port/cannonball"
# Cannonball's own data files, as its author ships them (not the game's)
cp "$W/cannonball-src/res/tilemap.bin" "$W/cannonball-src/res/tilepatch.bin" "$W/cannonball-src/res/config.xml" "$W/cannonball-src/res/gamecontrollerdb.txt" "$S/cannonball/port/res/"
# the licences travel with the binary, in the program-only package too (Cannonball's licence asks for its notice)
mkdir -p "$S/cannonball/port/licenses"
cp "$HERE"/licenses/*.txt "$HERE/NOTICE.md" "$S/cannonball/port/licenses/"
install -m 755 "$HERE/install.sh" "$S/install.sh"
cp -R "$HERE/licenses" "$HERE/LICENSE" "$HERE/NOTICE.md" "$HERE/README.md" "$HERE/VERSION" "$S/"
chmod +x "$S/cannonball/run.sh" "$S/cannonball/prepare.sh" "$S/cannonball/port/prepare.py"
tar czf "$W/dist/cannonball-pinedra-$VER.tar.gz" -C "$W/stage" "cannonball-pinedra-$VER"
# the program alone, its files at the top: what Pinedra Collection downloads (ports/cannonball/source.txt) and unpacks into port/
tar czf "$W/dist/cannonball-collection-$VER.tar.gz" -C "$S/cannonball/port" cannonball prepare.py res licenses
(cd "$W/dist" && shasum -a 256 *.tar.gz > SHA256SUMS && cat SHA256SUMS)
