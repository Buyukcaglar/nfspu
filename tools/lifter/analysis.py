"""Code discovery for a Win32 PE (several code sections): instructions, functions, jump tables.

The result of analyse() is everything the C emitter needs. Nothing here is specific to a
host platform.
"""
import collections
import re
import struct

import capstone
import capstone.x86 as X
import pefile

JCC = {
    "jo", "jno", "jb", "jae", "je", "jne", "jbe", "ja", "js", "jns", "jp", "jnp",
    "jl", "jge", "jle", "jg", "jecxz", "jcxz", "loop", "loope", "loopne",
}
# Instructions that never appear in real ring-3 game code. Meeting one while decoding a
# weak candidate means the candidate is data, not code.
SUSPECT = {
    "in", "out", "insb", "insd", "insw", "outsb", "outsd", "outsw", "hlt", "iretd", "iret",
    "retf", "lcall", "ljmp", "int1", "into", "arpl", "bound", "les", "lds", "lfs", "lgs", "lss",
    "aaa", "aas", "aam", "aad", "daa", "das", "salc", "enter", "int", "cli", "sti",
    "pushaw", "popaw", "pushfw", "popfw", "lahf_", "sldt", "str", "lar", "lsl", "clts",
}
STRING_MNEMONICS = {s + w for s in ("movs", "stos", "lods", "scas", "cmps") for w in "bwd"}
TERMINATORS = ("ret", "retf", "iretd", "int3", "hlt", "ud2")
FILLER = re.compile(r"^(nop|int3|(mov|xchg) (e?[a-ds][xipl]|[a-d][lh]), |lea (e[a-ds][xip]), \[( \+ 0)?\]|add byte ptr \[eax\], al)$")



def index_no(name):
    return ("eax", "ecx", "edx", "ebx", "esp", "ebp", "esi", "edi").index(name)


class Ins:
    __slots__ = ("addr", "size", "mn", "ops", "imm_reloc", "disp_reloc", "text", "torn", "sse")

    def __init__(self, addr, size, mn, ops, text):
        self.addr = addr
        self.size = size
        self.mn = mn
        self.ops = ops
        self.text = text
        self.sse = [(int(o[1][3:]), k) for k, o in enumerate(ops) if o[0] == "r" and o[1].startswith("xmm")]
        self.imm_reloc = False
        self.disp_reloc = False
        self.torn = False       # holds a relocated address that is not its operand: data read as code

    @property
    def next(self):
        return self.addr + self.size


class Image:
    def __init__(self, path):
        self.pe = pe = pefile.PE(path)
        oh = pe.OPTIONAL_HEADER
        self.base = oh.ImageBase
        self.size = oh.SizeOfImage
        self.entry = self.base + oh.AddressOfEntryPoint
        self.sections = []
        self.ranges = []         # code sections: (first address, end, bytes)
        for s in pe.sections:
            name = s.Name.rstrip(b"\0").decode("latin1")
            va = self.base + s.VirtualAddress
            size = max(s.Misc_VirtualSize, s.SizeOfRawData)
            uninit = bool(s.Characteristics & 0x80) and not s.Characteristics & 0x40
            data = b"" if uninit else s.get_data()[:size]
            self.sections.append((name, va, size, data, s.Characteristics))
            if s.Characteristics & 0x20000000:
                self.ranges.append((va, va + min(len(data), s.Misc_VirtualSize), data))
        self.relocs = set()
        for blk in getattr(pe, "DIRECTORY_ENTRY_BASERELOC", []):
            for e in blk.entries:
                if e.type == 3:
                    self.relocs.add(self.base + e.rva)
        self.ranges.sort()
        self.code_lo, self.code_hi = self.ranges[0][0], self.ranges[-1][1]
        self.imports = {}  # IAT slot address -> (dll, name)
        for imp in getattr(pe, "DIRECTORY_ENTRY_IMPORT", []):
            dll = imp.dll.decode().upper().rsplit(".", 1)[0]
            for i in imp.imports:
                self.imports[i.address] = (dll, i.name.decode() if i.name else f"ord{i.ordinal}")
        self.exports = {}
        exps = getattr(pe, "DIRECTORY_ENTRY_EXPORT", None)
        if exps:
            for e in exps.symbols:
                self.exports[self.base + e.address] = e.name.decode() if e.name else f"ord{e.ordinal}"

    def in_code(self, a):
        return any(lo <= a < hi for lo, hi, _ in self.ranges)

    def u32(self, a):
        for _, va, size, data, _ in self.sections:
            if va <= a < va + size:
                off = a - va
                if off + 4 <= len(data):
                    return struct.unpack_from("<I", data, off)[0]
                return 0
        return None


