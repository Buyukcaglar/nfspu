"""Build the PS3 port: compile the lifted code and runtime with ppu-gcc, link against PSL1GHT.

usage: python -I tools/ps3/build_ps3.py [--opt -O2] [--cflags "FLAGS"] [--package [--data DIR]]
  --cflags     extra compiler flags; their objects go to a folder of their own
  --data DIR   game folder to package (default _work/game; e.g. an edition from tools/import_disc.py)
Needs _work/gen (tools/lifter/lift.py) and the PSL1GHT libraries (tools/ps3/build_psl1ght.py).
"""
import argparse
import concurrent.futures as cf
import glob
import os
import subprocess
import sys
import threading

sys.path.insert(0, os.path.dirname(__file__))
from ps3env import ROOT, WORK, PSL1GHT_OUT, tool, env  # noqa: E402
import buildid  # noqa: E402

SRCS = ['src/x86/x86.c', 'src/runtime/core.c', 'src/runtime/galloc.c', 'src/runtime/sched.c', 'src/runtime/win_kernel.c',
        'src/runtime/win_misc.c', 'src/runtime/win_more.c', 'src/runtime/win_reg.c', 'src/runtime/win_sock.c', 'src/platform/net_bsd.c',
        'src/runtime/win_user.c', 'src/runtime/win_module.c', 'src/runtime/dinput.c', 'src/runtime/native.c', 'src/runtime/native_fast.c',
        'src/thrash/thrash.c', 'src/sound/dsound.c', 'src/platform/ps3/audio_ps3.c',
        'src/platform/keyq.c', 'src/runtime/autopilot.c', 'src/platform/ps3/plat_ps3.c', 'src/platform/ps3/gfx_ps3.c', 'src/platform/ps3/spu_vjob.c', 'src/platform/ps3/input_ps3.c', 'src/platform/ps3/wheel_ps3.c', 'src/platform/ps3/main_ps3.c']
LIBS = ['-lrsx', '-lgcm_sys', '-lio', '-lusb', '-laudio', '-lsysutil', '-lnet', '-lnetctl', '-lsysmodule', '-lrt', '-llv2', '-lm']   # -lusb: wheels (cellUsbd)
OUT = os.path.join(WORK, 'ps3')


def run(cmd):
    r = subprocess.run([str(c) for c in cmd], env=env(), capture_output=True, text=True)
    if r.returncode:
        sys.stderr.write(' '.join(str(c) for c in cmd)[:600] + '\n' + r.stdout[-4000:] + r.stderr[-4000:] + '\n')
    return r.returncode


def shaders():
    """src/platform/ps3/shaders/*.cg -> _work/ps3/shaders/<name>_{vpo,fpo}.h. cgcomp is NFSSE's build of
    PSL1GHT's compiler (NULL-terminated argument list, no -fastprecision), copied to _work/tools/cgcomp."""
    cg = os.path.join(WORK, 'tools', 'cgcomp', 'cgcomp.exe')
    out = os.path.join(OUT, 'shaders')
    os.makedirs(out, exist_ok=True)
    for src in glob.glob(os.path.join(ROOT, 'src', 'platform', 'ps3', 'shaders', '*.cg')):
        name = os.path.basename(src)[:-3]
        kind = 'fpo' if name.endswith('_fp') else 'vpo'
        hdr = os.path.join(out, '%s_%s.h' % (name, kind))
        # rebuilt when the source or the compiler (cgcomp.exe, cg.dll) changes: content, not file times
        sig = buildid.sha_bytes('\0'.join([buildid.sha_file(src)] + [buildid.sha_file(os.path.join(os.path.dirname(cg), f)) if os.path.exists(os.path.join(os.path.dirname(cg), f)) else 'missing'
                                                                      for f in ('cgcomp.exe', 'cg.dll')]).encode())
        if buildid.Objects.current(hdr, sig):
            continue
        buildid.Objects.stale(hdr)
        if not os.path.exists(cg):
            raise SystemExit('cgcomp missing: copy cgcomp.exe and cg.dll from NFSSE-Dev/build/cgcomp to _work/tools/cgcomp')
        bin_ = os.path.join(out, '%s.%s' % (name, kind))
        r = subprocess.run([cg, '-f' if kind == 'fpo' else '-v', src, bin_], capture_output=True, text=True, cwd=os.path.dirname(cg))
        if r.returncode or not os.path.exists(bin_):
            raise SystemExit('shader %s: %s%s' % (name, r.stdout[-2000:], r.stderr[-2000:]))
        data = open(bin_, 'rb').read()
        with open(hdr, 'w') as f:
            f.write('/* generated from %s.cg */\nstatic const unsigned char %s_%s[] __attribute__((aligned(128))) = {\n' % (name, name, kind))
            for i in range(0, len(data), 16):
                f.write(''.join('0x%02x,' % b for b in data[i:i + 16]) + '\n')
            f.write('};\n')
        buildid.Objects.done(hdr, sig)
    return out


