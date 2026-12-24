"""Check the translation against a CPU emulator: every lifted function runs on random registers and
memory, once in unicorn (the original machine code) and once as translated C; the registers its
callers read, the memory it wrote (outside its stack) and the top of the x87 stack must agree.

  python -I tools/tests/lift_check.py IMAGE GEN_DIR LIFT_DLL [--trials 12] [--jobs 12] [--only ADDR]

A trial counts only when the original returns without touching memory outside the test's window,
calling Windows or running very long. Needs numpy and unicorn. The DLL: lift_shim.c with all lifted
objects (see ROADMAP, section 3).
"""
import argparse
import ctypes
import glob
import os
import random
import re
import struct
import subprocess
import sys
import tempfile

WIN = 0x400000
DATA, STACK_LO, STACK, TEB, RET, TOP = 0x700000, 0x880000, 0x8F0000, 0x900000, 0x901000, 0x910000
MAXINS = 60000


def load(path):
    b = open(path, 'rb').read()
    pe = struct.unpack_from('<I', b, 60)[0]
    n, osz = struct.unpack_from('<H', b, pe + 6)[0], struct.unpack_from('<H', b, pe + 20)[0]
    base = struct.unpack_from('<I', b, pe + 24 + 28)[0]
    out = bytearray(TOP - WIN)
    secs = []
    for k in range(n):
        s = pe + 24 + osz + 40 * k
        vs, va, rs, ro = struct.unpack_from('<4I', b, s + 8)
        out[base + va - WIN:base + va - WIN + rs] = b[ro:ro + rs]
        secs.append((base + va, vs))
    imp = struct.unpack_from('<I', b, pe + 24 + 96 + 8)[0]
    at = base + imp - WIN
    while True:
        ilt, _, _, nm, ft = struct.unpack_from('<5I', out, at)
        if not ft:
            break
        k = 0
        while struct.unpack_from('<I', out, base + ilt - WIN + 4 * k)[0]:
            struct.pack_into('<I', out, base + ft - WIN + 4 * k, 0xF0000000)     # any import call ends the trial
            k += 1
        at += 20
    return out


def value(rnd):
    k = rnd.random()
    if k < 0.45:
        return DATA + (rnd.randrange(0x100000) & ~3)
    if k < 0.65:
        return rnd.choice((0, 1, 2, 3, 4, 7, 8, 16, 31, 32, 100, 255, 256, 0xFFFFFFFF, 0xFFFFFFFE, rnd.randrange(2000)))
    if k < 0.9:
        return struct.unpack('<I', struct.pack('<f', rnd.choice((0.0, 1.0, -1.0, 0.5, rnd.uniform(-1, 1), rnd.uniform(-500, 500), rnd.uniform(-1e6, 1e6)))))[0]
    return rnd.getrandbits(32)


def masks(gen):
    """per function: registers every return stores, and those proved unchanged"""
    out = {}
    for f in glob.glob(os.path.join(gen, 'nfs5_*.c')):
        cur = None
        for line in open(f, encoding='utf8'):
            m = re.match(r'uint32_t nfs5_([0-9a-f]{8})_r\(', line)
            if m:
                cur = int(m.group(1), 16)
                out[cur] = [0xFF, 0xFF, 0]
            elif re.match(r'void nfs5_[0-9a-f]{8}(_lifted)?\(', line):
                wrap = 0                        # the wrapper: what it puts back in the Cpu besides
            elif cur and line.startswith('    c->r[') and 'wrap' in dir():
                wrap |= 1 << int(line[9])
                out[cur][0] |= wrap
            elif cur:
                for m in re.finditer(r'X86_RETR\(0x[0-9a-f]+, (0x[0-9a-f]+), (0x[0-9a-f]+), \d+\)', line):
                    out[cur][0] &= int(m.group(1), 16)
                    out[cur][1] &= int(m.group(2), 16)
                    out[cur][2] = 1
                if 'X86_TAILR(' in line:
                    out[cur][2] = 2
    return out


