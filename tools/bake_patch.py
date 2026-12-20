"""Makes one self-contained, liftable image out of Verok's patch v1.0.6 for Porsche Unleashed.

usage: python -I tools/bake_patch.py <patch folder> <disc icd for relocations> <out.exe> [--set Key=Value ...]

Verok's nfs5.exe is a readable program, but two things stand between it and the lifter:
- its relocation table was dropped. The same table is stored, unencrypted, in the Europe rerelease's
  porsche.icd, which has the same layout; it is used only after every site is checked against nfs5.exe.
- nfs5.dll changes the program's code in memory when it is loaded, as nfs5.ini says. Its DllMain is emulated
  here (unicorn, every Windows call answered below; nothing runs on the host), and the changes are kept.

The output holds nfs5.exe with those changes, nfs5.dll as three more sections behind it, and one
relocation table for both. It is EA's and Verok's program: never commit or distribute it.
"""
import argparse
import hashlib
import os
import struct
import sys

import pefile
import unicorn as uc
import unicorn.x86_const as ux

EXE_SHA = 'c318af393d4c2b7071a820ca3d69e956bbd94769b6e5c2e3e49f498ecbc94906'
DLL_SHA = 'f24b5c82404f403645e5bc3e52d47e4dd6d19bd92613c243ac31bea285fce758'
ICD_SHA_START = 'd29edd107352'
DLL_BASE = 0x6D0000                      # nfs5.dll moves from 0x10000000 to right behind the program (console memory)
READER = 0x22B0                          # nfs5.dll: reads nfs5.ini, argument: its module handle
STUBS, STACK, TEB, RET = 0x70000000, 0x7E000000, 0x7F000000, 0x7FFF0000
SETTINGS = {'Language': 'english', 'ThrashDriver': 'native', 'WindowedMode': '0', 'SingleProcAffinity': '0', 'CpuLimit': '0',
            'NoErrorReporting': '1', 'NoMovies': '0', 'Fog': '1', 'Filtering': '1', 'CarControl': '0', 'File': 'nativea.dll',
            'Type': 'D3D'}


# Two settings change code that later cannot change (NoMovies, CarControl). The program is made with both off,
# and these branches test a switch instead, which the runtime sets from nfs5.ini (win_kernel.c): (switch, place,
# bytes replaced, code in free space behind nfs5.dll's own; 'on' jumps if the switch is on)
STUB_AT, SWITCH_AT = 0x6D4F00, 0x6D6FF0
BRANCHES = [
    (0, 0x4DD611, 5, [('on', 0x4DD70B), bytes.fromhex('6a026a1068e0010000'), ('jmp', 0x4DD61A)]),
    (1, 0x49DD45, 9, [('on', 0x49DD4E), bytes.fromhex('83b9500b000002'), ('jge', 0x49DD56), ('jmp', 0x49DD4E)]),
]


# The menus run in 640x480 and races in the display's own resolution, the only choice the port offers: the list of
# screen sizes takes modes wider than 640, not "640 or wider" (setge dl -> setg dl)
BYTES = [(0x44E7C1, bytes.fromhex('0f9dc2'), bytes.fromhex('0f9fc2')),
         # start-up: the program checks that 128 MB can be allocated (and frees it again), though a race
         # needs under 60 MB; the consoles' guest memory is smaller, so it checks for 16 MB
         (0x4B6A5D, bytes.fromhex('c744241000000008'), bytes.fromhex('c744241000000001'))]


def branches(emu):
    """adds the two branches; returns the addresses that need a relocation"""
    at, sites = STUB_AT, []
    for k, place, n, parts in BRANCHES:
        code = b''
        for p in parts:
            if isinstance(p, bytes):
                code += p
                continue
            if p[0] == 'on':
                sites.append(at + len(code) + 2)
                code += b'\x83\x3d' + struct.pack('<IB', SWITCH_AT + 4 * k, 0)
            op = {'on': b'\x0f\x85', 'jge': b'\x0f\x8d', 'jmp': b'\xe9'}[p[0]]
            code += op + struct.pack('<i', p[1] - (at + len(code) + len(op) + 4))
        if any(emu.m.mem_read(at, len(code))) or any(emu.m.mem_read(SWITCH_AT, 16)):
            raise SystemExit('the space behind nfs5.dll is in use')
        emu.m.mem_write(at, code)
        emu.m.mem_write(place, (b'\xe9' + struct.pack('<i', at - place - 5)).ljust(n, b'\x90'))
        emu.ranges.add((place, n))
        at += 0x40
    for place, old, code in BYTES:
        if bytes(emu.m.mem_read(place, len(old))) != old:
            raise SystemExit('unexpected code at %#x' % place)
        emu.m.mem_write(place, code)
        emu.ranges.add((place, len(old)))
    return sites


