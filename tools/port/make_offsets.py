"""Writes src/ff_offsets.inc: Fast & Furious's counterparts of the FH2 offsets the platform and fh2game.h use.

Usage: python -I make_offsets.py <fh2 exe> <ff exe> <map.json> <repo>
       python -I make_offsets.py --check <repo>

--check needs neither exe: it says which FH2 offsets the sources use that src/ff_offsets.inc doesn't list (found or
not), and fails if there are any. tests/run_platform_test.sh runs it, so a new game site added without Fast &
Furious's exe at hand is caught before it reaches Fast & Furious as a raw FH2 address: run the script with both exes.

Every hex constant in the platform's sources and fh2game.h that lies in FH2's image is looked up with resolve.py's
rules. Those found with confidence go in the table; the rest are listed at its end as comments, so the features that
need them stay off in Fast & Furious (game_rva gives 0) until they're added by hand, with how they were found, in
tools/port/manual.txt ("<fh2 rva> <ff rva> <c|d|s> <how>" lines: code, data, a string).
"""
import glob
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
TEXT_END = 0x1DB5000   # FH2's .text ends here (0x1000 + 0x1DB300F, rounded up)

# Hex constants in the sources that fall in FH2's image but aren't offsets of it: left out of the table. A new one
# shows up as a row whose source line isn't about the game; add it here with what it is.
NOT_OFFSETS = {
    0x10000: 'the lowest address read_memory reads from (db_guards.cpp)',
    0x10FFFF: 'the top Unicode code point (l10n.cpp)',
    0x2014B50: "a zip central directory entry's signature (car_packs.cpp)",
}


def sums(text, consts):
    """Offsets the sources compute: NAME + 0x.., 0x.. + 0x.. (an instruction inside a function, a vtable's slot)."""
    out = []
    for m in re.finditer(r'\b(RVA_\w+|k\w+|0x[0-9A-Fa-f]{5,9})\s*\+\s*(0x[0-9A-Fa-f]{1,4})\b', text):
        a, b = m.group(1), int(m.group(2), 16)
        base = int(a, 16) if a.startswith('0x') else consts.get(a)
        if base is not None:
            out.append(base + b)
    return out


def sources(repo):
    seen = {}
    files = sorted(glob.glob(os.path.join(repo, 'src', '*.cpp')) + glob.glob(os.path.join(repo, 'src', '*.hpp')) +
                   glob.glob(os.path.join(repo, 'src', '*.inc')) + [os.path.join(repo, 'include', 'fh2game.h')])
    consts = {}
    for f in files:
        for m in re.finditer(r'constexpr\s+(?:uintptr_t|uint32_t)\s+(\w+)\s*=\s*(0x[0-9A-Fa-f]{5,9})', open(f, encoding='utf-8', errors='replace').read()):
            consts.setdefault(m.group(1), int(m.group(2), 16))
    for f in files:
        if f.endswith('ff_offsets.inc'):
            continue
        for n, line in enumerate(open(f, encoding='utf-8', errors='replace'), 1):
            if 'kFF' in line:
                continue   # Fast & Furious's own offsets (settings.cpp's kFF...), not FH2's
            # Text in quotes is a message, not code: an offset the platform uses is in its code as a number.
            line = re.sub(r'"(?:\\.|[^"\\])*"', '""', line)
            for v in sums(line, consts):
                if 0x1000 <= v < 0x3A18000 and v not in NOT_OFFSETS:
                    seen.setdefault(v, '%s:%d' % (os.path.relpath(f, repo).replace('\\', '/'), n))
            for m in re.finditer(r'\b0x([0-9A-Fa-f]{5,9})\b', line):
                v = int(m.group(1), 16)
                if v >= 0x140000000:
                    v -= 0x140000000
                if 0x1000 <= v < 0x3A18000 and v not in NOT_OFFSETS:
                    seen.setdefault(v, '%s:%d' % (os.path.relpath(f, repo).replace('\\', '/'), n))
    return seen