def worker(a):
    import numpy as np
    import unicorn as uc
    import unicorn.x86_const as ux
    os.add_dll_directory(r'C:\msys64\ucrt64\bin')
    dll = ctypes.CDLL(a.dll)
    k32 = ctypes.windll.kernel32
    k32.VirtualAlloc.restype = ctypes.c_void_p
    k32.VirtualAlloc.argtypes = (ctypes.c_void_p, ctypes.c_size_t, ctypes.c_uint, ctypes.c_uint)
    host = k32.VirtualAlloc(None, 1 << 32, 0x2000, 1)
    k32.VirtualAlloc(host + WIN, TOP - WIN, 0x1000, 4)
    size = TOP - WIN
    cm = np.frombuffer((ctypes.c_uint8 * size).from_address(host + WIN), dtype=np.uint32)
    um = np.zeros(size // 4, dtype=np.uint32)
    base = np.frombuffer(bytes(load(a.image)), dtype=np.uint32).copy()
    rnd = random.Random(5)
    for i in range((DATA - WIN) // 4, (STACK_LO - WIN) // 4):
        base[i] = value(rnd)
    cm[:] = base
    um[:] = base
    m = uc.Uc(uc.UC_ARCH_X86, uc.UC_MODE_32)
    m.mem_map_ptr(WIN, size, uc.UC_PROT_ALL, um.ctypes.data_as(ctypes.c_void_p))
    regs = [ux.UC_X86_REG_EAX, ux.UC_X86_REG_ECX, ux.UC_X86_REG_EDX, ux.UC_X86_REG_EBX, ux.UC_X86_REG_ESP, ux.UC_X86_REG_EBP,
            ux.UC_X86_REG_ESI, ux.UC_X86_REG_EDI]
    mk = masks(a.gen)
    s0, s1 = (STACK_LO - WIN) // 4, (TEB - WIN) // 4
    run = dll.check_run
    run.argtypes = (ctypes.c_void_p, ctypes.c_uint32, ctypes.c_void_p, ctypes.c_uint32, ctypes.c_void_p, ctypes.c_void_p)
    dll.check_what.restype = ctypes.c_char_p
    n = dll.check_count()
    out = open(a.out, 'a', buffering=1)
    for i in range(a.start, n, a.step):
        addr = dll.check_addr(i)
        if a.only and addr != a.only:
            continue
        ret_m, pres, kind = mk.get(addr, [0, 0, 0])
        rnd = random.Random(addr)
        good = bad = 0
        note = ''
        for t in range(a.trials):
            r = [value(rnd) for _ in range(8)]
            r[4] = STACK
            stack = [value(rnd) for _ in range(64)]
            um[(STACK - WIN) // 4:(STACK - WIN) // 4 + 65] = [RET] + stack
            cm[(STACK - WIN) // 4:(STACK - WIN) // 4 + 65] = [RET] + stack
            for q, v in zip(regs, r):
                m.reg_write(q, v)
            m.reg_write(ux.UC_X86_REG_EFLAGS, 2)
            m.reg_write(ux.UC_X86_REG_FPCW, 0x27F)
            m.reg_write(ux.UC_X86_REG_FPSW, 0)
            m.reg_write(ux.UC_X86_REG_FPTAG, 0xFFFF)
            m.reg_write(ux.UC_X86_REG_FS_BASE, TEB)
            ok = True
            try:
                m.emu_start(addr, RET, count=MAXINS)
                ok = m.reg_read(ux.UC_X86_REG_EIP) == RET
            except uc.UcError:
                ok = False
            if ok:
                out.write('TRY %x %d\n' % (addr, t))
                rr = (ctypes.c_uint32 * 8)(*r)
                st, top = ctypes.c_double(), ctypes.c_uint32()
                k = run(host, addr, rr, TEB, ctypes.byref(st), ctypes.byref(top))
                err = []
                if k in (2, 5, 6, 3):
                    at = ctypes.c_uint32()
                    w = dll.check_what(ctypes.byref(at))
                    err.append('stopped %d at %x %s' % (k, at.value, w.decode() if k == 2 else ''))
                elif k == 0:
                    for j in range(8):
                        u = m.reg_read(regs[j])
                        if (ret_m >> j & 1 or j == 4) and kind == 1 and u != rr[j]:
                            err.append('r%d %08x want %08x' % (j, rr[j], u))
                        if kind == 1 and pres >> j & 1 and j != 4 and u != r[j]:
                            err.append('r%d not preserved' % j)
                    sw = m.reg_read(ux.UC_X86_REG_FPSW) >> 11 & 7
                    if sw != top.value:
                        err.append('x87 top %d want %d' % (top.value, sw))
                    elif sw:
                        mant, ex = m.reg_read(ux.UC_X86_REG_FP0 + sw)
                        want = ((-1) ** (ex >> 15)) * float(mant) * 2.0 ** ((ex & 0x7FFF) - 16383 - 63) if 0 < ex & 0x7FFF < 17000 else None
                        if want is not None and want != st.value and abs(want - st.value) > abs(want) * a.tol:
                            err.append('st0 %r want %r' % (st.value, want))
                    d = np.flatnonzero(um != cm)
                    d = d[(d < s0) | (d >= s1)]
                    for q in d[:4]:
                        fa, fb = struct.unpack('<2f', struct.pack('<2I', int(cm[q]), int(um[q])))
                        if len(d) < 400 and abs(fa - fb) <= abs(fb) * a.tol and fb:
                            continue
                        err.append('[%x] %08x want %08x' % (WIN + 4 * q, cm[q], um[q]))
                if k != 4:
                    good += 1
                if err:
                    bad += 1
                    note = note or 'trial %d: ' % t + '; '.join(err[:5])
            for x in (um, cm):
                d = np.flatnonzero(x != base)
                x[d] = base[d]
        out.write('DONE %x %d %d %s\n' % (addr, good, bad, note))
    out.write('END\n')


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('image')
    ap.add_argument('gen')
    ap.add_argument('dll')
    ap.add_argument('--trials', type=int, default=12)
    ap.add_argument('--jobs', type=int, default=12)
    ap.add_argument('--only', type=lambda s: int(s, 16), default=0)
    ap.add_argument('--tol', type=float, default=0.0)
    ap.add_argument('--start', type=int, default=-1)
    ap.add_argument('--step', type=int, default=1)
    ap.add_argument('--out', default='')
    a = ap.parse_args()
    if a.start >= 0:
        return worker(a)
    tmp = tempfile.mkdtemp()
    jobs = 1 if a.only else a.jobs
    state = [{'first': j, 'next': j, 'out': os.path.join(tmp, '%d.txt' % j)} for j in range(jobs)]
    crashed = []

    def start(s):
        s['p'] = subprocess.Popen([sys.executable, '-I', os.path.abspath(__file__), a.image, a.gen, a.dll, '--trials', str(a.trials),
                                   '--only', '%x' % a.only, '--tol', str(a.tol), '--start', str(s['next']), '--step', str(jobs), '--out', s['out']])
    for s in state:
        start(s)
    while state:
        for s in list(state):
            try:
                s['p'].wait(1)
            except subprocess.TimeoutExpired:
                size = os.path.getsize(s['out']) if os.path.exists(s['out']) else 0
                if size != s.get('size'):
                    s['size'], s['idle'] = size, 0
                else:
                    s['idle'] = s.get('idle', 0) + 1
                    if s['idle'] * len(state) > 60 and size:
                        s['p'].kill()
                continue
            lines = open(s['out']).read().split('\n')
            if 'END' in lines:
                state.remove(s)
                continue
            last = [x for x in lines if x.startswith('TRY')]
            done = sum(x.startswith('DONE') for x in lines)
            if not last:
                raise SystemExit('a worker failed before its first trial')
            crashed.append((s, last[-1]))
            s['crash'] = s.get('crash', 0) + 1
            s['next'] = s['first'] + (done + s['crash']) * jobs
            start(s)
    good = tried = 0
    bad = []
    for j in range(jobs):
        for x in open(os.path.join(tmp, '%d.txt' % j)):
            if x.startswith('DONE'):
                _, ad, g, b, note = x.rstrip('\n').split(' ', 4)
                tried += int(g) > 0
                good += int(g)
                if int(b):
                    bad.append('%s: %s of %s trials differ: %s' % (ad, b, g, note))
    for _, c in crashed:
        bad.append('%s: the translation crashed or hung (trial %s)' % tuple(c.split()[1:]))
    print('\n'.join(sorted(bad)))
    print('%d functions compared in %d trials, %d differ' % (tried + len(crashed), good, len(bad)))


if __name__ == '__main__':
    main()
