"""Makes the release files of a version: no game data in any of them.

usage: python -I tools/release.py [--version 1.0.2] [--no-build]

  NFSPU-v<ver>-Windows-x64.zip            NFSPU/ nfspu.exe + its DLLs, README.txt, LICENSE.txt, NOTICE.md,
                                          THIRD_PARTY_NOTICES.md, LICENSES/, recomplauncher.json
  NFSPU-v<ver>-PS3-NFSPU0001-nodata.pkg   the PS3 package without the game files, README-PS3.txt beside it
  NFSPU-v<ver>-PSVita-nodata.vpk          the Vita package without the game files, README-PSVita.txt beside it
  SHA256SUMS.txt                          every file above

Written to _work/release/v<ver>/. The Windows program is built windowed (CMake option NFS5_GUI) in
_work/build-rel; the consoles' builds are the usual ones (tools/ps3/build_ps3.py, tools/vita/build_vita.py).
The texts come from public/release/ (docs/release/ in the public repository), recomplauncher.json from
public/ (the public repository's root); LICENSE, NOTICE.md and THIRD_PARTY_NOTICES.md are at the root of both.

The programs are translated from Verok's patch v1.0.6: every release text credits Verok as its author.
"""
import argparse
import hashlib
import os
import shutil
import subprocess
import sys
import zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
WORK = os.path.join(ROOT, '_work')
PS3_GEN = os.path.join(WORK, 'gen_n16')      # the translation with every loop helper; without it, _work/gen
# texts: public/ and public/release/ in the private repository, the root and docs/release/ in the public one
PUBLIC = os.path.join(ROOT, 'public') if os.path.isdir(os.path.join(ROOT, 'public')) else ROOT
TEXTS = os.path.join(PUBLIC, 'release') if PUBLIC != ROOT else os.path.join(ROOT, 'docs', 'release')
UCRT = r'C:\msys64\ucrt64'
DLLS = ['SDL2.dll', 'SDL3.dll', 'libiconv-2.dll', 'libepoxy-0.dll', 'libwinpthread-1.dll']
LICENSES = {                    # what the Windows zip's LICENSES/ holds: name -> file
    'SDL2-compat.txt': os.path.join(UCRT, 'share', 'licenses', 'sdl2-compat', 'LICENSE.txt'),
    'SDL3.txt': os.path.join(UCRT, 'share', 'licenses', 'SDL3', 'LICENSE.txt'),
    'libepoxy.txt': os.path.join(UCRT, 'share', 'licenses', 'libepoxy', 'COPYING'),
    'winpthreads.txt': os.path.join(UCRT, 'share', 'licenses', 'winpthreads', 'COPYING'),
    'libiconv-LGPL-2.1.txt': os.path.join(UCRT, 'share', 'licenses', 'libiconv', 'COPYING.LIB'),
}
# names that must never ride along: the game's data, Verok's files, the baked image
GAME_NAMES = ('nfs5.exe', 'nfs5.dll', 'nfs5.ini', 'nfs5_baked.exe', 'fe.txt')


def run(cmd, **kw):
    print('>', ' '.join(cmd))
    subprocess.run(cmd, check=True, **kw)


def sha256(path):
    h = hashlib.sha256()
    with open(path, 'rb') as f:
        for b in iter(lambda: f.read(1 << 20), b''):
            h.update(b)
    return h.hexdigest()


def text_crlf(src, dst):
    """A text file for Windows players: CRLF line ends."""
    data = open(src, 'rb').read().replace(b'\r\n', b'\n').replace(b'\n', b'\r\n')
    open(dst, 'wb').write(data)


