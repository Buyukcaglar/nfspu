"""Imports a Need for Speed: Porsche Unleashed / Porsche 2000 PC disc (any release) as game data for the port.

usage:
  python -I tools/import_disc.py import <src>... [--name SHORT] [--keep-image] [--replace] [--out DIR]
  python -I tools/import_disc.py compare <game folder> <game folder>

<src> is a .7z holding a BIN/CUE (or an ISO), a .cue, a .bin, an .iso, or a folder (every .7z/.cue/.iso in it).
Each source gets its own folder _work/editions/<short name>/:
  game/         the disc's fedata, gamedata and fe.txt, lower-case names
  porsche.icd   as it is on the disc, still encrypted; tools/bake_patch.py reads its relocation table
  edition.json  what the disc is: source, volume, known release, file hashes
--keep-image keeps what the .7z held in raw/.

The game program is NOT taken from the disc: on every release it is SafeDisc-encrypted (porsche.icd), and this
tool does not decrypt it. The program comes from Verok's patch: see ROADMAP.md, "The game program".
The data is read, never run; every name taken from the disc is checked before it becomes a path.
Never commit or share _work (EA's data).
"""
import argparse
import datetime
import hashlib
import json
import os
import re
import shutil
import struct
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
EDITIONS = os.path.join(ROOT, '_work', 'editions')
SYNC = b'\x00' + b'\xff' * 10 + b'\x00'
SOURCES = ('.7z', '.cue', '.iso')
JUNK = ('vssver.scc',)                  # Visual SourceSafe leftovers on the discs
# SHA-256 of porsche.icd -> release. Identification only.
KNOWN = {
    'cb24d2fd2ab3ce00689fd83309fa2964ddcd84f58b4a3bb56bce6222344e39d7':
        'Porsche Unleashed, USA (game data also on both USA rereleases)',
    '5a6633ef377ca432eace435cbe8031507840f6ab8c926d5ea21577eebbbb4a6c':
        'Porsche 2000, Europe (also the Alt pressing)',
    'd29edd10735246553b8d783e9a930d790b14c684b6c2b178266cb39af44eb7b6':
        'Porsche 2000, Europe rerelease',
}


def sha256(path):
    h = hashlib.sha256()
    with open(path, 'rb') as f:
        for b in iter(lambda: f.read(1 << 20), b''):
            h.update(b)
    return h.hexdigest()


# ------------------------------------------------------------------ disc image
class Image:
    """User data sectors of a data track: 2048-byte ISO, raw MODE1/2352, raw MODE2/2352 (XA form 1), MODE2/2336."""

    def __init__(self, path, cue_mode=None):
        self.f = open(path, 'rb')
        size = os.path.getsize(path)
        head = self.f.read(16)
        self.f.seek(16 * 2352)
        s16 = self.f.read(16)
        if head[:12] == SYNC or s16[:12] == SYNC:          # raw sectors: the sync pattern decides, not the cue
            self.size, self.mode = 2352, (s16 or head)[15]
            self.offset = 16 if self.mode == 1 else 24
        elif cue_mode == 'MODE2/2336' or (size % 2336 == 0 and size % 2048):
            self.size, self.mode, self.offset = 2336, 2, 8
        else:
            self.size, self.mode, self.offset = 2048, 1, 0
        self.label = '%s/%d' % ('MODE1' if self.mode == 1 else 'MODE2', self.size)
        if cue_mode and cue_mode.upper() != self.label:
            print('  note: cue says %s, the sectors are %s' % (cue_mode, self.label))
        self.form2 = 0

    def read(self, lba, count=1):
        out = []
        for i in range(count):
            self.f.seek((lba + i) * self.size)
            s = self.f.read(self.size)
            if self.size == 2352 and self.mode == 2 and s[18] & 0x20:   # XA form 2: no ISO9660 file data there
                self.form2 += 1
            out.append(s[self.offset:self.offset + 2048])
        return b''.join(out)


def iso_date(b):
    """7-byte directory record date -> POSIX time (UTC)."""
    y, mo, d, h, mi, s, tz = struct.unpack('6Bb', b)
    try:
        t = datetime.datetime(1900 + y, mo, d, h, mi, s, tzinfo=datetime.timezone(datetime.timedelta(minutes=15 * tz)))
        return t.timestamp()
    except (ValueError, OverflowError):
        return None


SAFE_NAME = re.compile(r'^[^\x00-\x1f<>:"/\\|?*]+$')


def safe(name):
    if not SAFE_NAME.match(name) or name in ('.', '..') or name.rstrip(' .') != name:
        raise SystemExit('refusing unsafe name on the disc: %r' % name)
    return name.lower()


