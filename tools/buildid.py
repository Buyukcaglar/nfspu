"""Write build_id.c: the commit, whether the tree had changes, and the lifted image's hash.

  python -I tools/buildid.py OUT.c
"""
import hashlib
import os
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def git(*a):
    r = subprocess.run(('git', '-C', ROOT) + a, capture_output=True, text=True)
    return r.stdout.strip() if r.returncode == 0 else ''


def main():
    commit = git('rev-parse', '--short=12', 'HEAD') or 'no commit'
    dirty = ' + changes' if git('status', '--porcelain', '--untracked-files=no') else ''
    table = os.path.join(ROOT, '_work', 'gen', 'nfs5_table.c')
    gen = hashlib.sha256(open(table, 'rb').read()).hexdigest()[:12] if os.path.exists(table) else 'none'
    text = 'const char nfs5_build_id[] = "%s%s, function table %s";\n' % (commit, dirty, gen)
    out = sys.argv[1]
    if not os.path.exists(out) or open(out).read() != text:
        with open(out, 'w') as f:
            f.write(text)


if __name__ == '__main__':
    main()
