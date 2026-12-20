"""Writes the table with which the port makes its program image from Verok's own files at start-up.

usage: python -I tools/image_delta.py <nfs5_baked.exe> <patch folder> [<out.c>]

The translated program runs on the bytes of nfs5_baked.exe (tools/bake_patch.py). Making that file
takes Python, unicorn and the Europe rerelease's porsche.icd, which players do not have. Instead the
port makes the same bytes from nfs5.exe and nfs5.dll of Verok's patch v1.0.6, which every player
installs, and this table: where each part of the image comes from (a run of nfs5.exe, a run of
nfs5.dll, zeros) and the bytes that come from neither (headers, the relocation table, the merged
import table, the places the bake changed). The image made is checked against the image's hash
(src/runtime/core.c), so a table that does not fit fails there, never quietly.

The table is generated beside the translated code (default _work/gen/nfs5_image_delta.c) and, like
it, is never committed: its literal bytes are part of EA's and Verok's program.

Format (little-endian): "NIDL", u32 image length, u32 nfs5.exe length, u64 nfs5.exe FNV-1a,
u32 nfs5.dll length, u64 nfs5.dll FNV-1a, then operations to the end:
  0 off len    copy from nfs5.exe        2 len bytes  literal bytes
  1 off len    copy from nfs5.dll        3 len        zeros
"""
import os
import struct
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MIN_RUN = 12                            # shorter equal runs stay in the literal (an operation costs 9 bytes)


def fnv1a64(b):
    h = 0xcbf29ce484222325
    for x in b:
        h = ((h ^ x) * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    return h


def sections(d):
    """[(va, raw, rawsize)] of a PE file"""
    pe = struct.unpack_from('<I', d, 0x3C)[0]
    if d[pe:pe + 4] != b'PE\0\0':
        raise SystemExit('not a PE file')
    n = struct.unpack_from('<H', d, pe + 6)[0]
    opt = pe + 24
    base = struct.unpack_from('<I', d, opt + 28)[0]
    first = opt + struct.unpack_from('<H', d, pe + 20)[0]
    out = []
    for i in range(n):
        va, = struct.unpack_from('<I', d, first + i * 40 + 12)
        rs, raw = struct.unpack_from('<II', d, first + i * 40 + 16)
        out.append((va, raw, rs))
    return base, out


def main():
    if len(sys.argv) not in (3, 4):
        raise SystemExit(__doc__)
    img = open(sys.argv[1], 'rb').read()
    exe = open(os.path.join(sys.argv[2], 'nfs5.exe'), 'rb').read()
    dll = open(os.path.join(sys.argv[2], 'nfs5.dll'), 'rb').read()
    out_c = sys.argv[3] if len(sys.argv) == 4 else os.path.join(ROOT, '_work', 'gen', 'nfs5_image_delta.c')
    ibase, isec = sections(img)
    ebase, esec = sections(exe)
    dbase, dsec = sections(dll)
    dll_at = 0x6D0000 - ibase           # nfs5.dll's sections sit at 0x6D0000 in the image (bake_patch.DLL_BASE)
    # src[i] = (source index, source offset) for every image byte that has a counterpart, by section
    src = [None] * len(img)
    for va, raw, rs in isec:
        match = [(0, s) for s in esec if s[0] == va] + [(1, s) for s in dsec if s[0] + dll_at == va]
        if not match or not raw:
            continue
        which, (sva, sraw, srs) = match[0]
        for k in range(min(rs, srs)):
            src[raw + k] = (which, sraw + k)
    files = (exe, dll)
    ops = bytearray()
    lit = bytearray()

    def flush_lit():
        # zeros in the literal of 32 or more become their own operation
        i = 0
        while i < len(lit):
            j = i
            while j < len(lit) and lit[j] != 0:
                j += 1
            k = j
            while k < len(lit) and lit[k] == 0:
                k += 1
            if k - j >= 32 or (k == len(lit) and k - j >= 9):
                if j > i:
                    ops.extend(struct.pack('<BI', 2, j - i) + lit[i:j])
                ops.extend(struct.pack('<BI', 3, k - j))
            elif k > i:
                ops.extend(struct.pack('<BI', 2, k - i) + lit[i:k])
            i = k
        lit.clear()

    pos = 0
    n = len(img)
    while pos < n:
        s = src[pos]
        run = 0
        if s is not None:
            which, off = s
            f = files[which]
            while (pos + run < n and src[pos + run] == (which, off + run) and off + run < len(f)
                   and f[off + run] == img[pos + run]):
                run += 1
        if run >= MIN_RUN:
            flush_lit()
            ops.extend(struct.pack('<BII', which, off, run))
            pos += run
        else:
            lit.extend(img[pos:pos + max(run, 1)])
            pos += max(run, 1)
    flush_lit()
    head = b'NIDL' + struct.pack('<IIQIQ', len(img), len(exe), fnv1a64(exe), len(dll), fnv1a64(dll))
    table = head + bytes(ops)
    # check: apply it as the runtime does
    made = bytearray()
    i = len(head)
    while i < len(table):
        op = table[i]
        if op in (0, 1):
            off, ln = struct.unpack_from('<II', table, i + 1)
            made += files[op][off:off + ln]
            i += 9
        elif op == 2:
            ln, = struct.unpack_from('<I', table, i + 1)
            made += table[i + 5:i + 5 + ln]
            i += 5 + ln
        else:
            ln, = struct.unpack_from('<I', table, i + 1)
            made += bytes(ln)
            i += 5
    if bytes(made) != img:
        raise SystemExit('the table does not make the image')
    with open(out_c, 'w', newline='\n') as f:
        f.write('/* Generated by tools/image_delta.py: how the program image is made from Verok\'s nfs5.exe and\n'
                ' * nfs5.dll (src/runtime/core.c). Part of EA\'s and Verok\'s program: never commit or share. */\n')
        f.write('const unsigned int nfs5_image_delta_len = %d;\n' % len(table))
        f.write('const unsigned char nfs5_image_delta[] = {\n')
        for k in range(0, len(table), 24):
            f.write(','.join(str(b) for b in table[k:k + 24]) + ',\n')
        f.write('};\n')
    print('image %d bytes from nfs5.exe (%d) and nfs5.dll (%d): table %d bytes -> %s' %
          (len(img), len(exe), len(dll), len(table), out_c))


if __name__ == '__main__':
    main()
