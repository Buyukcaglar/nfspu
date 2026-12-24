"""Load-hit-store candidates in a PS3 build: a stack slot stored and read again within a few instructions.

usage: python tools/ps3/stalls.py BUILD.elf [WINDOW] NAME...     (NAME: a function, or a prefix ending in *)

The PPU stalls some 40 cycles when it loads what it has just stored, and the compiler can cause that where the
source shows nothing (small arrays, vec_splat, moves between register files). Straight-line distance only: a store
and a load on different paths may be listed, and a loop's last store and first load are not. ppu-objdump runs in WSL.
"""
import os
import re
import subprocess
import sys

NM = os.environ.get('LLVM_NM', 'C:/Program Files/LLVM/bin/llvm-nm.exe')
OBJDUMP = os.environ.get('NFS5_PPU_OBJDUMP', '/usr/local/ps3dev/ppu/bin/powerpc64-ps3-elf-objdump')
SIZE = {'stb': 1, 'sth': 2, 'stw': 4, 'std': 8, 'stfs': 4, 'stfd': 8, 'stvx': 16, 'stvewx': 4,
        'lbz': 1, 'lhz': 2, 'lha': 2, 'lwz': 4, 'lwa': 4, 'ld': 8, 'lfs': 4, 'lfd': 8, 'lvx': 16, 'lvewx': 4}


def slot(op, args, const):
    """(offset, size) of a stack access, or None"""
    m = re.match(r'[^,]+,(-?\d+)\(r1\)$', args)
    if m:
        return int(m[1]), SIZE[op]
    m = re.match(r'[^,]+,r1,(r\d+)$', args)
    if m and m[1] in const:
        return const[m[1]], SIZE[op]
    return None


def scan(lines, window):
    const, stores, out = {}, [], []
    for i, (addr, op, args) in enumerate(lines):
        base = op[:-1] if op.endswith('u') and op[:-1] in SIZE else op
        if base in SIZE:
            s = slot(base, args, const)
            if s and base.startswith('st'):
                stores.append((i, s, addr, op, args))
            elif s:
                hit = [t for t in stores if i - t[0] <= window and t[1][0] < s[0] + s[1] and s[0] < t[1][0] + t[1][1]]
                if hit:
                    out.append((i - hit[-1][0], hit[-1][2:], (addr, op, args)))
        m = re.match(r'(r\d+),(-?\d+)$', args)
        if op == 'li' and m:
            const[m[1]] = int(m[2])
        elif not op.startswith('st') and re.match(r'r\d+\b', args):
            const.pop(args.split(',')[0], None)
    return out


def main():
    a = sys.argv[1:]
    elf = os.path.abspath(a.pop(0))
    window = int(a.pop(0)) if a and a[0].isdigit() else 24
    syms = []
    for l in subprocess.run([NM, '-S', '--defined-only', elf], capture_output=True, text=True).stdout.splitlines():
        p = l.split()
        if len(p) == 4 and p[3].startswith('.') and any(p[3][1:] == n or (n.endswith('*') and p[3][1:].startswith(n[:-1])) for n in a):
            syms.append((int(p[0], 16), int(p[1], 16), p[3][1:]))
    w = '/mnt/' + elf[0].lower() + elf[2:].replace('\\', '/')
    for start, size, name in sorted(set(syms)):
        t = subprocess.run(['wsl', '-e', OBJDUMP, '-d', '--no-show-raw-insn', '-Mcell', '--start-address=%d' % start,
                            '--stop-address=%d' % (start + size), w], capture_output=True, text=True).stdout
        lines = [(m[1], m[2], m[3].split()[0] if m[3] else '') for m in re.finditer(r'^\s*([0-9a-f]+):\t(\S+)[ \t]*([^\n]*)', t, re.M)]
        hits = scan(lines, window)
        print('%-28s %5d instructions, %3d store-then-load pairs' % (name, len(lines), len(hits)))
        for d, s, l in hits[:int(os.environ.get('SHOW', '12'))]:
            print('    %3d apart: %s %s %-22s -> %s %s %s' % ((d,) + s + l))


main()