def relocs(pe):
    return {e.rva for b in getattr(pe, 'DIRECTORY_ENTRY_BASERELOC', []) for e in b.entries if e.type == 3}


def check(path, sha):
    h = hashlib.sha256(open(path, 'rb').read()).hexdigest()
    if not h.startswith(sha):
        raise SystemExit('%s is not the expected file (SHA-256 %s)' % (path, h))


class Emu:
    """Just enough Windows for nfs5.dll's DllMain. Unknown calls stop it."""

    ARGS = {'VirtualProtect': 4, 'GetModuleFileNameA': 3, 'GetPrivateProfileIntA': 4, 'GetPrivateProfileStringA': 6,
            'GetModuleHandleA': 1, 'GetProcAddress': 2, 'SetErrorMode': 1, 'SetEnvironmentVariableA': 2, 'GetCurrentProcess': 0,
            'GetCurrentThread': 0, 'CreateFileA': 7, 'CloseHandle': 1, 'SetProcessAffinityMask': 2, 'GetDesktopWindow': 0,
            'GetWindowRect': 2, 'GetClientRect': 2, 'QueryPerformanceFrequency': 1, 'QueryPerformanceCounter': 1}

    def __init__(self, exe, dll, settings):
        self.m = m = uc.Uc(uc.UC_ARCH_X86, uc.UC_MODE_32)
        self.settings, self.log, self.names = settings, [], {}
        for pe in (exe, dll):
            b = pe.OPTIONAL_HEADER.ImageBase
            m.mem_map(b, (pe.OPTIONAL_HEADER.SizeOfImage + 0xFFFF) & ~0xFFFF)
            m.mem_write(b, pe.get_memory_mapped_image())
        m.mem_map(STUBS, 0x10000)
        m.mem_map(STACK - 0x100000, 0x110000)
        m.mem_map(TEB, 0x1000)
        m.mem_map(RET, 0x1000)
        k = 0
        for imp in dll.DIRECTORY_ENTRY_IMPORT:
            for i in imp.imports:
                self.names[STUBS + k * 16] = i.name.decode()
                m.mem_write(i.address, struct.pack('<I', STUBS + k * 16))
                k += 1
        m.hook_add(uc.UC_HOOK_CODE, self.call, begin=STUBS, end=STUBS + 0xFFFF)
        self.ranges = set()

    def s(self, a):
        out = b''
        while a and (c := bytes(self.m.mem_read(a + len(out), 1))) != b'\0':
            out += c
        return out.decode('latin1')

    def call(self, m, addr, size, _):
        n = self.names[addr]
        sp = m.reg_read(ux.UC_X86_REG_ESP)
        ret, *a = struct.unpack('<8I', m.mem_read(sp, 32))
        cdecl = {'strrchr': 2, 'strchr': 2, '_stricmp': 2}
        r = 1
        if n in cdecl:
            if n == '_stricmp':
                x, y = self.s(a[0]).lower(), self.s(a[1]).lower()
                r = (x > y) - (x < y)
            else:
                i = (str.rfind if n == 'strrchr' else str.find)(self.s(a[0]), chr(a[1] & 255))
                r = a[0] + i if i >= 0 else 0
        elif n not in self.ARGS:
            raise SystemExit('nfs5.dll called %s at %#x: not handled' % (n, ret))
        elif n == 'VirtualProtect':
            self.ranges.add((a[0], a[1]))
            m.mem_write(a[3], struct.pack('<I', a[2]))
        elif n == 'GetModuleFileNameA':
            m.mem_write(a[1], b'C:\\NFS5\\nfs5.exe\0')
            r = 16
        elif n in ('GetPrivateProfileIntA', 'GetPrivateProfileStringA'):
            key = self.s(a[1])
            if not a[1]:                            # the names in a section ([ENV] of thrash.ini): none
                key, self.settings[''] = '', ''
            if key not in self.settings:
                raise SystemExit('no setting for %r, section %r, asked at %#x' % (key, self.s(a[0]), ret))
            v = self.settings[key]
            self.log.append('%s=%s' % (key, v))
            if n.endswith('IntA'):
                r = int(v)
            else:
                m.mem_write(a[3], v.encode() + b'\0\0')
                r = len(v)
        elif n in ('GetModuleHandleA', 'GetProcAddress', 'CreateFileA'):
            r = {'GetModuleHandleA': 0, 'GetProcAddress': 0, 'CreateFileA': 0xFFFFFFFF}[n]
            self.log.append('%s(%s) -> %#x' % (n, self.s(a[1] if n == 'GetProcAddress' else a[0]), r))
        elif n == 'GetWindowRect' or n == 'GetClientRect':
            m.mem_write(a[1], struct.pack('<4I', 0, 0, 1920, 1080))
        elif n.startswith('QueryPerf'):
            m.mem_write(a[0], struct.pack('<Q', 1000000))
        if n not in ('VirtualProtect', 'GetPrivateProfileIntA', 'GetPrivateProfileStringA', 'GetModuleHandleA', 'GetProcAddress',
                     'CreateFileA') and n not in cdecl:
            self.log.append('%s%r' % (n, tuple(hex(x) for x in a[:self.ARGS[n]])))
        m.reg_write(ux.UC_X86_REG_EAX, r & 0xFFFFFFFF)
        m.reg_write(ux.UC_X86_REG_ESP, sp + 4 + (0 if n in cdecl else 4 * self.ARGS[n]))
        m.reg_write(ux.UC_X86_REG_EIP, ret)

    def run(self, entry, *args):
        sp = STACK - 0x1000
        self.m.mem_write(sp, struct.pack('<%dI' % (len(args) + 1), RET, *args))
        self.m.reg_write(ux.UC_X86_REG_ESP, sp)
        try:
            self.m.emu_start(entry, RET, count=50_000_000)
        except uc.UcError as e:
            raise SystemExit('emulation stopped at %#x: %s' % (self.m.reg_read(ux.UC_X86_REG_EIP), e))
        if self.m.reg_read(ux.UC_X86_REG_EIP) != RET:
            raise SystemExit('nfs5.dll did not finish')