def windows(ver, out, build):
    bdir = os.path.join(WORK, 'build-rel')
    env = dict(os.environ, PATH=os.path.join(UCRT, 'bin') + os.pathsep + os.environ.get('PATH', ''))
    if build:
        run(['cmake', '-S', ROOT, '-B', bdir, '-G', 'Ninja', '-DCMAKE_BUILD_TYPE=Release', '-DNFS5_GUI=ON',
             '-DCMAKE_MAKE_PROGRAM=' + os.path.join(UCRT, 'bin', 'ninja.exe').replace('\\', '/'),
             '-DCMAKE_C_COMPILER=' + os.path.join(UCRT, 'bin', 'gcc.exe').replace('\\', '/')], env=env)
        run(['cmake', '--build', bdir], env=env)
    stage = os.path.join(out, 'stage', 'NFSPU')
    if os.path.isdir(os.path.dirname(stage)):
        shutil.rmtree(os.path.dirname(stage))
    os.makedirs(os.path.join(stage, 'LICENSES'))
    shutil.copy2(os.path.join(bdir, 'nfspu.exe'), stage)
    run([os.path.join(UCRT, 'bin', 'strip.exe'), os.path.join(stage, 'nfspu.exe')])
    for d in DLLS:
        shutil.copy2(os.path.join(UCRT, 'bin', d), stage)
    for name, src in LICENSES.items():
        text_crlf(src, os.path.join(stage, 'LICENSES', name))
    text_crlf(os.path.join(TEXTS, 'README-Windows.txt'), os.path.join(stage, 'README.txt'))
    text_crlf(os.path.join(ROOT, 'LICENSE'), os.path.join(stage, 'LICENSE.txt'))
    text_crlf(os.path.join(ROOT, 'NOTICE.md'), os.path.join(stage, 'NOTICE.md'))
    text_crlf(os.path.join(ROOT, 'THIRD_PARTY_NOTICES.md'), os.path.join(stage, 'THIRD_PARTY_NOTICES.md'))
    shutil.copy2(os.path.join(PUBLIC, 'recomplauncher.json'), stage)            # bytes as they are (LF)
    z = os.path.join(out, 'NFSPU-v%s-Windows-x64.zip' % ver)
    with zipfile.ZipFile(z, 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as zf:
        for dp, dn, fn in os.walk(stage):
            dn.sort()
            for f in sorted(fn):
                p = os.path.join(dp, f)
                zf.write(p, os.path.relpath(p, os.path.dirname(stage)).replace(os.sep, '/'))
    shutil.rmtree(os.path.dirname(stage))
    return [z]


def ps3(ver, out, build):
    if build:
        run([sys.executable, '-I', os.path.join(ROOT, 'tools', 'ps3', 'build_ps3.py'), '--hot-gcc', '--jobs', '2']
            + (['--gen', PS3_GEN] if os.path.isdir(PS3_GEN) else []))      # the fast build (59 fps), as measured
    sys.path.insert(0, os.path.join(ROOT, 'tools', 'ps3'))
    import package
    pkg = package.make(os.path.join(WORK, 'ps3', 'nfspu.elf'), with_data=False)
    dst = os.path.join(out, 'NFSPU-v%s-PS3-%s-nodata.pkg' % (ver, package.TITLE_ID))
    shutil.move(pkg, dst)
    rd = os.path.join(out, 'README-PS3.txt')
    text_crlf(os.path.join(TEXTS, 'README-PS3.txt'), rd)
    return [dst, rd]


def vita(ver, out, build):
    if build:
        run([sys.executable, '-I', os.path.join(ROOT, 'tools', 'vita', 'build_vita.py')])
    dst = os.path.join(out, 'NFSPU-v%s-PSVita-nodata.vpk' % ver)
    shutil.copy2(os.path.join(WORK, 'vita', 'nfspu_update.vpk'), dst)
    rd = os.path.join(out, 'README-PSVita.txt')
    text_crlf(os.path.join(TEXTS, 'README-PSVita.txt'), rd)
    return [dst, rd]


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--version', default='1.0.2')
    ap.add_argument('--no-build', action='store_true', help='package the builds that are there')
    a = ap.parse_args()
    out = os.path.join(WORK, 'release', 'v' + a.version)
    if os.path.isdir(out):
        shutil.rmtree(out)
    os.makedirs(out)
    files = windows(a.version, out, not a.no_build) + ps3(a.version, out, not a.no_build) + vita(a.version, out, not a.no_build)
    for f in files:                                   # nothing of the game or of Verok's files may ride along
        names = []
        if f.endswith('.zip'):
            names = zipfile.ZipFile(f).namelist()
        elif f.endswith('.vpk'):
            names = zipfile.ZipFile(f).namelist()
        bad = [n for n in names if n.lower().split('/')[-1] in GAME_NAMES or '/fedata/' in '/' + n.lower()
               or '/gamedata/' in '/' + n.lower()]
        if bad:
            raise SystemExit('game files in %s: %s' % (f, bad))
    with open(os.path.join(out, 'SHA256SUMS.txt'), 'w', newline='\n') as s:
        for f in sorted(files):
            s.write('%s  %s\n' % (sha256(f), os.path.basename(f)))
    for f in sorted(files) + [os.path.join(out, 'SHA256SUMS.txt')]:
        print('%10d  %s' % (os.path.getsize(f), os.path.basename(f)))


if __name__ == '__main__':
    main()
