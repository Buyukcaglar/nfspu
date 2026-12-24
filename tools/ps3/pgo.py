"""The profile race of a profile-guided PS3 build.

  python -I tools/ps3/build_ps3.py --hot-gcc --pgo gen       the instrumented program
  python -I tools/ps3/pgo.py EBOOT GEN                                    its race on the console, the profile fetched
  python -I tools/ps3/build_ps3.py --hot-gcc --pgo use                    the program built with it

From the NFS4 port. EBOOT is the instrumented program's EBOOT.BIN (package.make_eboot), GEN the translation's folder. The race is bench.py's, at the fixed clock,
so the slow instrumented program still plays 60 frames a second of race; the profile is written after FRAMES
race frames. It goes to _work/ps3/pgo with the hash of the translation it belongs to; an older one is replaced. The console's files,
EBOOT.BIN among them, are put back as they were, also when the run fails.
"""
import ftplib
import glob
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import bench  # noqa: E402
import buildid  # noqa: E402
import console  # noqa: E402

FRAMES = 1800
REMOTE = console.USER + '/pgo'


def names():
    f = console.ftp()
    try:
        return [n.split('/')[-1] for n in f.nlst(REMOTE) if n.endswith('.gcda')]
    except ftplib.error_perm:
        return []
    finally:
        f.quit()


def main():
    os.environ['NFS5_BENCH_SLOW'] = '1'
    eboot = open(sys.argv[1], 'rb').read()
    out = os.path.join(bench.ROOT, '_work', 'ps3', 'bench', 'pgo_race')
    dst = os.path.join(bench.ROOT, '_work', 'ps3', 'pgo')
    os.makedirs(out, exist_ok=True)
    os.makedirs(dst, exist_ok=True)
    console.guard()
    keep = bench.Restore()
    for f in bench.FLAGS + ('benchframes', 'keys.txt', 'nfspu.log', 'frames.csv', 'shot', 'shot.bmp'):
        keep.note(console.USER + '/' + f)
    keep.note(console.APP + '/USRDIR/EBOOT.BIN')
    if keep.saved[console.APP + '/USRDIR/EBOOT.BIN'] is None:
        raise SystemExit('no EBOOT.BIN installed on the console')
    try:
        for n in names():
            console.delete(REMOTE + '/' + n)
        bench.one_run(out, 'pgo', 60, 'fixed', set(), eboot, False, nframes=FRAMES)
        got = {n: console.get(REMOTE + '/' + n) for n in names()}
        for n in got:
            console.delete(REMOTE + '/' + n)
    finally:
        if console.in_game():
            console.quit_own()
        bad = keep.restore()
        print('console files restored' + (' EXCEPT ' + ', '.join(bad) if bad else ''))
    if not got or not all(got.values()):
        raise SystemExit('no complete profile: %d files' % len(got))
    for p in glob.glob(os.path.join(dst, '*.gcda')):
        os.remove(p)
    for n, d in got.items():
        open(os.path.join(dst, n), 'wb').write(d)
    with open(os.path.join(dst, 'generated_sha256.txt'), 'w') as f:
        f.write(buildid.lifter_identity(os.path.abspath(sys.argv[2]))['generated_sha256'] + '\n')
    print('%d profiles, %d bytes' % (len(got), sum(map(len, got.values()))))


if __name__ == '__main__':
    main()
