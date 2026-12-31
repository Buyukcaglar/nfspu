"""Where the game thread's time goes, from a run with USER/pcs (bench.py --flags pcs; a normal build).

  python -I tools/ps3/pcs.py SAMPLES ELF [TOP]

Each sample is the first routine entered after a timer tick, with the calls above it: the time before that call
belongs to its caller (each sample weighs the time since the one before), or to what the caller called and has no entry of its own (natives, the driver)."""
import bisect, collections, os, re, subprocess, sys
import numpy as np


def main():
    a = np.frombuffer(open(sys.argv[1], 'rb').read(), '>u4').reshape(-1, 9)
    dt = np.diff(a[:, 8].astype(np.int64), prepend=a[:1, 8].astype(np.int64)) / 1000.0      # ms since the sample before
    dt[0] = 0.5
    a = a[:, :8]
    top = int(sys.argv[3]) if len(sys.argv) > 3 else 40
    nm = os.environ.get('PS3_NM') or 'C:/Program Files/LLVM/bin/llvm-nm.exe'
    syms = []
    for l in subprocess.run([nm, '-n', sys.argv[2]], capture_output=True, text=True).stdout.splitlines():
        p = l.split()
        if len(p) == 3 and p[1] in 'tT' and p[2].startswith('.'): syms.append((int(p[0], 16), p[2][1:]))     # the code, not its descriptor
    at = [s[0] for s in syms]
    name = lambda pc: re.sub(r'^nfs5_00([0-9a-f]{6}).*', r'\1', syms[bisect.bisect_right(at, pc) - 1][1]) if pc >= at[0] else '-'
    names = {int(v): name(int(v)) for v in np.unique(a[:, 1:])}
    n = float(dt.sum())
    caller, site, incl = collections.Counter(), collections.Counter(), collections.Counter()
    for r, d in zip(a, dt):
        ch = [names[int(v)] for v in r[2:] if v]
        g = ch[0] if ch else '-'
        caller[g] += d
        site[(g, '%x' % r[0], '%x' % r[2])] += d
        for f in set(ch): incl[f] += d
    print('%d samples, %.0f ms; %.0f ms of it in stretches over 2 ms without a call' % (len(a), n, dt[dt > 2].sum()))
    print('caller (time before its calls), % :', '  '.join('%s %.1f' % (f, 100 * k / n) for f, k in caller.most_common(top)))
    print('within the six calls above, % :', '  '.join('%s %.1f' % (f, 100 * k / n) for f, k in incl.most_common(top)))
    print('call sites (caller > routine entered @ return address), % :')
    for (g, f, pc), k in site.most_common(top): print('  %5.2f  %s > %s @%s' % (100 * k / n, g, f, pc))


if __name__ == '__main__':
    main()
