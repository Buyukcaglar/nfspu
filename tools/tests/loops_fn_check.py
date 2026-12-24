"""The loop helpers that work on a routine's own frame (native_fast.c: x86_light_loop, x86_plane_loop, x86_tris_loop,
x86_tricopy_loop), checked through the routines around them: the same made-up data through a translation without the
helpers and one with them; all memory but the stack must agree, and the registers a caller reads.

  python -I tools/tests/loops_fn_check.py IMAGE OLD_DLL NEW_DLL [ADDRESS...]     (DLLs as for lift_check.py)"""
import ctypes, os, random, struct, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from native_fast_check import pe_sections, fl, STACK, RET

S, H = 0x720000, 0x740000                       # the drawing state; everything else made up


def main():
    base = pe_sections(sys.argv[1])
    dlls = [ctypes.CDLL(os.path.abspath(p)) for p in sys.argv[2:4]]
    rnd = random.Random(int(os.environ.get('SEED', 11)))
    dw = lambda m, a, v: m.__setitem__(slice(a, a + 4), np.frombuffer(struct.pack('<I', v & 0xFFFFFFFF), np.uint8))
    num = lambda: fl(rnd.choice((rnd.uniform(-50, 50), rnd.uniform(-1, 1), rnd.uniform(-1, 1), rnd.randint(-3, 3), -0.0)))
    unit = lambda: fl(rnd.uniform(0, 1.3))

    def floats(m, a, n, f=num):
        m[a:a + 4 * n] = np.frombuffer(struct.pack('<%dI' % n, *[f() for _ in range(n)]), np.uint8)

    def state(m, count, flags, per):
        dw(m, 0x69e0d4, S)
        floats(m, S + 0x434, 8 * count + 8)
        for a, v in ((0, H), (4, count), (0x117e4, flags), (0x20, per), (0x1c, 0)): dw(m, S + a, v)
        for a in (H + 4, H + 0x60): dw(m, a, H + 0x800)             # its matrices
        floats(m, H + 0x800, 16)
        floats(m, H + 0x1f0, 4); floats(m, H + 0xcc, 6)

    def lists(m, objs):                                             # the object's three lists -> their data
        for i, (at, size) in enumerate(objs):
            o = H + 0x1000 + 0x40 * i
            dw(m, H + 0x1200 + 4 * i, o if at else 0)
            k = rnd.randint(0, 3)
            dw(m, o + 0x20, H + 0x1300 + 0x10 * i); dw(m, o + 0x1c, k); dw(m, H + 0x1308 + 0x10 * i, H + 0x1400 + 0x40 * i)
            dw(m, H + 0x1400 + 0x40 * i + 8 * k, size); dw(m, H + 0x1404 + 0x40 * i + 8 * k, at)
        dw(m, H + 0x28, H + 0x1200); dw(m, H + 0x2c, 3)

    def light(m):
        per = rnd.choice((1, 3, 3, 4))
        count, known = per * rnd.randint(1, 30), rnd.choice((1, 7, 8, 9, 40, 256))
        state(m, count, rnd.choice((0, 0, 1, 0x100, 0x800000)), per)
        listed = rnd.random() < .7
        lists(m, ((H + 0x2000, 16 * known), (H + 0x2000, 16 * known), (H + 0x4000 if listed else 0, count)))
        floats(m, H + 0x2000, 4 * max(known, count))
        for i in range(count):
            m[H + 0x4000 + i] = rnd.randrange(known)
            if i % per == 0: dw(m, S + 0x11000 + 8 * (i // per), rnd.choice((0, 0, 0, 1, 0x3c03)))
        dw(m, H + 0x14, rnd.choice((32, 32, 20)))
        dw(m, 0x613de8, rnd.randint(0, 9))
        for i in range(256): dw(m, 0x611618 + 8 * i, rnd.randint(0, 9)); dw(m, 0x61161c + 8 * i, rnd.getrandbits(32))
        dw(m, 0x6115cc, H + 0x5000); floats(m, H + 0x5000, 80, unit)
        floats(m, H + 0x5048, 3)
        dw(m, H + 0x6004, H + 0x6100); dw(m, H + 0x6100, unit()); dw(m, H + 0x6104, fl(rnd.choice((0.0, 1.0, 1.0, .7, 2.0)))); dw(m, H + 0x6108, rnd.randint(0, 2))
        return H, [H + 0x6000, 0]

    def planes(m):
        per = rnd.choice((1, 2, 3, 4))
        count = 12 * rnd.randint(1, 12)
        state(m, count, rnd.choice((0, 0, 0, 0x100)), per)
        lists(m, ((H + 0x2000, 16 * 256), (H + 0x8000, 16 * count), (0, 0)))
        floats(m, H + 0x8000, 4 * count)
        for i in range(count): m[H + 0x4000 + i] = rnd.randrange(256)
        dw(m, H + 0x14, 32)
        m[0x619761] = 0
        for i, v in enumerate((rnd.randint(0, 9), 256, H + 0x2000, H + 0xa000, H + 0xc000, rnd.choice((8, 9, 10)))): dw(m, 0x613e10 + 4 * i, v)
        floats(m, H + 0xa000, 1024)
        for i in range(256): dw(m, H + 0xc000 + 4 * i, rnd.choice((0, 0, 0, 1, 2, 0x3c03, 0x30)))
        dw(m, 0x69ed0c, H + 0x7000); dw(m, H + 0x7000, H + 0x7010); dw(m, H + 0x7024, H)
        if rnd.random() < .5:                                       # a matrix without a turn
            for i in (0, 5, 10): dw(m, H + 0x800 + 4 * i, 0x3f800000)
        dw(m, 0x628130, H + 0x7100); dw(m, H + 0x7110, H + 0x7200); floats(m, H + 0x730c, 3)
        dw(m, H + 0x6004, H + 0x4000)
        return H, [H + 0x6000, 0]

    def tris(m):
        n = rnd.randint(1, 30)
        wide = rnd.random() < .5
        flags = rnd.getrandbits(8) & 0xfa | rnd.choice((0, 8, 8, 8)) | (0 if wide else 0x20000) | rnd.choice((0, 0, 0, 0, 0x100))
        state(m, 3 * n, flags, 3)
        for a, v in ((0x117ec, 0), (0x11810, 0), (0x117e8, fl(1.0)), (0x24, fl(1.0)), (0x28, fl(500.0)), (0x1180c, num()), (0x11808, 0), (0x10c04, 0), (0x11824, 8)): dw(m, S + a, v)
        floats(m, S + 0x2c, 6)
        some = rnd.random() < .5
        for i in range(n): dw(m, S + 0x11000 + 8 * i, rnd.choice((0, 0, 0, 1))); dw(m, S + 0x11004 + 8 * i, rnd.choice((0, 0, 0, 1, 2, 16, 32)) if some else 0)
        for i in range(0x140): dw(m, 0x6bc400 + 4 * i, num())
        dw(m, 0x69ed0c, H + 0x7000); dw(m, H + 0x7004, H + 0x7400); m[0x5de6b8] = 0
        dw(m, 0x6bd97c, 0x447870); dw(m, 0x6bd9ac, 0x447860)        # drawing: routines that do nothing
        m[H + 0xa000:H + 0xc000] = np.frombuffer(rnd.randbytes(0x2000), np.uint8)
        have = [rnd.choice((0, a)) for a in (H + 0xa000, H + 0xa800, H + 0xb000)]
        return S, have + [rnd.choice((0, 1)) for _ in range(3)]

    only = [int(a, 16) for a in sys.argv[4:]]
    bad = 0
    for addr, make, trials in ((0x446530, light, 4000), (0x449390, planes, 3000), (0x543ae0, tris, 4000)):
        if only and addr not in only: continue
        trials = int(os.environ.get('TRIALS', trials))              # split over processes: SEED, TRIALS
        diff = gave_up = 0
        first = ''
        for t in range(trials):
            m = base.copy()
            this, args = make(m)
            dw(m, STACK, RET)
            for i, v in enumerate(args): dw(m, STACK + 4 + 4 * i, v)
            r0 = [rnd.getrandbits(32) for _ in range(8)]
            r0[1], r0[4] = this, STACK
            res = []
            for dll in dlls:
                mm = m.copy()
                r = (ctypes.c_uint32 * 8)(*r0)
                st, top = ctypes.c_double(), ctypes.c_uint32()
                k = dll.check_run(mm.ctypes.data_as(ctypes.c_void_p), addr, r, 0x900000, ctypes.byref(st), ctypes.byref(top))
                mm[STACK - 0x8000:STACK + 0x40] = 0
                mm[0x6bc900:0x6bc910] = 0           # scratch of the clipping routine, which has a native of its own
                res.append((k, [0 if addr == 0x543ae0 else r[0], r[4]], top.value, mm))
            (ka, ra, ta, ma), (kb, rb, tb, mb) = res
            if ka and ka == kb:
                gave_up += 1
                at = ctypes.c_uint32()
                dlls[0].check_what(ctypes.byref(at))
                first = first or 'gave up: %d at %x' % (ka, at.value)
                continue
            d = np.nonzero(ma != mb)[0]
            if ka != kb or ra != rb or ta != tb or len(d):
                if not diff and os.environ.get('SHOW'):
                    for a in d[:16:4]: print(hex(a), *(x[a & ~3:(a & ~3) + 4].tobytes()[::-1].hex() for x in (base, ma, mb)))
                    print('state', *(hex(struct.unpack_from('<I', m, a)[0]) for a in (S + 4, S + 0x20, S + 0x117e4, H + 0x14, 0x613de8, H + 0x1208)))
                if not diff: first = 'trial %d: results %d %d, registers %s %s, memory at %s (%d bytes)' % (t, ka, kb, [hex(x) for x in ra], [hex(x) for x in rb], hex(d[0]) if len(d) else '-', len(d))
                diff += 1
        print('%x: %d trials, %d could not run, %d differ %s' % (addr, trials, gave_up, diff, first), flush=True)
        bad += diff + (gave_up > trials // 5)
    sys.exit(bad != 0)


if __name__ == '__main__':
    main()
