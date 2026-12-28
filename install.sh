#!/bin/sh
# install.sh - installs Cannonball for Pinedra on a MiSTer (run it on the MiSTer, or on a computer with the SD card mounted).
#
#     ./install.sh [ROMs.zip] [SD-root]           SD-root defaults to /media/fat
#
# It copies the program (cannonball/ -> pinedra/cannonball/), the launcher entry (cores.d/cannonball.txt) and the menu
# entry (_Other/Cannonball (Pinedra).mgl). Nothing of OutRun is in this package: the ROM set is YOUR zip (the OutRun
# Revision B set as MAME or Cannonball name it, optionally with Cannonball's music, track1-4.wav). With a zip given,
# on the MiSTer it is copied to the game's data folder (the USB drive first, as Pinedra finds it) and laid out there;
# with the SD card on a computer it is copied to games/pinedra/cannonball/ and laid out at the first start.
set -u
HERE=$(cd "$(dirname "$0")" && pwd)
ZIP=${1:-}; SD=${2:-/media/fat}
[ -d "$SD" ] || { echo "No $SD: give the SD card's root as the second argument"; exit 2; }
[ -f "$HERE/cannonball/port/lr_pnd" ] && [ -f "$HERE/cannonball/port/cannonball_libretro.so" ] || {
  echo "The program is not in cannonball/port/: use a release package (or run build.sh first)"; exit 2; }
[ -z "$ZIP" ] || [ -f "$ZIP" ] || { echo "No such file: $ZIP"; exit 2; }
mkdir -p "$SD/pinedra/cores.d" "$SD/_Other"
rm -rf "$SD/pinedra/cannonball.new"; cp -R "$HERE/cannonball" "$SD/pinedra/cannonball.new"
rm -rf "$SD/pinedra/cannonball"; mv "$SD/pinedra/cannonball.new" "$SD/pinedra/cannonball"
chmod +x "$SD/pinedra/cannonball/run.sh" "$SD/pinedra/cannonball/prepare.sh" "$SD/pinedra/cannonball/port/lr_pnd" "$SD/pinedra/cannonball/port/prepare.py"
cp "$HERE/cores.d/cannonball.txt" "$SD/pinedra/cores.d/"
cp "$HERE/_Other/Cannonball (Pinedra).mgl" "$SD/_Other/"
echo "Program installed in $SD/pinedra/cannonball"
if [ -n "$ZIP" ]; then
  if [ "$SD" = /media/fat ] && [ -f /media/fat/pinedra/settings.sh ]; then
    PND_DIR=cannonball; export PND_DIR   # settings.sh names the data folder after PND_DIR (or the caller's folder)
    set +u; . /media/fat/pinedra/settings.sh cannonball; set -u
    D=${pnd_data:-$SD/games/pinedra/cannonball}
  else
    D=$SD/games/pinedra/cannonball
  fi
  mkdir -p "$D" && cp "$ZIP" "$D/" || { echo "Could not copy the zip to $D"; exit 1; }
  echo "ROM zip copied to $D"
  if [ "$SD" = /media/fat ] && [ -f /media/fat/pinedra/settings.sh ]; then
    (cd /media/fat/pinedra/cannonball && PND_DIR=cannonball sh ./prepare.sh) || exit 1
  else
    echo "It will be laid out the first time the game starts."
  fi
else
  echo "Now put your OutRun ROM zip (and, if you have it, the music) in games/pinedra/cannonball/ (USB drive or SD card)."
fi
echo "Restart the MiSTer menu, then open _Other/Cannonball (Pinedra)."