SPU_GCC = os.environ.get('NFS5_SPU_GCC', '/usr/local/ps3dev/spu/bin/spu-gcc')   # in WSL (ps3toolchain)


PPU_GCC = os.environ.get('NFS5_PPU_GCC', '/usr/local/ps3dev/ppu/bin/powerpc64-ps3-elf-gcc')   # in WSL (ps3toolchain, GCC 13.2)
HOT_SRCS = ['src/x86/x86.c', 'src/runtime/native.c', 'src/runtime/native_fast.c', 'src/thrash/thrash.c']     # with the lifted code


WSL_JOBS = threading.Semaphore(int(os.environ.get('NFS5_WSL_JOBS', '4')))     # GCC 13 needs much memory for the large files, and WSL is shared


def wsl_run(cmd):
    with WSL_JOBS:
        r = subprocess.run(['wsl', '-e'] + cmd, capture_output=True, text=True, encoding='utf-8', errors='replace')
    if r.returncode:
        sys.stderr.write(' '.join(cmd)[:600] + '\n' + r.stdout[-4000:] + r.stderr[-4000:] + '\n')
    return r.returncode


def wsl_flag(f):
    """A compiler flag with its Windows path, if any, as WSL sees it."""
    if f.startswith('-I'):
        return '-I' + wsl_path(f[2:])
    return wsl_path(f) if os.path.isabs(f) and ':' in f[:3] else f


def wsl_path(p):
    p = os.path.abspath(p).replace(os.sep, '/')
    return '/mnt/%s%s' % (p[0].lower(), p[2:])


def spu_programs(out):
    """src/platform/ps3/spu/vjob_spu.c -> <out>/vjob_spu_program.h (the SPU ELF as a C array), built with the
    ps3toolchain's spu-gcc in WSL (NFS5_SPU_GCC: its path there)."""
    src = os.path.join(ROOT, 'src', 'platform', 'ps3', 'spu', 'vjob_spu.c')
    deps = [src, os.path.join(ROOT, 'src', 'platform', 'ps3', 'spu', 'vjob_ps3.h'), os.path.join(ROOT, 'src', 'thrash', 'vjob.h')]
    hdr = os.path.join(out, 'vjob_spu_program.h')
    elf = os.path.join(out, 'vjob_spu.elf')
    cmd = '%s -O2 -Wall -ffp-contract=off -I/usr/local/ps3dev/spu/include -I%s -o %s %s -L/usr/local/ps3dev/spu/lib -lsputhread' % (
        SPU_GCC, wsl_path(os.path.join(ROOT, 'src', 'thrash')), wsl_path(elf), wsl_path(src))
    # rebuilt when a source, the command line or the compiler's version changes (a failed build is tried again)
    try:
        ver = subprocess.run(['wsl', '-e', 'bash', '-lc', SPU_GCC + ' --version | head -1'], capture_output=True, text=True).stdout.strip()
    except OSError:
        ver = ''
    sig = buildid.sha_bytes('\0'.join([cmd, ver] + [buildid.sha_file(d) for d in deps]).encode())
    if ver and buildid.Objects.current(hdr, sig):
        return
    buildid.Objects.stale(hdr)
    try:
        r = subprocess.run(['wsl', '-e', 'bash', '-lc', cmd], capture_output=True, text=True)
        ok = not r.returncode and os.path.exists(elf)
        why = r.stdout[-2000:] + r.stderr[-2000:]
    except OSError as e:
        ok, why = False, str(e)
    if not ok:                          # the SPU vertex jobs are optional (USER/vjob): build without them
        print('SPU program not built (spu-gcc in WSL: %s); this PS3 build has no SPU vertex jobs\n%s' % (SPU_GCC, why))
        with open(hdr, 'w') as f:
            f.write('#define VJOB_SPU_MISSING 1\n'
                    'static const unsigned char vjob_spu_program[16] __attribute__((aligned(128)));\n')
        return
    data = open(elf, 'rb').read()
    with open(hdr, 'w') as f:
        f.write('/* generated from src/platform/ps3/spu/vjob_spu.c */\n'
                'static const unsigned char vjob_spu_program[] __attribute__((aligned(128))) = {\n')
        for i in range(0, len(data), 16):
            f.write(''.join('0x%02x,' % b for b in data[i:i + 16]) + '\n')
        f.write('};\n')
    buildid.Objects.done(hdr, sig)
    print('SPU program: %d bytes (%s)' % (len(data), ver))