def check(repo):
    listed = set()
    for line in open(os.path.join(repo, 'src', 'ff_offsets.inc'), encoding='utf-8'):
        m = re.match(r'\{0x([0-9A-Fa-f]+),', line) or re.match(r'//\s+0x([0-9A-Fa-f]+)\s', line)
        if m:
            listed.add(int(m.group(1), 16))
    new = sorted((v, where) for v, where in sources(repo).items() if v not in listed)
    for v, where in new:
        print('0x%07X (%s) is an FH2 offset src/ff_offsets.inc doesn\'t list' % (v, where))
    if new:
        print('run tools/port/make_offsets.py with both exes (and add what it can\'t find to tools/port/manual.txt)')
        return 1
    print('ok   tools/port: every FH2 offset the sources use is in src/ff_offsets.inc')
    return 0


def main():
    if len(sys.argv) == 3 and sys.argv[1] == '--check':
        sys.exit(check(sys.argv[2]))
    fh2, ff, mp, repo = sys.argv[1:5]
    seen = sources(repo)
    lst = os.path.join(os.path.dirname(os.path.abspath(mp)), 'rvas.txt')
    with open(lst, 'w') as f:
        for v in sorted(seen):
            f.write('%08X\n' % v)
    out = subprocess.run([sys.executable, '-I', os.path.join(HERE, 'resolve.py'), fh2, ff, mp, '--file', lst],
                         capture_output=True, text=True, check=True).stdout
    manual = {}
    mf = os.path.join(HERE, 'manual.txt')
    if os.path.exists(mf):
        for line in open(mf, encoding='utf-8'):
            line = line.split('#', 1)[0].strip()
            if line:
                a, b, k, *how = line.split()
                manual[int(a, 16)] = (int(b, 16), k, 'by hand: ' + ' '.join(how))
    rows, missing = [], []
    for line in out.splitlines():
        r, y, how = int(line[0:8], 16), line[9:17], line[18:58].strip()
        kind = how.split()[0] if how else ''
        if r in manual:
            y2, k, h = manual[r]
            rows.append((r, y2, {'c': 1, 'd': 2, 's': 3}[k], h))
            continue
        ok = None
        if y != '-' * 8:
            if kind.startswith(('func', 'insn', 'gap', 'anchor', 'vtable slot', 'called')):
                ok = 1
            elif kind in ('data', 'vtable', 'rtti', 'pointer'):
                ok = 1 if r < TEXT_END else 2   # a leaf function (no .pdata entry), paired by its callers
            elif kind == 'string':
                ok = 3
        if ok:
            rows.append((r, int(y, 16), ok, how.strip()))
        else:
            missing.append((r, how.strip()))
    # hand-found ones the sources compute rather than name (an instruction before a named one, say)
    have = {r for r, _, _, _ in rows}
    for r, (y2, k, h) in manual.items():
        if r not in have:
            rows.append((r, y2, {'c': 1, 'd': 2, 's': 3}[k], h))
    rows.sort()
    path = os.path.join(repo, 'src', 'ff_offsets.inc')
    with open(path, 'w', encoding='utf-8', newline='\n') as f:
        f.write('// Made by tools/port/make_offsets.py: FH2 offset -> Fast & Furious offset; 1 code, 2 data (a run of bytes:\n'
                '// game_rva also gives an offset into one, up to 0x400 bytes in), 3 a string. Edit tools/port/manual.txt, not\n'
                '// this, and run the script again.\n')
        for r, y, k, how in rows:
            f.write('{0x%07X, 0x%07X, %d},   // %s; %s\n' % (r, y, k, how[:70], seen.get(r, '')))
        f.write('// Not found in Fast & Furious (game_rva gives 0):\n')
        for r, how in missing:
            f.write('//   0x%07X  %s; %s\n' % (r, how[:80], seen.get(r, '')))
    print('%d found, %d not' % (len(rows), len(missing)))


if __name__ == '__main__':
    main()
