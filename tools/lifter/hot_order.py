"""Order the functions a race runs, for lift.py --hot: callers next to what they call, the busiest chains first.

  python -I tools/lifter/hot_order.py PROF.csv GEN_DIR ELF_SYMBOL_SIZES > hot.txt

PROF.csv: USER/prof.csv of a profiling build (function,self,incl,calls). GEN_DIR: a translation (its direct calls are the
call graph). ELF_SYMBOL_SIZES: "nm -S" of a build. Call-chain clustering: in order of time spent, each function's
chain is put behind the chain of its most likely caller while the result stays small enough; then chains are written by
time per byte. One address a line. The PS3 runs about 1.2 MB of code a frame with a 512 KB cache.
"""
import collections
import glob
import os
import re
import sys

LIMIT = 256 * 1024


def main():
    prof, gen, sizes = sys.argv[1:4]
    self_, calls = {}, {}
    for line in open(prof).read().split('\n')[2:]:
        p = line.split(',')
        if len(p) == 4:
            self_[int(p[0], 16)], calls[int(p[0], 16)] = int(p[1]), int(p[3])
    size = {int(m[2], 16): int(m[1], 16) for m in re.finditer(r'(?m)^[0-9a-f]+ ([0-9a-f]+) [Tt] \.nfs5_([0-9a-f]{8})_r\s*$', open(sizes).read())}
    callers = collections.defaultdict(set)
    known = set()
    for f in glob.glob(os.path.join(gen, 'nfs5_*.c')):
        cur = None
        for line in open(f, encoding='utf8'):
            m = re.match(r'uint32_t nfs5_([0-9a-f]{8})_r\(', line)
            if m:
                cur = int(m[1], 16)
                known.add(cur)
            elif line.startswith('void '):
                cur = None
            elif cur in calls:
                for t in re.findall(r'nfs5_([0-9a-f]{8})(?:_r)?\(c', line):
                    callers[int(t, 16)].add(cur)
    hot = [a for a in self_ if a in known]
    sz = {a: size.get(a, 256) for a in hot}
    chain = {a: [a] for a in hot}
    csize = dict(sz)
    for a in sorted(hot, key=lambda a: (-self_[a], a)):
        cs = [b for b in callers[a] if b != a and b in chain]
        if not cs:
            continue
        b = max(cs, key=lambda b: (calls[b], self_[b], b))        # which caller calls it most is not measured: the one called most
        x, y = chain[b], chain[a]
        if x is y or csize[x[0]] + csize[y[0]] > LIMIT:
            continue
        csize[x[0]] += csize[y[0]]
        x.extend(y)
        for q in y:
            chain[q] = x
    done, out = set(), []
    for x in sorted((x for a, x in chain.items() if x[0] == a), key=lambda x: (-sum(self_[q] for q in x) / csize[x[0]], x[0])):
        out += x
    assert len(out) == len(set(out)) == len(hot)
    for a in out:
        print('%08x' % a)
    sys.stderr.write('%d functions, %d KB\n' % (len(out), sum(sz.values()) // 1024))


if __name__ == '__main__':
    main()