def version():
    import re
    m = re.search(r'project\(\w+[^)]*VERSION\s+([0-9.]+)', open(os.path.join(ROOT, 'CMakeLists.txt')).read())
    return m.group(1) if m else '0'


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--opt', default='-O2')
    ap.add_argument('--package', action='store_true')
    ap.add_argument('--data', help='game folder to package (default: _work/game)')
    ap.add_argument('--cflags', default='', help='extra compiler flags (space-separated); their objects get their own folder')
    ap.add_argument('--gen', default=os.path.join(WORK, 'gen'), help='folder with the translation (default: _work/gen)')
    ap.add_argument('--hot-gcc', action='store_true', help='the translation and HOT_SRCS with the newer ppu-gcc in WSL (NFS5_PPU_GCC; from the NFS4 port)')
    ap.add_argument('--hot-flags', default='', help='extra flags for the --hot-gcc files (space-separated)')
    ap.add_argument('--pgo', choices=('gen', 'use'), help='with --hot-gcc: gen instruments the hot files (the program writes USER/pgo/*.gcda '
                    'when USER/benchframes race frames are done); use compiles them with the profile in _work/ps3/pgo (tools/ps3/pgo.py)')
    ap.add_argument('--jobs', type=int, default=os.cpu_count())
    ap.add_argument('--prof', action='store_true', help='a build that can profile (USER/prof): its function returns are counted, so it is slower')
    a = ap.parse_args()
    a.gen = os.path.abspath(a.gen)
    if a.prof:
        a.cflags = (a.cflags + ' -DX86_PROF_BUILD').strip()
    inc = os.path.join(PSL1GHT_OUT, 'ppu', 'include')
    flags = [a.opt, '-std=gnu99', '-mcpu=cell', '-mhard-float', '-fno-strict-aliasing', '-fwrapv', '-w',
             '-I' + os.path.join(ROOT, 'src', 'x86'), '-I' + os.path.join(ROOT, 'src', 'runtime'),
             '-I' + os.path.join(ROOT, 'src', 'thrash'), '-I' + os.path.join(ROOT, 'src', 'platform'),
             '-I' + a.gen, '-DNFSPU_VERSION="%s"' % version(), '-I' + inc, '-I' + shaders()]
    spu_programs(os.path.join(OUT, 'shaders'))
    flags += a.cflags.split()
    gen_flags = ['-include', os.path.join(ROOT, 'src', 'x86', 'x86_trace.h')]
    obj = os.path.join(OUT, 'obj' + a.opt.replace('-', '_'))
    if a.cflags:
        import hashlib
        obj += '_' + hashlib.sha1(a.cflags.encode()).hexdigest()[:8]
    if a.gen != os.path.join(WORK, 'gen'):
        obj += '_' + os.path.basename(a.gen)
    os.makedirs(obj, exist_ok=True)
    gen = sorted(glob.glob(os.path.join(a.gen, 'nfs5_*.c')))
    if not gen:
        raise SystemExit(a.gen + ' is empty: run tools/lifter/lift.py first')
    tls = []
    srcs = gen + [os.path.join(ROOT, s) for s in SRCS]
    # Every object carries the signature of what it was built from (tools/buildid.py): compiler, flags,
    # its source and all headers, by content. A flag or compiler change rebuilds; file times do not count.
    gcc = tool('gcc')
    comp = buildid.compiler_id(gcc, env())
    headers = (glob.glob(os.path.join(ROOT, 'src', '**', '*.h'), recursive=True) + glob.glob(os.path.join(a.gen, '*.h')) +
               glob.glob(os.path.join(OUT, 'shaders', '*.h')) +
               glob.glob(os.path.join(inc, '**', '*.h'), recursive=True))
    cache = buildid.Objects(comp, buildid.sha_files(headers, ROOT))
    hot, hot_flags, hot_ver = set(), [], ''
    if a.hot_gcc:
        # the race's functions (lift.py --hot) if the translation has them apart: the rest is not worth the long compile
        hot = set([g for g in gen if os.path.basename(g).startswith('nfs5_hot')] or gen) | set(os.path.join(ROOT, s) for s in HOT_SRCS)
        hot_ver = subprocess.run(['wsl', '-e', PPU_GCC, '--version'], capture_output=True, text=True).stdout.split('\n')[0].strip()
        if not hot_ver:
            raise SystemExit('--hot-gcc: no %s in WSL' % PPU_GCC)
        # same ABI (ELFv1, 24-byte descriptors); -mcall-aixdesc: the dot-prefixed code symbols the other compiler's
        # objects refer to. PSL1GHT's headers are for the other compiler's libc: the hot files use none of them
        hot_flags = [f for f in flags if f != '-I' + inc] + ['-fno-asynchronous-unwind-tables', '-mcall-aixdesc'] + a.hot_flags.split()
        if a.pgo:                       # profile names relative to the object folder: the same in both builds
            pdir = os.path.join(OUT, 'pgo')
            if a.pgo == 'gen':
                hot_flags += ['-fprofile-generate', '-fprofile-info-section=gcov_info', '-fprofile-update=single']
            else:
                stamp = os.path.join(pdir, 'generated_sha256.txt')
                if not os.path.exists(stamp) or open(stamp).read().strip() != buildid.lifter_identity(a.gen)['generated_sha256']:
                    raise SystemExit('no profile of this translation in %s: run tools/ps3/pgo.py' % pdir)
                hot_flags += ['-fprofile-use=' + wsl_path(pdir), '-fprofile-partial-training', '-Wno-missing-profile', '-Wno-coverage-mismatch']
                hot_ver += ' profile ' + buildid.sha_files(sorted(glob.glob(os.path.join(pdir, '*.gcda'))), pdir)[:16]
            hot_flags += ['-fno-profile-values', '-fno-profile-reorder-functions']
        hot_obj = os.path.join(OUT, 'obj_hot_' + (a.pgo + '_' if a.pgo else '') + buildid.sha_bytes(' '.join(hot_flags).encode())[:8])
        os.makedirs(hot_obj, exist_ok=True)
        if a.pgo:
            hot_flags.append('-fprofile-prefix-path=' + wsl_path(hot_obj))
    lift = buildid.lifter_identity(a.gen)
    link_flags = ['-mcpu=cell', '-mhard-float', '-Wl,--gc-sections']
    ident, git = buildid.build_id('ps3', buildid.sha_bytes('\0'.join([comp['version'], hot_ver] + hot_flags + flags + gen_flags + link_flags + LIBS).encode()),
                                  lift['generated_sha256'])
    idc = os.path.join(OUT, 'build_id.c')
    buildid.build_id_c(idc, ident)
    srcs.append(idc)
    jobs, objs = [], []

    def own_flags(s):                   # the flags of one file's own
        return (gen_flags if s in gen else []) + (['-DNFS5_PGO_GEN'] if a.pgo == 'gen' and os.path.basename(s) == 'core.c' else [])
    for s in srcs:
        o = os.path.join(hot_obj if s in hot else obj, ('mbed_' if s in tls else '') + os.path.basename(s)[:-2] + '.o')
        objs.append(o)
        sig = cache.signature(s, ([hot_ver] + hot_flags if s in hot else flags) + own_flags(s))
        if not cache.current(o, sig):
            buildid.Objects.stale(o)
            jobs.append((s, o, sig))
    fails = 0

    def compile_one(j):
        extra = own_flags(j[0])
        if j[0] in hot:
            rc = wsl_run([PPU_GCC] + [wsl_flag(f) for f in hot_flags + extra] + ['-c', wsl_path(j[0]), '-o', wsl_path(j[1])])
            if not rc:
                buildid.Objects.done(j[1], j[2])
            return rc
        cmd = [gcc] + flags + extra + ['-c', j[0], '-o', j[1]]
        r = subprocess.run([str(c) for c in cmd], env=env(), capture_output=True, text=True)
        if r.returncode and 'internal compiler error' in r.stderr:
            # ppu-gcc 4.x crashes on some byte-swapped loads of constants at -O2 (reload_cse_simplify_operands):
            # that file is built at -O1
            print('ppu-gcc internal error in %s: built at -O1' % os.path.basename(j[0]))
            r = subprocess.run([str(c) for c in cmd if c != a.opt] + ['-O1'], env=env(), capture_output=True, text=True)
        if r.returncode:
            sys.stderr.write(r.stdout[-4000:] + r.stderr[-4000:] + '\n')
        rc = r.returncode
        if not rc:
            buildid.Objects.done(j[1], j[2])
        return rc
    with cf.ThreadPoolExecutor(max_workers=a.jobs) as ex:
        for (s, o, sig), rc in zip(jobs, ex.map(compile_one, jobs)):
            if rc:
                fails += 1
                print('compile failed:', s)
    if fails:
        raise SystemExit(1)
    extra_link = []
    if a.pgo == 'gen':                  # the dump and libgcov, as the newer compiler makes them; every counter kept
        o, lib = os.path.join(hot_obj, 'pgo_ps3.o'), os.path.join(hot_obj, 'libgcov13.a')
        src = subprocess.run(['wsl', '-e', PPU_GCC, '-print-file-name=libgcov.a'], capture_output=True, text=True).stdout.strip()
        if wsl_run([PPU_GCC, '-O2', '-mcpu=cell', '-w', '-mcall-aixdesc', '-c', wsl_path(os.path.join(ROOT, 'src', 'platform', 'ps3', 'pgo_ps3.c')),
                    '-o', wsl_path(o)]) or wsl_run(['cp', src, wsl_path(lib)]):
            raise SystemExit(1)
        objs.append(o)
        extra_link = [lib, '-Wl,--no-gc-sections']
    elf = os.path.join(OUT, 'nfspu.elf')
    rsp = os.path.join(OUT, 'objs.rsp')
    with open(rsp, 'w') as f:
        f.write('\n'.join('"%s"' % o.replace('\\', '/') for o in objs))
    if run([gcc] + link_flags + ['-o', elf, '@' + rsp, '-L' + os.path.join(PSL1GHT_OUT, 'ppu', 'lib')] + extra_link + LIBS):
        raise SystemExit('link failed')
    print('built %s (%d compiled, %.1f MB)' % (elf, len(jobs), os.path.getsize(elf) / 1048576))
    print('build id: ' + ident)
    sh = os.path.join(OUT, 'shaders')
    buildid.write_manifest(os.path.join(OUT, 'build_manifest.json'), {
        'build_id': ident, 'platform': 'ps3', 'git': git, 'compiler': comp, 'linker': buildid.tool_version([tool('ld')], env()),
        'hot_compiler': hot_ver, 'hot_flags': [f.replace(ROOT, '.') for f in hot_flags],
        'flags': [f.replace(ROOT, '.') for f in flags], 'generated_code_flags': [f.replace(ROOT, '.') for f in gen_flags],
        'link_flags': link_flags, 'libs': LIBS, 'object_folder': os.path.relpath(obj, ROOT), 'objects': len(objs), 'compiled_now': len(jobs),
        'lifter': lift, 'guest': buildid.guest_identity(a.data),
        'shaders': buildid.outputs(sorted(glob.glob(os.path.join(sh, '*.vpo')) + glob.glob(os.path.join(sh, '*.fpo')) + glob.glob(os.path.join(sh, '*.elf')))),
        'shader_compiler': buildid.outputs([os.path.join(WORK, 'tools', 'cgcomp', f) for f in ('cgcomp.exe', 'cg.dll')]),
        'spu_compiler': SPU_GCC, 'outputs': buildid.outputs([elf])})
    if a.package:
        import package
        package.make(elf, a.data or package.DEFAULT_DATA)


if __name__ == '__main__':
    main()
