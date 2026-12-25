#!/usr/bin/env python3
r"""Put your copy of Overboard! (Psygnosis, 1997) in game/, from wherever it is.

    py -3 tools/gamefiles.py overboard.zip     # a zip holding the .cue and .bin (or a zip that holds that zip)
    py -3 tools/gamefiles.py OVERBOARD.cue     # a BIN/CUE, one BIN or one per track
    py -3 tools/gamefiles.py E:\               # the CD in a drive, or a folder with its files
    py -3 tools/gamefiles.py                   # look in every drive

The disc holds the game loose, in its root: its InstallShield cabinet only
lists those same files, and its installer adds nothing but registry values,
which the host has (src/runtime/host.c). The music is the CD's audio tracks 2
to 31; from a .cue they go to game\music.bin, one after another, with a
game\music.cue. The game wants those tracks to start: it knows its disc by
their lengths. Nothing is run, installed or mounted: disc images are read with
pcrecomp's ISO9660 walker.

It supplies your own copy to the local build; nothing is downloaded, and none
of it is ever committed.
"""
import hashlib
import os
import re
import shutil
import string
import sys
import tempfile
import zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, 'game')
sys.path.insert(0, os.path.join(os.environ.get('PCRECOMP', os.path.join(ROOT, '..', 'pcrecomp')), 'tools', 'assets'))
from iso_peek import Reader, walk   # noqa: E402

FILES = ('OB.EXE', 'RES.RDA', 'RES.RDR', 'RES.RDT', 'INTRO.MPX', 'COMPLETE.MPX', 'GAMEOVER.MPX', 'DOLBY.MPX', 'PSYGLOGO.MPX')
# The release of October 24, 1997, the one this was made from.
SHA256 = 'eada7fd94364f42ea10a2317f16c9df313d41e15ea9cb37303931f831a1f3717'
TRACKS = 31
SECTOR = 2352


class BinReader:
    """iso_peek's Reader on a raw BIN: 2352-byte sectors holding 2048 of data."""

    def __init__(self, path):
        self.fh = open(path, 'rb')
        self.head = 24 if self.fh.read(16)[15] == 2 else 16   # the sector's mode

    def read(self, off, size):
        first, last = off // 2048, (off + size + 2047) // 2048
        self.fh.seek(first * SECTOR)
        raw = self.fh.read((last - first) * SECTOR)
        data = b''.join(raw[i + self.head:i + self.head + 2048] for i in range(0, len(raw), SECTOR))
        return data[off - first * 2048:][:size]


def zip_with_image(z):
    """The zip that holds the .cue or .iso: this one, or one inside it."""
    names = [i for i in z.infolist() if not i.is_dir()]
    if any(i.filename.lower().endswith(('.cue', '.iso')) for i in names):
        return z
    for i in names:
        if i.filename.lower().endswith('.zip') and (found := zip_with_image(zipfile.ZipFile(z.open(i)))):
            return found
    return None


class Image:
    """The image's files by name, on disk: beside the .cue, or unpacked from the zip into tmp."""

    def __init__(self, path, tmp):
        self.dir, self.tmp, self.zip = os.path.dirname(os.path.abspath(path)), tmp, None
        self.names = {os.path.basename(path): None}
        if path.lower().endswith('.zip'):
            self.zip = zip_with_image(zipfile.ZipFile(path))
            if not self.zip:
                sys.exit('%s holds no .cue or .iso' % path)
            self.names = {os.path.basename(i.filename): i for i in self.zip.infolist() if not i.is_dir()}
        self.main = next(n for e in ('.cue', '.iso', '.bin') for n in self.names if n.lower().endswith(e))

    def on_disk(self, name):
        p = os.path.join(self.tmp if self.zip else self.dir, name)
        if self.zip and not os.path.exists(p):
            if name not in self.names:
                sys.exit('the .cue names %s, which is not in the zip' % name)
            print('unpacking %s (%d MB) for reading' % (name, self.names[name].file_size >> 20))
            with self.zip.open(self.names[name]) as f, open(p, 'wb') as o:
                shutil.copyfileobj(f, o, 1 << 20)
        if not os.path.isfile(p):
            sys.exit('the .cue names %s, which is not beside it' % name)
        return p


def tracks(cue, src):
    """[(number, mode, file, first sector, end sector)] of a CUE's text, by each track's INDEX 01."""
    out, bin_, num, mode = [], None, 0, ''
    for line in cue.splitlines():
        if m := re.match(r'\s*FILE\s+"?([^"]+?)"?\s+\w+\s*$', line):
            bin_ = os.path.basename(m[1].replace('\\', '/'))
        elif m := re.match(r'\s*TRACK\s+(\d+)\s+(\S+)', line):
            num, mode = int(m[1]), m[2]
        elif m := re.match(r'\s*INDEX\s+01\s+(\d+):(\d+):(\d+)', line):
            out.append([num, mode, bin_, (int(m[1]) * 60 + int(m[2])) * 75 + int(m[3]), 0])
    for i, t in enumerate(out):
        same = i + 1 < len(out) and out[i + 1][2] == t[2]
        t[4] = out[i + 1][3] if same else os.path.getsize(src.on_disk(t[2])) // SECTOR
    return out


