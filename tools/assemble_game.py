"""Make the folder the port runs: one imported disc edition, Verok's patch files over it, and the
program image the translation was made from.

  python -I tools/assemble_game.py EDITION_DIR PATCH_DIR IMAGE OUT_DIR

EDITION_DIR  an edition made by tools/import_disc.py (it holds game/)
PATCH_DIR    the unpacked patch v1.0.6 (FEData, GameData, nfs5.ini)
IMAGE        nfs5_baked.exe from tools/bake_patch.py
All names become lower case, so the same folder works on the consoles' case-sensitive file systems.
Files already there with the same size and date are kept.
"""
import os
import shutil
import sys


def put(src, dst):
    s = os.stat(src)
    if os.path.exists(dst):
        d = os.stat(dst)
        if d.st_size == s.st_size and abs(d.st_mtime - s.st_mtime) < 2:
            return 0
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    shutil.copyfile(src, dst)
    os.utime(dst, (s.st_atime, s.st_mtime))
    return 1


def tree(src):
    """{lower-case relative path: source path}"""
    out = {}
    for base, _, files in os.walk(src):
        for f in files:
            p = os.path.join(base, f)
            rel = os.path.relpath(p, src).replace(os.sep, '/').lower()
            if rel in out:
                raise SystemExit('two files differ only in case: %s' % rel)
            out[rel] = p
    return out


def main():
    if len(sys.argv) != 5:
        raise SystemExit(__doc__)
    edition, patch, image, out = sys.argv[1:]
    files = tree(os.path.join(edition, 'game'))
    n = len(files)
    over = 0
    for d in ('FEData', 'GameData'):
        for rel, p in tree(os.path.join(patch, d)).items():
            over += d.lower() + '/' + rel in files
            files[d.lower() + '/' + rel] = p
    files['nfs5.ini'] = os.path.join(patch, 'nfs5.ini')
    files['nfs5_baked.exe'] = image
    for need in ('fedata', 'gamedata'):
        if not any(r.startswith(need + '/') for r in files):
            raise SystemExit('%s has no %s folder' % (edition, need))
    done = sum(put(p, os.path.join(out, rel)) for rel, p in sorted(files.items()))
    print('%s: %d files (%d from the disc, %d of them replaced by the patch), %d copied' % (out, len(files), n, over, done))


if __name__ == '__main__':
    main()
