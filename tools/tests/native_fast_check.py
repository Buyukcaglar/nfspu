"""native_fast.c against the translated routines: the same made-up data through both; registers and all memory
must agree (but for the stack below the return address, and ECX/EDX where only those differ: reported apart).

  python -I tools/tests/native_fast_check.py IMAGE LIFT_DLL NATIVE_DLL [ADDRESS...]

LIFT_DLL as for lift_check.py, from a translation without these natives; NATIVE_DLL: native_fast.c and
x86.c with native_shim.c. Needs numpy."""
import ctypes
import os
import random
import struct
import sys

import numpy as np


SIZE = 0x980000
STACK, RET = 0x8F0000, 0x901000


def pe_sections(path):
    b = open(path, 'rb').read()
    pe = struct.unpack_from('<I', b, 60)[0]
    n, o = struct.unpack_from('<H', b, pe + 6)[0], struct.unpack_from('<H', b, pe + 20)[0]
    m = np.zeros(SIZE, np.uint8)
    for i in range(n):
        vs, va, rs, rp = struct.unpack_from('<IIII', b, pe + 24 + o + 40 * i + 8)
        k = min(rs, vs or rs, SIZE - 0x400000 - va)
        if k > 0:
            m[0x400000 + va:0x400000 + va + k] = np.frombuffer(b, np.uint8, k, rp)
    return m


class Mem(np.ndarray):          # memory with the register a thiscall routine wants
    ecx = None


def fl(v):
    return struct.unpack('<I', struct.pack('<f', v))[0]


