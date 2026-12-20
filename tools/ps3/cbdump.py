"""Decode the RSX command buffer the PS3 build saves when the RSX stops (USER/cb.bin, gfx_ps3.c rsx_stuck).

  python -I tools/ps3/cbdump.py cb.bin [FROM_OFFSET]

Prints the labels the renderer wrote (value, offset after it), then walks the commands from the offset of
the last label the RSX reached (or FROM_OFFSET) to the put pointer, one line per header, and flags anything
that is not a plain increasing/non-increasing method (jumps, calls, returns, odd headers).
"""
import struct
import sys


def main():
    d = open(sys.argv[1], 'rb').read()
    magic, base, begin, cur = struct.unpack_from('>4I', d, 0)
    if magic != 0x43424455:
        raise SystemExit('not a command buffer dump')
    labels = [struct.unpack_from('>2I', d, 16 + 8 * i) for i in range(64)]
    cb = d[16 + 64 * 8:]
    print('IO base %05x, begin %05x, current %05x' % (base, begin, cur))
    for v, at in labels:
        if at:
            print('  label %s %u written up to %05x' % ('254' if v >> 31 else '255', v & 0x7fffffff, at))
    start = int(sys.argv[2], 16) if len(sys.argv) > 2 else begin
    o = start
    while o < cur:
        w = struct.unpack_from('>I', cb, o)[0]
        if w == 0:
            o += 4
            continue
        if w & 0xe0000003 == 0x20000000:
            print('%05x: %08x  OLD JUMP to %05x  <-- check' % (o, w, w & 0x1ffffffc))
            o += 4
            continue
        if w & 3 == 1:
            print('%05x: %08x  JUMP to %05x  <-- check' % (o, w, w & 0xfffffffc))
            o += 4
            continue
        if w & 3 == 2:
            print('%05x: %08x  CALL %05x  <-- check' % (o, w, w & 0xfffffffc))
            o += 4
            continue
        if w == 0x00020000:
            print('%05x: %08x  RETURN  <-- check' % (o, w))
            o += 4
            continue
        count = (w >> 18) & 0x7ff
        method = w & 0x1ffc
        sub = (w >> 13) & 7
        flags = w & 0xe0030003
        args = [struct.unpack_from('>I', cb, o + 4 + 4 * i)[0] for i in range(min(count, 6))]
        note = '' if flags in (0, 0x40000000) else '  <-- odd header bits %08x' % flags
        print('%05x: %08x  sub %d method %04x x%d%s %s%s' % (o, w, sub, method, count, ' (non-inc)' if w & 0x40000000 else '',
                                                        ' '.join('%08x' % a for a in args), ' ...' if count > 6 else '') + note)
        o += 4 + 4 * count


if __name__ == '__main__':
    main()