class Analysis:
    def __init__(self, image):
        self.img = image
        self.md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
        self.md.detail = True
        self.ins = {}            # addr -> Ins (confirmed)
        self.owner = {}          # byte addr -> start addr of the instruction covering it
        self.call_targets = set()
        self.tables = {}         # jmp instruction addr -> (first index, [targets])
        self.table_addrs = {}    # table addr -> [targets]
        self.weak = collections.OrderedDict()
        self.rejected = {}
        self.functions = {}      # entry -> sorted list of instruction addrs
        self.referenced = None
        self.sweep_entries = set()
        self.overlaps = set()     # instructions decoded inside another one (branch targets)

    # ---- decoding -------------------------------------------------------------------
    def decode(self, addr):
        img = self.img
        for lo, hi, code in img.ranges:
            if lo <= addr < hi:
                break
        else:
            return None
        off = addr - lo
        got = None
        for i in self.md.disasm(code[off:off + 16], addr, 1):
            got = i
        if got is None:
            return None
        ops = []
        for o in got.operands:
            if o.type == X.X86_OP_REG:
                ops.append(("r", got.reg_name(o.reg), o.size))
            elif o.type == X.X86_OP_IMM:
                ops.append(("i", o.imm & 0xFFFFFFFF, o.size))
            elif o.type == X.X86_OP_MEM:
                m = o.mem
                ops.append((
                    "m",
                    got.reg_name(m.segment) if m.segment else None,
                    got.reg_name(m.base) if m.base else None,
                    got.reg_name(m.index) if m.index else None,
                    m.scale,
                    m.disp & 0xFFFFFFFF,
                    o.size,
                ))
        mn = got.mnemonic
        if mn in STRING_MNEMONICS:
            # capstone 5.0.7 drops an F2 prefix on some string forms (f2 a5 decodes as plain
            # 'movsd', while f2 a4 is 'repne movsb'). Watcom emits 'repne movsd' for memcpy.
            # Take the prefix from the bytes.
            for b in got.bytes[:-1]:
                if b == 0xF3:
                    mn = ("repe " if mn[:4] in ("scas", "cmps") else "rep ") + mn
                    break
                if b == 0xF2:
                    mn = "repne " + mn
                    break
                if b not in (0x26, 0x2E, 0x36, 0x3E, 0x64, 0x65, 0x66, 0x67, 0xF0):
                    break
        ins = Ins(addr, got.size, mn, tuple(ops), f"{mn} {got.op_str}".strip())
        enc = got.encoding
        if enc.imm_offset and (addr + enc.imm_offset) in img.relocs:
            ins.imm_reloc = True
        if enc.disp_offset and (addr + enc.disp_offset) in img.relocs:
            ins.disp_reloc = True
        own = {addr + o for o in (enc.imm_offset, enc.disp_offset) if o}
        if mn in ("call", "jmp") or mn in JCC:
            own.clear()             # a relative target is never relocated; an absolute operand has a displacement
            if enc.disp_offset:
                own.add(addr + enc.disp_offset)
        ins.torn = any(b in img.relocs and b not in own for b in range(addr - 3, addr + got.size))
        return ins

    # ---- jump tables ----------------------------------------------------------------
    def referenced_addrs(self):
        if self.referenced is None:
            img = self.img
            self.referenced = set()
            for r in img.relocs:
                v = img.u32(r)
                if v is not None:
                    self.referenced.add(v)
        return self.referenced

    def read_table(self, t):
        if t in self.table_addrs:
            return self.table_addrs[t]
        img = self.img
        ref = self.referenced_addrs()
        out = []
        a = t
        while a in img.relocs and (a == t or a not in ref):
            v = img.u32(a)
            if v is None or not img.in_code(v):
                break
            out.append(v)
            a += 4
        self.table_addrs[t] = out
        return out

    def table_of(self, ins):
        """Jump table for 'jmp [index*4 + T]' (optionally with a base register)."""
        if ins.mn != "jmp" or not ins.ops or ins.ops[0][0] != "m":
            return None
        _, seg, base, index, scale, disp, _ = ins.ops[0]
        if index is None or scale != 4 or not ins.disp_reloc or seg not in (None, "ds", "cs"):
            return None
        if base is not None:
            return None
        # The C library's memcpy and memmove also index tables from 1 (only the alignments 1 to 3 get
        # there; slot 0 is code) and from below 0 (after 'sub ecx, 4' or 'neg ecx').
        img = self.img
        if disp in img.relocs:
            first, targets = 0, self.read_table(disp)
            if img.u32(ins.addr - 2) & 0xFFFF == 0xD8F7 | index_no(index) << 8:
                first, targets = self.read_back(disp, targets)
        elif disp - 4 in img.relocs and img.in_code(img.u32(disp - 4) or 0):
            first, targets = self.read_back(disp, [])
        else:
            first, targets = 1, self.read_table(disp + 4)
        return (first, targets) if targets else None

    def read_back(self, t, upper):
        """the slots below t (at most 8), in front of upper"""
        img = self.img
        low = []
        while len(low) < 8 and t - 4 * len(low) - 4 in img.relocs:
            v = img.u32(t - 4 * len(low) - 4)
            if v is None or not img.in_code(v):
                break
            low.insert(0, v)
        self.table_addrs[t - 4 * len(low)] = low + upper
        return -len(low), low + upper

    # ---- flow -----------------------------------------------------------------------
    def successors(self, ins):
        """Return (list of intra-procedural successors, call target or None, ends_block)."""
        mn = ins.mn
        ops = ins.ops
        if mn in JCC:
            return [ins.next, ops[0][1]], None
        if mn == "jmp":
            if ops[0][0] == "i":
                return [ops[0][1]], None
            t = self.table_of(ins)
            if t:
                self.tables[ins.addr] = t
                return list(t[1]), None
            return [], None
        if mn == "call":
            if ops[0][0] == "i":
                if ops[0][1] == ins.next:      # call $+5: a push of EIP, not a call
                    return [ins.next], None
                return [ins.next], ops[0][1]
            return [ins.next], None
        if mn in TERMINATORS or mn in SUSPECT:
            return [], None   # SUSPECT here means junk after a call that never returns
        return [ins.next], None

    def explore(self, root, trial, sweep=False):
        """Decode everything reachable from root.

        In trial mode the walk decides whether root is code at all. Only the stretch up to
        the first call is judged strictly ("hard"): past a call the bytes may be junk that
        follows a function which never returns, so problems there just end that path."""
        new = {}
        cover = {}
        calls = set()
        weak = []
        ovl = set()              # overlapping instructions of this walk
        work = [(root, False)]
        while work:
            a, soft = work.pop()
            if a in self.ins or a in new:
                continue
            hard = trial and not soft
            ins = self.decode(a)
            bad = ins is None
            only_own = True      # overlaps only instructions of this same exploration
            if not bad:
                for b in range(a, ins.next):
                    if b in cover or (b in self.owner):
                        bad = True
                        only_own = only_own and b not in self.owner
                # Watcom's hand-written string routines jump into the middle of an instruction
                # ('66 a9 89 cf' is 'test ax, imm16' hiding 'mov edi, ecx'). Accept such an
                # overlapping instruction when it is a branch target that ends exactly where an
                # instruction of the covering stream starts. In trial decoding (is this code at
                # all?) only overlaps within the same walk count, so data cannot pass as code by
                # overlapping real instructions.
                if (bad and ins is not None and (not trial or only_own) and a != root and ins.mn not in SUSPECT
                        and (ins.next in self.ins or ins.next in new)):
                    bad = False
                    ovl.add(a)
            if not bad and trial and (ins.mn in SUSPECT or ins.torn):
                bad = True
            if bad:
                if hard:
                    return None
                continue
            new[a] = ins
            if a not in ovl:
                for b in range(a, ins.next):
                    cover[b] = a
            succ, call = self.successors(ins)
            nsoft = soft or ins.mn == "call"
            if call is not None:
                if not self.img.in_code(call):
                    if hard:
                        return None
                else:
                    calls.add(call)
                    work.append((call, True))
            for s in succ:
                if not self.img.in_code(s):
                    if hard:
                        return None
                    continue
                if sweep and s == ins.next and ins.mn != "call" and s in self.call_targets:
                    return None   # data that happens to decode, running into a real function
                work.append((s, nsoft))
            if ins.imm_reloc:
                for o in ins.ops:
                    if o[0] == "i" and self.img.in_code(o[1]):
                        weak.append(o[1])
        return new, calls, weak, ovl

    def commit(self, res):
        new, calls, weak, ovl = res
        self.overlaps |= ovl
        for a, ins in new.items():
            self.ins[a] = ins
            if a in self.overlaps:
                continue        # the covering instruction keeps owning these bytes
            for b in range(a, ins.next):
                self.owner[b] = a
        self.call_targets |= calls
        for w in weak:
            self.weak.setdefault(w, "imm")

    def run(self, extra_roots=()):
        img = self.img
        strong = [img.entry] + list(img.exports) + list(extra_roots)
        for r in strong:
            if img.in_code(r):
                self.commit(self.explore(r, trial=False))
                self.call_targets.add(r)
        # code pointers stored in data sections
        for r in sorted(img.relocs):
            if not img.in_code(r):
                v = img.u32(r)
                if v is not None and img.in_code(v):
                    self.weak.setdefault(v, "data")
        self.weak_roots()
        # The sweep comes before the pointers held in unexplored code: most of those are the jump tables of
        # functions not found yet, and taking their labels for functions would keep the real ones out.
        sure = True             # first only starts after padding or a finished function, then any
        while True:
            n = len(self.ins)
            self.sweep(sure)
            self.weak_roots()
            # functions that are called but flow into another entry, which the sweep does not allow
            for t in sorted(self.call_targets):
                if t not in self.ins and t not in self.owner and img.in_code(t):
                    res = self.explore(t, trial=True)
                    if res:
                        self.commit(res)
            if len(self.ins) == n:
                if not sure:
                    break
                sure = False
        self.code_pointers()
        self.partition()

    def weak_roots(self):
        """Explores the pointers met so far that may be code, until no more turn up."""
        changed = True
        while changed:
            changed = False
            table_entries = {t for ts in self.table_addrs.values() for t in ts}
            for w in list(self.weak):
                if self.weak[w] == "done":
                    continue
                kind = self.weak[w]
                self.weak[w] = "done"
                if w in self.ins:
                    if w not in table_entries:
                        self.call_targets.add(w)
                    continue
                if w in self.owner:
                    self.rejected[w] = "inside an instruction"
                    continue
                res = self.explore(w, trial=True)
                if res is None:
                    self.rejected[w] = f"does not decode as code ({kind})"
                    continue
                self.commit(res)
                self.call_targets.add(w)
                changed = True

    def code_pointers(self):
        """Pointers held in data embedded in the code sections (not covered by any instruction)."""
        img = self.img
        while True:
            table_entries = {t for ts in self.table_addrs.values() for t in ts}
            new = False
            for r in sorted(img.relocs):
                if img.in_code(r) and r not in self.owner:
                    v = img.u32(r)
                    if v is not None and img.in_code(v) and v not in self.weak and v not in self.ins and v not in table_entries:
                        self.weak[v] = "codedata"
                        new = True
            if not new:
                return
            self.weak_roots()

    def sweep(self, sure):
        """Lift code nothing refers to statically (dead code, or code reached only through
        computed pointers). Costs size, removes a class of runtime surprises."""
        for lo, hi, _ in self.img.ranges:
            self.sweep_range(lo, hi, sure)

    def sweep_range(self, a, end, sure):
        code = next(c for lo, _, c in self.img.ranges if lo == a)
        first = a
        while a < end:
            if a in self.owner:
                a = self.ins[self.owner[a]].next
                continue
            ins = self.decode(a)
            if ins is None:
                a += 1
                continue
            if FILLER.match(ins.text) and all(b not in self.owner for b in range(a, ins.next)):
                a = ins.next
                continue
            # MSVC puts jump tables and their byte maps between functions, and functions at multiples of 16:
            # starting anywhere else reads tables as code, which can swallow the function after them.
            if a & 15 or sure and a > first and code[a - 1 - first] not in (0x90, 0xCC) and a - 1 not in self.owner:
                a += 1
                continue
            res = self.explore(a, trial=True, sweep=True)
            if res is None:
                a += 1
                continue
            self.commit(res)
            self.call_targets.add(a)
            self.sweep_entries.add(a)

    # ---- functions ------------------------------------------------------------------
    def partition(self):
        table_entries = {t for ts in self.table_addrs.values() for t in ts}
        entries = {e for e in self.call_targets if e in self.ins}
        self.entries = entries
        for e in sorted(entries):
            seen = set()
            work = [e]
            while work:
                a = work.pop()
                if a in seen or a not in self.ins:
                    continue
                seen.add(a)
                ins = self.ins[a]
                succ, _ = self.successors(ins)
                if ins.mn == "jmp" and ins.ops[0][0] == "i":
                    t = ins.ops[0][1]
                    if t in entries and t != e and t not in table_entries:
                        continue  # tail call
                for s in succ:
                    work.append(s)
            self.functions[e] = sorted(seen)

    def report(self):
        img = self.img
        covered = len(self.owner)
        total = sum(hi - lo for lo, hi, _ in img.ranges)
        mn = collections.Counter(i.mn for i in self.ins.values())
        dup = sum(len(v) for v in self.functions.values())
        lines = [
            f"instructions      {len(self.ins)}",
            f"functions         {len(self.functions)}",
            f"lifted instr      {dup} (with blocks shared between functions duplicated)",
            f"jump tables       {len(self.table_addrs)} ({sum(len(v) for v in self.table_addrs.values())} entries)",
            f"code coverage     {covered}/{total} bytes ({100.0 * covered / total:.1f}%)",
            f"rejected pointers {len(self.rejected)}",
            f"sweep functions   {len(self.sweep_entries)}",
            f"overlapped instr  {len(self.overlaps)}",
            f"distinct mnemonics {len(mn)}",
        ]
        return "\n".join(lines), mn


def analyse(path, extra_roots=()):
    img = Image(path)
    an = Analysis(img)
    an.run(extra_roots)
    return an