def main():
    base = pe_sections(sys.argv[1])
    A, B = ctypes.CDLL(os.path.abspath(sys.argv[2])), ctypes.CDLL(os.path.abspath(sys.argv[3]))
    rnd = random.Random(7)
    dw = lambda m, a, v: m.__setitem__(slice(a, a + 4), np.frombuffer(struct.pack('<I', v & 0xFFFFFFFF), np.uint8))
    val = lambda: fl(rnd.choice((rnd.uniform(-50, 50), rnd.uniform(-1, 1), rnd.uniform(-5000, 5000), float(rnd.randint(-3, 3)))))
    P, Q, R = 0x710000, 0x730000, 0x750000

    def transform(m):
        n, four = rnd.choice((1, 2, 7, 8, 9, 16, 27, 40)), rnd.random() < .5
        ss, ds = rnd.choice((12, 16, 32)), rnd.choice((16, 32))
        src = P
        dst = P if ss == ds and rnd.random() < .3 else Q
        for i in range(n * ss // 4 + 4): dw(m, src + 4 * i, val())
        for i in range(16): dw(m, 0x760000 + 4 * i, val())
        for a, v in ((0x5dea58, 0x760000), (0x5dea64, ss), (0x5dea68, ds), (0x5dea6c, 4), (0x69e0d0, R),
                     (0x5dea70, fl(rnd.choice((1.0, .1, 20.0)))), (0x5dea74, fl(rnd.choice((65535.0, 500.0, 30.0))))): dw(m, a, v)
        return [0x100 if four else 0x102, n, src, dst]

    def search(m):
        n = rnd.choice((0, 1, 2, 5, 60, 95, 200))
        keys = sorted(rnd.sample(range(0x20, 0x20 + 3 * n + 1), n)) if rnd.random() < .6 else list(range(0x20, 0x20 + n))
        for i, k in enumerate(keys): m[P + 11 * i:P + 11 * i + 2] = (k & 255, k >> 8)
        dw(m, Q + 0x1c, n); dw(m, Q + 0x28, P)
        return [Q, rnd.choice(keys) if keys and rnd.random() < .7 else rnd.randint(0x20, 0x300)]

    def lists(m, scale=False):
        n = rnd.choice((0, 1, 2, 3, 4, 5, 8, 9, 23))
        ws = [fl(w) for w in (1.0, 1.0, 1.0, 2.5, 0.75)]
        for a in (P, Q):
            for i in range(4 * n + 4): dw(m, a + 4 * i, rnd.choice(ws) if i % 4 == 3 else val())
        out = rnd.choice((R, P, Q))
        return [n, P, val(), out] if scale else [n, P, Q, out]

    def matrices(m):
        for a in (P, Q):
            for i in range(16): dw(m, a + 4 * i, val())
        return [P, rnd.choice((P, Q, Q)), rnd.choice((R, R, R, R, P, P + 16))]

    def text(m):
        F, REC, KERN, TAB, S = P, P + 0x200, P + 0x2000, P + 0x2800, P + 0x3000
        keys = [k for k in range(0x20, 0x20 + rnd.choice((40, 96, 180))) if k == 0x20 or rnd.random() < rnd.choice((1, .8))]
        for i, k in enumerate(keys):
            m[REC + 11 * i:REC + 11 * i + 11] = np.frombuffer(struct.pack('<HBBHHbbb', k, rnd.randint(0, 30), rnd.randint(0, 30), rnd.randint(0, 255),
                                                              rnd.randint(0, 255), rnd.randint(-2, 30), rnd.randint(-5, 5), rnd.randint(-5, 25)), np.uint8)
        for i in range(0x40): dw(m, F + 4 * i, 0)
        kinds = (0x573ab0, 0x573a90, 0x573ae0)
        reader = rnd.choice(kinds)
        for off, v in ((4, rnd.randint(-3, 5)), (8, rnd.randint(-3, 5)), (0xc, rnd.randint(5, 30)), (0x14, rnd.randint(10, 40)), (0x1c, len(keys)),
                       (0x28, REC), (0x30, reader), (0x3c, 4), (0x40, rnd.choice((0, TAB))), (0x60, rnd.choice((0, 0xff000000))),
                       (0x4c, 0xffffffff), (0x50, 0xff00ff00), (0x54, 0x80ffffff), (0x58, 0x12345678)): dw(m, F + off, v)
        nk = rnd.randint(1, 60)
        pairs = sorted(rnd.sample([(b, a) for a in range(0x20, 0x80) for b in range(0x20, 0x80)], nk))
        for i, (b, a) in enumerate(pairs): m[KERN + 8 * i:KERN + 8 * i + 8] = np.frombuffer(struct.pack('<HHbbbb', a, b, rnd.randint(-4, 4), 0, 0, 0), np.uint8)
        if rnd.random() < .5: dw(m, F + 0x38, KERN); dw(m, F + 0x34, nk)
        m[F + 0xbc] = rnd.randint(0, 7)
        for i in range(4): dw(m, TAB + 4 * i, 60 + 70 * i)
        sc = rnd.choice((1.0, 1.5, .7333))
        l, t = rnd.uniform(0, 200), rnd.uniform(0, 200)
        for off, v in ((0xb0, rnd.choice((0.0, 0.0, .25))), (0xb4, sc), (0xb8, sc), (0xc0, l), (0xc4, l + rnd.uniform(20, 400)), (0xc8, t), (0xcc, t + rnd.uniform(5, 300)),
                       (0xd0, .5), (0xd4, .5), (0xd8, rnd.choice((0.0, -.5))), (0xdc, rnd.choice((0.0, -.5))), (0xe0, .1), (0xe4, 1.0)): dw(m, F + off, fl(v))
        chars = [rnd.choice((rnd.randint(0x21, 0x7a), rnd.randint(0x41, 0x7a), rnd.randint(0x21, 0xff), 0x20, 10, 9, 13)) for _ in range(rnd.randint(0, 40))]
        b = struct.pack('<%dH' % (len(chars) + 2), *chars, 0, 0) if reader == 0x573a90 else bytes(chars) + bytes(4)
        m[S:S + len(b)] = np.frombuffer(b, np.uint8)
        for i in range(8): dw(m, R + 4 * i, 0)
        return [F, R + 0x100, fl(rnd.uniform(-20, 400)), fl(rnd.uniform(-20, 400)), S, rnd.choice((0, R)), rnd.choice((0, R + 4))]

    def length(m):
        a = text(m)
        return [a[0], a[4]]

    def box(m):
        a = text(m)
        S = a[4]
        if rnd.random() < .9 and not m[S]: m[S] = 0x41
        for i in range(0, 128 * 80, 4): dw(m, 0x691d98 + 4 * i, Q)          # the allocator: 0x5019B0 reads this table
        dw(m, 0x691d98 + 4 * 0x20, R + 0x400)
        dw(m, 0x5dec08, R + 0x500); dw(m, R + 0x514, 0x5019b0); dw(m, R + 0x518, 0x44dfa0); dw(m, 0x69eba0, 4096)
        return [a[0], S] + [rnd.choice((R + 0x600 + 4 * i, R + 0x600 + 4 * i, 0)) for i in range(4)]

    def params(m, n_args=1):
        n = rnd.choice((0, 1, 2, 3, 7, 30))
        keys = sorted(rnd.sample(range(0x10000, 0x10000 + 4 * n + 4), n))
        for i, k in enumerate(keys): dw(m, P + 8 * i, k); dw(m, P + 8 * i + 4, rnd.randint(0, 40))
        dw(m, R + 0x18, n); dw(m, R + 0x28, P); dw(m, R + 0x2c, Q)
        key = rnd.choice(keys) if n and rnd.random() < .6 else rnd.randint(0, n - 1) if n and rnd.random() < .5 else rnd.randint(0x10000, 0x10100)
        m.ecx = R
        return [key, rnd.getrandbits(32), rnd.getrandbits(32)][:n_args]

    def clip(m):
        near, far = rnd.choice((1.0, .5, 10.0)), rnd.choice((65535.0, 300.0, 60.0))
        k = rnd.choice((1.0, .75, 1.3))
        for i in range(8 * 8):
            f = i % 8
            z = lambda: rnd.choice((rnd.uniform(-20, 100), rnd.uniform(-2, 3), rnd.uniform(0, 500), near, far))
            dw(m, P + 4 * i, rnd.getrandbits(32) if f in (4, 5) else fl(z()) if f == 2 else fl(rnd.choice((rnd.uniform(-80, 80), rnd.uniform(-3, 3), 0.0, near * k))))
        for i in range(0x140): dw(m, 0x6bc400 + 4 * i, fl(rnd.uniform(-9, 9)))
        flag = lambda p: int(rnd.random() < p)
        planes = rnd.choice((1, 2, 4, 8, 16, 32, 63, 63, 60, 61, rnd.randint(0, 63)))
        return rnd.sample(range(8), 3) + [planes, fl(k), P, flag(.8), flag(.4), flag(.8), flag(.03), fl(near), fl(far), R, R + 4]

    def areas(m):
        n = rnd.choice((0, 1, 2, 3, 15, 16, 17, 40))
        for i in range(n):
            t = P + 0x1c * i
            dw(m, t, rnd.choice((0, 1, 0x100)))
            for k in range(4): dw(m, t + 4 + 4 * k, fl(rnd.choice((rnd.uniform(-90, 90), rnd.randint(-4, 4), 0.0, float('nan') if rnd.random() < .1 else 1.0))))
            m[Q + i] = int(rnd.random() < .3)
        dw(m, R + 0x28, n); dw(m, R + 0x2c, P); dw(m, R + 0x30, Q)
        for k in range(6): dw(m, R + 0x100 + 4 * k, fl(rnd.choice((rnd.uniform(-90, 90), rnd.randint(-4, 4)))))
        m.ecx = R
        return [R + 0x100, R + 0x10c, rnd.choice((0, 1))]

    near0 = lambda: fl(rnd.choice((rnd.uniform(-90, 90), rnd.uniform(-2, 2), rnd.randint(-3, 3), 0.0)))

    def triangle(m):
        for k in range(12): dw(m, P + 4 * k, near0())
        dw(m, R + 8, rnd.choice((0, 1, 0x100)))
        for k in range(3): dw(m, R + 12 + 4 * k, P + 12 * k)
        m.ecx = R
        return [P + 36]

    def point(m):
        for k in range(16): dw(m, P + 4 * k, near0())
        for k in range(3): dw(m, Q + 4 * k, near0())
        return [Q, P, rnd.choice((R, Q, P))]

    def ball(m):
        for k in range(0, 0xd0, 4): dw(m, P + k, near0())
        dw(m, P + 0x9c, fl(rnd.uniform(0, 90))); dw(m, P + 0xa8, rnd.choice((0, 0, 1)))
        m.ecx = P
        return [near0(), near0(), near0(), fl(rnd.choice((rnd.uniform(0, 60), 1.0, 0.0))), R, R + 1]

    def view(m):
        for k in range(0, 0xd0, 4): dw(m, R + k, near0())                       # the area
        dw(m, R + 0x9c, fl(rnd.uniform(0, 120))); dw(m, R + 0xa8, rnd.choice((0, 0, 1))); dw(m, R + 0xa4, R + 0x200)
        for k in (0xac, 0xb4, 0xbc, 0xc4): dw(m, R + k, fl(rnd.uniform(-1, 1)))
        dw(m, 0x628960, R + 0x300); dw(m, R + 0x310, R + 0x400)
        for k in range(3): dw(m, R + 0x404 + 4 * k, fl(rnd.uniform(-130, -20)))
        for k in range(16): dw(m, R + 0x410 + 4 * k, fl(256.0 / (1 << k)))
        dw(m, R + 0x480, fl(5.0))
        count = [0]

        def node(level, x, z):
            at = P + 0x20 * count[0]
            count[0] += 1
            kids = level < 6 and count[0] < 300 and rnd.random() < .8
            dw(m, at, int(kids) | rnd.choice((0, 0, 1, 7)) << 16)
            dw(m, at + 8, level << 28 | (z << (14 - level)) << 14 | x << (14 - level))
            for k in range(4):
                kid = node(level + 1, 2 * x + (k & 1), 2 * z + (k >> 1)) if kids and rnd.random() < .9 else 0
                dw(m, at + 0x10 + 4 * k, kid)
            return at
        top = node(rnd.choice((0, 0, 1)), 0, 0)
        cur = Q + 4 * rnd.randint(0, 9)
        dw(m, R + 0x200, Q); dw(m, R + 0x204, cur); dw(m, R + 0x208, cur + 0x4000)
        m.ecx = R
        return [top, rnd.choice((0, 1, 1, 1, 1))]

    def matrix(m):
        for k in range(16): dw(m, P + 4 * k, near0())
        return [P, rnd.choice((2, 3, 3, 4, 4))]

    def dot(m):
        for k in range(8): dw(m, P + 4 * k, near0())
        return [P, rnd.choice((P, P + 12, P + 4))]

    def pool(m):                                    # the small blocks' lists: some empty, some of one block or two
        heap = 0x760000
        dw(m, 0x5e4fe8, heap)
        for use in (0, 1):
            s = heap - 140 * use + 0x28
            dw(m, s, 0x770000 + 0x100 * use)
            for k in range(32):
                b = 0x780000 + 0x10000 * use + 0x400 * k
                dw(m, s + 0xc + 4 * k, b if rnd.random() < .95 else 0)
                dw(m, b + 4, rnd.choice((0, b + 0x200)))
        return rnd.choice((rnd.randint(1, 256), rnd.randint(1, 256), 8, 256, 1)), rnd.choice((0, 1))

    def take(m): return list(pool(m))

    def give(m):
        n, use = pool(m)
        return [Q, n, use]

    def string(m, block=False):
        n, _ = pool(m)
        m.ecx = R
        if block:
            p = rnd.choice((Q, Q, Q, 0))
            dw(m, R, p); dw(m, R + 4, p); dw(m, R + 8, p + rnd.choice((n, n, n, 0)))
        return [n, 0]

    only = [int(a, 16) for a in sys.argv[4:]]                               # addresses: only these (one process each)
    B.set_run.argtypes = [ctypes.c_void_p]
    B.set_run(ctypes.cast(A.check_run, ctypes.c_void_p))
    bad = 0
    for addr, make, trials in ((0x4211d0, take, 900), (0x4237d0, give, 900), (0x429840, lambda m: string(m, True), 900), (0x403520, string, 900), (0x403470, lambda m: string(m)[::-1], 900), (0x53dab0, text, 900), (0x5b0730, transform, 400), (0x5398b0, matrices, 600), (0x53e2e0, length, 400), (0x54c030, clip, 3000), (0x488b50, areas, 3000), (0x486090, triangle, 3000), (0x5731e0, point, 1500), (0x47f310, ball, 3000), (0x47f400, view, 2500), (0x53a6c0, matrix, 3000), (0x532910, dot, 1500), (0x53ece0, box, 900), (0x44a220, params, 600), (0x44a580, lambda m: params(m, 3), 600), (0x53d920, search, 600), (0x53c490, lists, 400), (0x53c530, lists, 400),
                               (0x53c5d0, lambda m: lists(m, True), 400)):
        if only and addr not in only: continue
        diff = regs = ran = 0
        first = ''
        for t in range(trials):
            m = base.copy().view(Mem)
            m.ecx = None
            args = make(m)
            dw(m, STACK, RET)
            for i, v in enumerate(args): dw(m, STACK + 4 + 4 * i, v)
            res = []
            r0 = [rnd.getrandbits(32) for _ in range(8)]
            r0[4] = STACK
            if m.ecx is not None: r0[1] = m.ecx
            for dll in (A, B):
                mm = m.copy()
                r = (ctypes.c_uint32 * 8)(*r0)
                st, top = ctypes.c_double(), ctypes.c_uint32()
                k = dll.check_run(mm.ctypes.data_as(ctypes.c_void_p), addr, r, 0x900000, ctypes.byref(st), ctypes.byref(top))
                mm[STACK - 0x400:STACK] = 0
                if addr == 0x53dab0:
                    mm[STACK + 4:STACK + 24] = 0            # its arguments, which it uses as variables
                if addr == 0x403470: mm[STACK + 8:STACK + 12] = 0   # the same
                if addr in (0x47f400, 0x53a6c0):
                    mm[STACK + 4:STACK + 12] = 0
                if addr == 0x47f310:
                    mm[STACK + 4:STACK + 28] = 0            # its arguments, the same
                if addr in (0x488b50, 0x486090):
                    r[0] &= 0xff                            # the answer is AL
                if addr == 0x54c030:
                    mm[STACK + 4:STACK + 60] = 0
                    mm[0x6bc900:0x6bc910] = 0               # scratch of its colour mixing
                res.append((k, list(r), (top.value, struct.pack('<d', st.value).hex() if top.value and addr in (0x53a6c0, 0x532910) else ''), mm))
            (ka, ra, ta, ma), (kb, rb, tb, mb) = res
            if kb == -1:                        # left to the translated routine
                continue
            ran += 1
            hard = [i for i in range(8) if i not in ((0, 1, 2) if addr in (0x4237d0, 0x429840, 0x44a580, 0x54c030, 0x47f310, 0x5731e0, 0x47f400, 0x532910) or 0x53c490 <= addr <= 0x53c5d0 else (1, 2)) and rb[i] != (r0[i] if i in (3, 5, 6, 7) else ra[i])]   # those return nothing
            d = np.nonzero(ma != mb)[0]
            if ka or kb or hard or ta != tb or len(d):
                diff += 1
                first = first or 'trial %d: results %d %d, registers %s, top %s %s, memory at %s (%d bytes), args %s' % (
                    t, ka, kb, [(i, hex(ra[i]), hex(rb[i])) for i in hard], ta, tb, hex(d[0]) if len(d) else '-', len(d), [hex(a) for a in args])
            regs += ra[1:3] != rb[1:3]
        print('%x: %d trials, %d by the native, %d differ, ECX/EDX alone differ in %d %s' % (addr, trials, ran, diff, regs, first))
        bad += diff + (ran < trials // 2)
    sys.exit(bad != 0)


if __name__ == '__main__':
    main()
