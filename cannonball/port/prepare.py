#!/usr/bin/env python3
"""prepare.py - OutRun (Cannonball) on Pinedra: checks the player's ROM set and lays it out as the program reads it.

    prepare.py DATA_DIR [RES_DIR]

DATA_DIR is the game's data folder (the player's own files: any .zip holding OutRun's ROMs, MAME's or Cannonball's,
and optionally the four music files track1.wav..track4.wav). Each ROM is found by its CRC-32, so a set with other
file names is taken too, and the one that is missing, or of another revision, is told. Out: DATA_DIR/cannonball/
(the ROMs under Cannonball's names, res/, the music) and a file `prepared` last.
Output: a first line "expect N", then N lines of progress; a line that says what is wrong is the last one, status 1.
The ROMs themselves are not in this repository: only their sizes and CRC-32, which identify them."""
import os, shutil, sys, zipfile, zlib

# Revision B, the set Cannonball asks for: name -> (CRC-32, size)
REQ = {
    "epr-10187.88": (0xa10abaa9, 32768), "epr-10327a.76": (0xe28a5baf, 65536), "epr-10328a.75": (0xd5ec5e5d, 65536),
    "epr-10329a.58": (0xda131c81, 65536), "epr-10330a.57": (0xba9ec82a, 65536), "epr-10380b.133": (0x1f6cadad, 65536),
    "epr-10381a.132": (0xbe8c412b, 65536), "epr-10382b.118": (0xc4c3fa1a, 65536), "epr-10383b.117": (0x10a2014a, 65536),
    "mpr-10371.9": (0x7cc86208, 131072), "mpr-10372.13": (0xb557078c, 131072), "mpr-10373.10": (0xb0d26ac9, 131072),
    "mpr-10374.14": (0x8051e517, 131072), "mpr-10375.11": (0x59b60bd7, 131072), "mpr-10376.15": (0xf3b8f318, 131072),
    "mpr-10377.12": (0x17a1b04a, 131072), "mpr-10378.16": (0xa1062984, 131072),
    "opr-10185.11": (0x22794426, 32768), "opr-10186.47": (0x22794426, 32768), "opr-10188.71": (0xbad30ad9, 32768),
    "opr-10189.70": (0x01366b54, 32768), "opr-10190.69": (0x7cab70e2, 32768), "opr-10191.68": (0x20a284ab, 32768),
    "opr-10192.67": (0x770f1270, 32768), "opr-10193.66": (0xbcd10dde, 32768), "opr-10230.104": (0x686f5e50, 32768),
    "opr-10231.103": (0x8908bcbf, 32768), "opr-10232.102": (0x776ba1eb, 32768), "opr-10266.101": (0x9f6f1a74, 32768),
    "opr-10267.100": (0xa85bb823, 32768), "opr-10268.99": (0x95344b04, 32768),
}
# Optional: the Japanese release's ROMs (other tracks and course order) and the fixed audio ROM
OPT = {
    "epr-10380.133": (0xe339e87a, 65536), "epr-10382.118": (0x65248dd5, 65536), "epr-10381.132": (0xbe8c412b, 65536),
    "epr-10383.117": (0xdcc586e7, 65536), "epr-10327.76": (0xda99d855, 65536), "epr-10329.58": (0xfe0fa5e2, 65536),
    "epr-10328.75": (0x3c0e9a7f, 65536), "epr-10330.57": (0x59786e99, 65536), "opr-10188.71f": (0x37598616, 32768),
}
TRACKS = ("track1.wav", "track2.wav", "track3.wav", "track4.wav")


def say(s):
    print(s, flush=True)


def fail(s):
    say(s)
    sys.exit(1)


def sources(data):
    """Every .zip of the data folder: (zip path, member name, CRC-32, size) and the music files by name."""
    roms, music = {}, {}
    for f in sorted(os.listdir(data)):
        p = os.path.join(data, f)
        if f.lower().endswith(".zip") and os.path.isfile(p):
            try:
                z = zipfile.ZipFile(p)
            except zipfile.BadZipFile:
                continue
            for i in z.infolist():
                base = i.filename.rsplit("/", 1)[-1]
                if i.is_dir() or not base:
                    continue
                if base.lower() in TRACKS:
                    music.setdefault(base.lower(), (p, i.filename))
                elif i.file_size <= 1 << 20:
                    roms.setdefault((i.CRC, i.file_size), (p, i.filename, base))
        elif f.lower() in TRACKS and os.path.isfile(p):
            music.setdefault(f.lower(), (p, None))
    return roms, music


def put(src, dst):
    """Write a member of a zip (or copy a loose file); the result is checked by its size."""
    tmp = dst + ".part"
    if src[1] is None:
        shutil.copyfile(src[0], tmp)
    else:
        with zipfile.ZipFile(src[0]) as z, z.open(src[1]) as a, open(tmp, "wb") as b:
            shutil.copyfileobj(a, b, 1 << 20)
    os.replace(tmp, dst)


def main():
    if len(sys.argv) < 2:
        fail("usage: prepare.py DATA_DIR [RES_DIR]")
    data = sys.argv[1]
    res = sys.argv[2] if len(sys.argv) > 2 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "res")
    out = os.path.join(data, "cannonball")
    say("expect 4")
    roms, music = sources(data)
    if not roms:
        fail("no ROM zip in %s: put OutRun's ROM set (a .zip) there" % data)
    say("ROM sets read: %d files" % len(roms))
    names = {}      # name found in a zip -> CRC, to say 'another revision'
    for (crc, size), (_, _, base) in roms.items():
        names[base] = crc
    missing, other = [], []
    for n, (crc, size) in REQ.items():
        if (crc, size) not in roms:
            (other if n in names else missing).append(n)
    if missing or other:
        msg = []
        if missing:
            msg.append("missing: " + " ".join(missing))
        if other:
            msg.append("another revision: " + " ".join(other))
        fail("ROM set not usable (" + "; ".join(msg) + ")")
    os.makedirs(os.path.join(out, "res"), exist_ok=True)
    for n, (crc, size) in REQ.items():
        put(roms[(crc, size)], os.path.join(out, n))
        if os.path.getsize(os.path.join(out, n)) != size:
            fail("%s was not written whole (a full card?)" % n)
    opt = 0
    for n, (crc, size) in OPT.items():
        if (crc, size) in roms:
            put(roms[(crc, size)], os.path.join(out, n)); opt += 1
    say("ROMs: %d of %d written, %d optional" % (len(REQ), len(REQ), opt))
    for f in ("tilemap.bin", "tilepatch.bin", "config.xml"):
        if not os.path.isfile(os.path.join(res, f)):
            fail("%s is not in the program's res/ (%s)" % (f, res))
        shutil.copyfile(os.path.join(res, f), os.path.join(out, "res", f))
    say("res/ written")
    for t in TRACKS:
        if t in music:
            put(music[t], os.path.join(out, t))
    say("music: %d of 4 files" % sum(1 for t in TRACKS if t in music))
    open(os.path.join(data, "prepared"), "w").write("outrun-pinedra 1\n")


main()