def music(ts, src):
    """music.bin and music.cue. The game plays tracks by number, so track 1 stays: one sector of it."""
    audio = [t for t in ts if t[1] == 'AUDIO']
    if not audio or audio[0][0] != 2:
        return 0
    cue, at = ['FILE "music.bin" BINARY', '  TRACK 01 MODE1/2352', '    INDEX 01 00:00:00'], 1
    part = os.path.join(OUT, 'music.bin.part')
    with open(part, 'wb') as f:
        f.write(bytes(SECTOR))
        for num, _, name, a, b in audio:
            cue += ['  TRACK %02d AUDIO' % num, '    INDEX 01 %02d:%02d:%02d' % (at // 4500, at // 75 % 60, at % 75)]
            with open(src.on_disk(name), 'rb') as s:
                s.seek(a * SECTOR)
                left = (b - a) * SECTOR
                while left:
                    chunk = s.read(min(left, 1 << 20))
                    if not chunk:
                        sys.exit('%s ends inside track %d' % (name, num))
                    f.write(chunk)
                    left -= len(chunk)
            at += b - a
    os.replace(part, os.path.join(OUT, 'music.bin'))
    with open(os.path.join(OUT, 'music.cue'), 'w', newline='\n') as f:
        f.write('\n'.join(cue) + '\n')
    return len(audio)


def missing(d):
    return [n for n in FILES if not os.path.isfile(os.path.join(d, n))]


def from_volume(reader, path):
    files = {p.upper(): (off, n) for p, off, n in walk(reader) if p.upper() in FILES}
    if 'OB.EXE' not in files:
        sys.exit('%s is not the Overboard! disc (no OB.EXE on it)' % path)
    print('reading %d files (%d MB) from %s' % (len(files), sum(n for _, n in files.values()) >> 20, path))
    for name, (off, n) in files.items():
        with open(os.path.join(OUT, name), 'wb') as f:
            for at in range(0, n, 1 << 24):
                f.write(reader.read(off + at, min(1 << 24, n - at)))


def from_image(path):
    if os.path.splitext(path)[1].lower() not in ('.zip', '.cue', '.iso', '.bin'):
        sys.exit('%s: give a .zip, .cue, .iso, a folder or a drive' % path)
    with tempfile.TemporaryDirectory(dir=OUT) as tmp:
        src = Image(path, tmp)
        ts, first = [], src.main
        if first.lower().endswith('.cue'):
            with open(src.on_disk(first), encoding='utf-8', errors='replace') as f:
                ts = tracks(f.read(), src)
            if not ts or not ts[0][1].startswith('MODE'):
                sys.exit('%s has no data track first' % first)
            first = ts[0][2]
        with open(src.on_disk(first), 'rb') as f:
            raw = f.read(12) == b'\0' + b'\xff' * 10 + b'\0'
        r = (BinReader if raw else Reader)(src.on_disk(first))
        from_volume(r, path)
        r.fh.close()
        return music(ts, src)


def main():
    src = sys.argv[1].strip('"') if len(sys.argv) > 1 else ''
    if not src:
        src = next(('%s:\\' % c for c in string.ascii_uppercase if not missing('%s:\\' % c)), '')
        if not src:
            sys.exit('no drive holds the Overboard! CD; pass a drive, folder, .cue or .zip')
    os.makedirs(OUT, exist_ok=True)
    n = 0
    if os.path.isfile(src):
        n = from_image(src)
    elif not missing(src):
        print('copying from %s' % src)
        for name in FILES:
            shutil.copyfile(os.path.join(src, name), os.path.join(OUT, name))
    else:
        sys.exit('%s is not the Overboard! disc: no %s' % (src, ', '.join(missing(src))))
    left = missing(OUT)
    if left:
        sys.exit('copied, but %s is still missing %s' % (OUT, ', '.join(left)))
    with open(os.path.join(OUT, 'OB.EXE'), 'rb') as f:
        if hashlib.sha256(f.read()).hexdigest() != SHA256:
            sys.exit('this OB.EXE is not the release the lift is known to work on (SHA-256 %s)' % SHA256)
    if n:
        print('%d music tracks in music.bin' % n)
    if n != TRACKS - 1:
        print('this copy gave %d of the %d audio tracks: the game knows its disc by them and will ask for its CD.\n'
              'Give the .cue, or the .zip that holds it, or leave the CD in its drive.' % (n, TRACKS - 1))
    print('done: %s' % OUT)


if __name__ == '__main__':
    main()