class Iso:
    def __init__(self, img):
        self.img = img
        pvd = img.read(16)
        if pvd[1:6] != b'CD001' or pvd[0] != 1:
            raise SystemExit('no ISO9660 primary volume descriptor at sector 16')
        self.volume = pvd[40:72].decode('latin1').strip()
        self.created = pvd[813:830].decode('latin1')
        self.joliet = False
        root = pvd[156:190]
        for lba in range(17, 32):
            vd = img.read(lba)
            if vd[1:6] != b'CD001' or vd[0] == 255:
                break
            if vd[0] == 2 and vd[88:91] in (b'%/@', b'%/C', b'%/E'):
                self.joliet, root = True, vd[156:190]
                break
        self.root = root

    def name(self, raw):
        if self.joliet:
            n = raw.decode('utf-16-be', 'replace')
        else:
            n = raw.decode('latin1')
        n = n.split(';')[0]
        if not self.joliet and n.endswith('.'):
            n = n[:-1]
        return n

    def walk(self, rec=None, path=''):
        """Yields (relative path, is_dir, lba, size, mtime)."""
        rec = rec or self.root
        lba, size = struct.unpack_from('<I', rec, 2)[0], struct.unpack_from('<I', rec, 10)[0]
        data = self.img.read(lba, (size + 2047) // 2048)
        pos, pending = 0, {}
        while pos < size:
            n = data[pos]
            if n == 0:                                       # records never cross a sector: on to the next
                pos = (pos // 2048 + 1) * 2048
                continue
            r = data[pos:pos + n]
            pos += n
            nl = r[32]
            raw = r[33:33 + nl]
            if raw in (b'\x00', b'\x01'):
                continue
            flags = r[25]
            name = safe(self.name(raw))
            rel = path + '/' + name if path else name
            e_lba, e_size = struct.unpack_from('<I', r, 2)[0], struct.unpack_from('<I', r, 10)[0]
            if flags & 2:
                yield rel, True, e_lba, e_size, iso_date(r[18:25])
                yield from self.walk(r, rel)
            elif flags & 0x80 or rel in pending:             # multi-extent file: the parts in order
                pending.setdefault(rel, []).append((e_lba, e_size))
                if not flags & 0x80:
                    yield rel, False, pending.pop(rel), None, iso_date(r[18:25])
            else:
                yield rel, False, [(e_lba, e_size)], e_size, iso_date(r[18:25])

    def extract(self, out):
        n = total = 0
        for rel, is_dir, ext, size, mtime in self.walk():
            dst = os.path.join(out, *rel.split('/'))
            if is_dir:
                os.makedirs(dst, exist_ok=True)
                continue
            os.makedirs(os.path.dirname(dst), exist_ok=True)
            if os.path.exists(dst):
                raise SystemExit('two disc files map to one name (case): ' + rel)
            with open(dst, 'wb') as f:
                for lba, sz in ext:
                    left = sz
                    while left:
                        k = min(left, 512 * 2048)
                        chunk = self.img.read(lba, (k + 2047) // 2048)[:k]
                        f.write(chunk)
                        lba += (k + 2047) // 2048
                        left -= k
                        total += k
            if mtime:
                os.utime(dst, (mtime, mtime))
            n += 1
        return n, total


def parse_cue(path):
    """[(bin path, mode)] for the data tracks of a cue sheet."""
    tracks, cur = [], None
    base = os.path.dirname(path)
    for line in open(path, encoding='latin1'):
        m = re.match(r'\s*FILE\s+"?(.+?)"?\s+\w+\s*$', line, re.I)
        if m:
            name = os.path.basename(m.group(1).replace('\\', '/'))     # only next to the cue
            cur = os.path.join(base, name)
            continue
        m = re.match(r'\s*TRACK\s+(\d+)\s+(\S+)', line, re.I)
        if m and m.group(2).upper() != 'AUDIO':
            tracks.append((cur, m.group(2).upper()))
    return tracks


# ------------------------------------------------------------------ edition
def short_name(src):
    stem = re.sub(r'\.(7z|cue|bin|iso)$', '', os.path.basename(src), flags=re.I)
    groups = re.findall(r'\(([^)]*)\)', stem) or [stem]
    return '_'.join(re.sub(r'[^a-z0-9]+', '-', g.lower()).strip('-') for g in groups)


def unpack(src, raw):
    """Unpacks a .7z with 7-Zip when installed, else with Windows' own tar (bsdtar reads 7z)."""
    os.makedirs(raw)
    seven = r'C:\Program Files\7-Zip\7z.exe'
    if os.path.isfile(seven):
        cmd = [seven, 'x', '-y', '-bd', '-o' + raw, '--', src]
    else:
        cmd = [os.path.join(os.environ.get('SystemRoot', r'C:\Windows'), 'System32', 'tar.exe'), '-xf', src, '-C', raw]
    r = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors='replace')
    if r.returncode:
        raise SystemExit('unpacking failed (%d):\n%s' % (r.returncode, r.stdout[-2000:]))
    files = [os.path.join(dp, f) for dp, dn, fn in os.walk(raw) for f in fn]
    if any(os.path.islink(p) for p in files):
        raise SystemExit('archive holds a link: ' + src)
    images = [p for p in files if p.lower().endswith('.cue')] or [p for p in files if p.lower().endswith('.iso')]
    if len(images) != 1:
        raise SystemExit('expected one .cue or .iso in ' + src)
    return images[0]


def manifest(folder):
    out = {}
    for dp, dn, fn in os.walk(folder):
        for f in fn:
            p = os.path.join(dp, f)
            out[os.path.relpath(p, folder).replace(os.sep, '/').lower()] = [os.path.getsize(p), sha256(p)]
    return out


def import_one(src, name=None, keep_image=False, replace=False, out=EDITIONS):
    src = os.path.abspath(src)
    name = name or short_name(src)
    if not re.match(r'^[a-z0-9][a-z0-9_.-]*$', name):
        raise SystemExit('bad short name: ' + name)
    dest = os.path.join(out, name)
    if os.path.exists(dest):
        if not replace:
            print('%s: already there (%s); --replace to redo' % (name, dest))
            return
        shutil.rmtree(dest)
    raw, disc, game = (os.path.join(dest, d) for d in ('raw', 'disc', 'game'))
    os.makedirs(dest)
    image = unpack(src, raw) if src.lower().endswith('.7z') else src
    mode = None
    if image.lower().endswith('.cue'):
        tracks = parse_cue(image)
        if not tracks:
            raise SystemExit('no data track in ' + image)
        image, mode = tracks[0]
    img = Image(image, mode)
    iso = Iso(img)
    os.makedirs(disc)
    iso.extract(disc)
    img.f.close()
    for top in ('fedata', 'gamedata'):
        if not os.path.isdir(os.path.join(disc, top)):
            raise SystemExit('%s: no %s folder, not a Porsche Unleashed disc' % (src, top))
        shutil.copytree(os.path.join(disc, top), os.path.join(game, top), ignore=shutil.ignore_patterns(*JUNK))
    if os.path.isfile(os.path.join(disc, 'fe.txt')):
        shutil.copy2(os.path.join(disc, 'fe.txt'), game)
    icd = os.path.join(disc, 'porsche.icd')
    h = sha256(icd) if os.path.isfile(icd) else None
    files = manifest(game)
    info = {'name': name, 'source': os.path.basename(src), 'source_sha256': sha256(src), 'volume': iso.volume,
            'volume_created': iso.created, 'icd_sha256': h, 'release': KNOWN.get(h, 'unknown'),
            'imported_utc': datetime.datetime.now(datetime.timezone.utc).strftime('%Y-%m-%dT%H:%M:%SZ'), 'game_files': files}
    with open(os.path.join(dest, 'edition.json'), 'w') as f:
        json.dump(info, f, indent=1)
    if h:
        shutil.copy2(icd, dest)
    shutil.rmtree(disc)
    if not keep_image and os.path.isdir(raw):
        shutil.rmtree(raw)
    print('%s: %s, %d files, %.1f MB' % (name, info['release'], len(files), sum(v[0] for v in files.values()) / 1048576),
          flush=True)


def compare(a, b):
    a, b = manifest(a), manifest(b)
    both = set(a) & set(b)
    diff = sorted(k for k in both if a[k][1] != b[k][1])
    print('%d identical, %d differ, %d only in first, %d only in second' % (len(both) - len(diff), len(diff),
                                                                            len(set(a) - both), len(set(b) - both)))
    for label, names in (('differ', diff), ('first', sorted(set(a) - both)), ('second', sorted(set(b) - both))):
        for k in names:
            print('  %-7s %s' % (label, k))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest='cmd', required=True)
    p = sub.add_parser('import')
    p.add_argument('src', nargs='+')
    p.add_argument('--name')
    p.add_argument('--keep-image', action='store_true')
    p.add_argument('--replace', action='store_true')
    p.add_argument('--out', default=EDITIONS)
    p = sub.add_parser('compare')
    p.add_argument('a')
    p.add_argument('b')
    a = ap.parse_args()
    if a.cmd == 'compare':
        return compare(a.a, a.b)
    srcs = []
    for s in a.src:
        srcs += sorted(os.path.join(s, f) for f in os.listdir(s) if f.lower().endswith(SOURCES)) if os.path.isdir(s) else [s]
    if not srcs:
        raise SystemExit('nothing to import')
    if a.name and len(srcs) > 1:
        raise SystemExit('--name is for one source')
    for s in srcs:
        import_one(s, a.name, a.keep_image, a.replace, a.out)


if __name__ == '__main__':
    main()