def rebased(pe, new):
    delta = new - pe.OPTIONAL_HEADER.ImageBase
    for r in relocs(pe):
        pe.set_dword_at_rva(r, pe.get_dword_at_rva(r) + delta & 0xFFFFFFFF)
    pe.OPTIONAL_HEADER.ImageBase = new
    return pefile.PE(data=bytes(pe.write()))


def reloc_section(sites):
    out, page = b'', {}
    for r in sorted(sites):
        page.setdefault(r & ~0xFFF, []).append(0x3000 | r & 0xFFF)
    for p, e in page.items():
        e += [0] * (len(e) & 1)
        out += struct.pack('<II%dH' % len(e), p, 8 + 2 * len(e), *e)
    return out


def stored(s, changed):
    """How much of a section the file holds: more than the program's own when the patch changed data that is
    otherwise zero-filled at load (the save folder's path, for one)."""
    end = max([i + 1 - s.VirtualAddress for i in changed if s.VirtualAddress <= i < s.VirtualAddress + s.Misc_VirtualSize] + [0])
    return max(s.SizeOfRawData, (end + 0xFFF) & ~0xFFF)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('patch')
    ap.add_argument('icd')
    ap.add_argument('out')
    ap.add_argument('--set', action='append', default=[])
    a = ap.parse_args()
    f_exe, f_dll = os.path.join(a.patch, 'nfs5.exe'), os.path.join(a.patch, 'nfs5.dll')
    check(f_exe, EXE_SHA)
    check(f_dll, DLL_SHA)
    check(a.icd, ICD_SHA_START)
    exe, dll, icd = pefile.PE(f_exe), rebased(pefile.PE(f_dll), DLL_BASE), pefile.PE(a.icd)
    base, dbase, dsize = exe.OPTIONAL_HEADER.ImageBase, dll.OPTIONAL_HEADER.ImageBase, dll.OPTIONAL_HEADER.SizeOfImage
    img = exe.get_memory_mapped_image()
    sites = relocs(icd)
    top = exe.OPTIONAL_HEADER.SizeOfImage
    bad = [r for r in sites if r + 4 > len(img) or not base + 0x1000 <= struct.unpack_from('<I', img, r)[0] < base + top]
    if bad or len(sites) < 50000:
        raise SystemExit('the relocation table does not fit nfs5.exe: %d of %d sites wrong' % (len(bad), len(sites)))
    print('relocations       %d, all fit' % len(sites))

    emu = Emu(exe, dll, dict(SETTINGS, **dict(kv.split('=', 1) for kv in a.set)))
    emu.run(dbase + dll.OPTIONAL_HEADER.AddressOfEntryPoint, dbase, 1, 0)
    print('DllMain           returned %d' % emu.m.reg_read(ux.UC_X86_REG_EAX))
    for line in emu.log:
        print('   ', line)
    # The settings reader patches four more places, as nfs5.ini says (window, movies, car control). In the game
    # it runs later; translated code cannot change then, so its changes are made here, from SETTINGS. Only what
    # it does to the program's code is kept: its own data goes back, and it runs again at its usual time.
    n_log, before = len(emu.log), bytes(emu.m.mem_read(dbase, dsize))
    data_at = min(s.VirtualAddress for s in exe.sections if not s.Characteristics & 0x20000000)
    exe_data = bytes(emu.m.mem_read(base + data_at, top - data_at))
    emu.run(dbase + READER, dbase)
    emu.m.mem_write(dbase, before)
    emu.m.mem_write(base + data_at, exe_data)
    print('settings          ' + ' '.join(emu.log[n_log:]))
    switch_sites = branches(emu)
    new = bytes(emu.m.mem_read(base, len(img)))
    changed = [i for i in range(len(img)) if img[i] != new[i]]
    print('patched           %d bytes in %d ranges' % (len(changed), len(emu.ranges)))
    covered = {x for lo, n in emu.ranges for x in range(lo - base, lo - base + n)}
    stray = [i for i in changed if i not in covered]
    print('written outside VirtualProtect ranges: %d %s' % (len(stray), [hex(base + i) for i in stray[:8]]))
    # relocation sites the changes overwrote are gone; dwords now pointing into nfs5.dll or the program are new ones
    ch = set(changed)
    lost = {r for r in sites if ch & set(range(r, r + 4))}
    keep = sites - lost
    for lo, n in sorted(emu.ranges):
        d = new[lo - base:lo - base + n]
        print('    %#x +%d  %s -> %s' % (lo, n, img[lo - base:lo - base + min(n, 12)].hex(), d[:12].hex()))
    for r in sorted(lost):
        v = struct.unpack_from('<I', new, r)[0]
        ok = dbase <= v < dbase + dsize or base + 0x1000 <= v < base + top
        print('    site %#x: %#x -> %#x %s' % (base + r, struct.unpack_from('<I', img, r)[0], v, 'kept' if ok else 'dropped'))
        if ok:
            keep.add(r)
    keep |= {r + dbase - base for r in relocs(dll)}
    # nfs5.dll was linked against fixed addresses of nfs5.exe: the places its hooks return to (a table in its data)
    # and the game functions it calls (mov reg, address; call reg) have no relocation. The lifter finds code through
    # relocations, so they get one.
    code = [(base + s.VirtualAddress, base + s.VirtualAddress + s.Misc_VirtualSize) for s in exe.sections
            if s.Characteristics & 0x20000000]
    own = relocs(dll)
    links = {}
    for s in dll.sections:
        d, va = s.get_data(), s.VirtualAddress
        for o in range(0, min(len(d), s.Misc_VirtualSize) - 3):
            v = struct.unpack_from('<I', d, o)[0]
            if va + o in own or not any(lo <= v < hi for lo, hi in code):
                continue
            if s.Name.startswith(b'.data') and o % 4 == 0:
                links[va + o] = v
            elif s.Name.startswith(b'.text') and o and 0xB8 <= d[o - 1] <= 0xBF:
                r = d[o - 1] & 7                             # mov r32, imm32 ... call / jmp r32
                if any(d[k:k + 2] in (bytes([0xFF, 0xD0 | r]), bytes([0xFF, 0xE0 | r])) for k in range(o + 4, o + 24)):
                    links[va + o] = v
    print('links to the game  %d: %s' % (len(links), ' '.join('%x' % v for v in sorted(set(links.values())))))
    keep |= {r + dbase - base for r in links} | {r - base for r in switch_sites}
    dimg = bytes(emu.m.mem_read(dbase, dsize))
    dorig = dll.get_memory_mapped_image()
    # the import slots hold stub addresses after the emulation: put the file's own values back
    dimg = bytearray(dimg)
    for imp in dll.DIRECTORY_ENTRY_IMPORT:
        for i in imp.imports:
            o = i.address - dbase
            dimg[o:o + 4] = dorig[o:o + 4]

    # ---- write the merged PE
    secs = [(s.Name.rstrip(b'\0').decode(), s.VirtualAddress, s.Misc_VirtualSize, s.SizeOfRawData, s.Characteristics,
             new[s.VirtualAddress:s.VirtualAddress + stored(s, changed)]) for s in exe.sections]
    for s in dll.sections:
        n = s.Name.rstrip(b'\0').decode()
        if n in ('.text', '.rdata', '.data'):
            va = s.VirtualAddress
            size = (max(s.Misc_VirtualSize, s.SizeOfRawData) + 0xFFF) & ~0xFFF
            secs.append(('v' + n, va + dbase - base, size, size, s.Characteristics, bytes(dimg[va:va + size]).ljust(size, b'\0')))
    rel = reloc_section(keep)
    end = max(s[1] + s[2] for s in secs) + 0xFFF & ~0xFFF
    secs.append(('.reloc', end, len(rel), (len(rel) + 0xFFF) & ~0xFFF, 0x42000040, rel))
    # one import directory for both, in its own section
    descs, blob, at = [], b'', end + ((len(rel) + 0xFFF) & ~0xFFF)
    for pe, delta in ((exe, 0), (dll, dbase - base)):
        for imp in pe.DIRECTORY_ENTRY_IMPORT:
            descs.append((imp.struct.OriginalFirstThunk, imp.struct.FirstThunk, imp.dll, imp.imports, delta))
    ndesc = 20 * (len(descs) + 1)
    table = b''
    for _, ft, name, imports, delta in descs:
        thunks = []
        names = b''
        base_at = at + ndesc + len(blob)
        for i in imports:
            if i.name:
                thunks.append(base_at + len(names))
                names += b'\0\0' + i.name + b'\0' + (b'\0' if len(i.name) % 2 == 0 else b'')
            else:
                thunks.append(0x80000000 | i.ordinal)
        nm = base_at + len(names)
        names += name + b'\0'
        names += b'\0' * (-len(names) % 4)
        ilt = base_at + len(names)
        names += struct.pack('<%dI' % (len(thunks) + 1), *thunks, 0)
        blob += names
        table += struct.pack('<5I', ilt, 0, 0, nm, ft + delta)
    imp = table + b'\0' * 20 + blob
    secs.append(('.vidata', at, len(imp), (len(imp) + 0xFFF) & ~0xFFF, 0x40000040, imp))
    size = secs[-1][1] + secs[-1][3]
    d = bytearray(exe.__data__[:0x1000])
    o = exe.DOS_HEADER.e_lfanew
    struct.pack_into('<H', d, o + 6, len(secs))
    ft = struct.unpack_from('<H', d, o + 22)[0]
    struct.pack_into('<H', d, o + 22, ft & ~1)                       # relocations present
    struct.pack_into('<I', d, o + 80, size)
    struct.pack_into('<I', d, o + 84, 0x1000)
    struct.pack_into('<II', d, o + 24 + 96 + 8, at, ndesc)
    struct.pack_into('<II', d, o + 24 + 96 + 40, end, len(rel))
    struct.pack_into('<II', d, o + 24 + 96 + 8 * 11, 0, 0)           # bound imports
    struct.pack_into('<II', d, o + 24 + 96 + 8 * 12, 0, 0)           # import address table
    h = o + 24 + struct.unpack_from('<H', d, o + 20)[0]
    d[h:0x1000] = b'\0' * (0x1000 - h)
    raw, body = 0x1000, b''
    for k, (name, va, vs, rs, ch_, data) in enumerate(secs):
        rs = (len(data) + 0xFFF) & ~0xFFF
        struct.pack_into('<8s6I2HI', d, h + 40 * k, name.encode(), vs, va, rs, raw, 0, 0, 0, 0, ch_)
        body += data.ljust(rs, b'\0')
        raw += rs
    os.makedirs(os.path.dirname(os.path.abspath(a.out)), exist_ok=True)
    open(a.out, 'wb').write(bytes(d) + body)
    chk = pefile.PE(a.out)
    print('wrote             %s: %d sections, %d relocations, %d imports' % (
        a.out, len(chk.sections), len(relocs(chk)), sum(len(i.imports) for i in chk.DIRECTORY_ENTRY_IMPORT)))
    print('SHA-256           %s' % hashlib.sha256(open(a.out, 'rb').read()).hexdigest())


if __name__ == '__main__':
    sys.exit(main())
