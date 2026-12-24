"""Which translated routines ask for their next code lines when they start (x86_trace.h: X86_CODE_PF).

  python -I tools/ps3/codepf.py ELF PROF_CSV GEN_DIR [MOST_CALLS_A_FRAME]

A race frame runs through about 1 MB of code, twice the PPU's L2 cache, most of it in routines called a few
times: each new line is a wait for memory. Those routines (calls a frame from USER/prof, sizes from the ELF)
get up to 8 dcbt for the lines after their first. Writes GEN_DIR/nfs5_codepf.h, a macro for every routine."""
import re
import subprocess
import sys


def main():
    elf, prof, gen = sys.argv[1:4]
    most = float(sys.argv[4]) if len(sys.argv) > 4 else 10
    p = elf.replace('\\', '/')
    p = '/mnt/' + p[0].lower() + p[2:]
    out = subprocess.run(['wsl', '-e', '/usr/local/ps3dev/ppu/bin/powerpc64-ps3-elf-nm', '-S', '--defined-only', p],
                         capture_output=True, text=True, check=True).stdout
    size = {}
    for m in re.finditer(r'^\w+ (\w+) \w \.?nfs5_([0-9a-f]{8})(?:_r|_lifted_r|_lifted)?$', out, re.M):
        a = int(m[2], 16)
        size[a] = max(size.get(a, 0), int(m[1], 16))
    text = open(prof).read()
    frames = int(re.search(r'race frames (\d+)', text)[1])
    lines, n, total = [], 0, 0
    calls = {int(r[0], 16): int(r[3]) / frames for r in (l.split(',') for l in text.split('\n')) if len(r) == 9 and r[0] != 'function'}
    entries = set()
    import glob
    for f in glob.glob(gen + '/nfs5_*.c'):
        entries.update(int(x, 16) for x in re.findall(r'X86_ENTERR\(0x([0-9a-f]+)u\)', open(f).read()))
    for a in sorted(entries):
        k = min(8, (size.get(a, 0) + 127) // 128 - 1) if .3 <= calls.get(a, 0) <= most else 0
        n += k > 0
        total += max(k, 0)
        lines.append('#define X86_PF_0x%xu%s\n' % (a, ' x86_code_pf(%d);' % k if k > 0 else ''))
    open(gen + '/nfs5_codepf.h', 'w', newline='\n').write('/* tools/ps3/codepf.py */\n' + ''.join(lines))
    print('%d routines of %d ask for %d lines (%d KB)' % (n, len(entries), total, total // 8))


if __name__ == '__main__':
    main()
