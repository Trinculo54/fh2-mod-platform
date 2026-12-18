"""Pairs the code and data of two builds of forza_durango_release_final.exe.

Forza Horizon 2 (24 Nov 2015, the build the platform was made for) and Forza Horizon 2 Presents Fast & Furious
(27 Jul 2015) are builds of the same code four months apart: most functions are the same instructions, only the
addresses they reach differ. This pairs them:

 1. every function chunk in .pdata is disassembled and hashed with its addresses masked: RIP-relative
    displacements, the targets of calls and jumps, and immediates that point into the image. Chunks whose hash is
    unique in both exes are paired.
 2. paired chunks are walked instruction by instruction: each address one reaches (a call's target, a RIP-relative
    load's) votes for the other's at the same instruction. A call target pairs two functions even when their hash
    isn't unique; the votes on data pair globals, vtables and strings.
 3. repeated until nothing new is paired.

Usage: python -I match_exes.py <fh2 exe> <other exe> <out.json>
The JSON holds "functions" ([fh2 rva, other rva] chunk starts), "data" ([fh2 rva, other rva, votes, rivals]).
"""
import bisect
import difflib
import hashlib
import json
import re
import sys
from collections import defaultdict

import capstone
import pefile

BASE = 0x140000000


class Exe:
    def __init__(self, path):
        self.pe = pefile.PE(path, fast_load=True)
        self.pe.parse_data_directories(directories=[pefile.DIRECTORY_ENTRY['IMAGE_DIRECTORY_ENTRY_EXCEPTION']])
        self.image = self.pe.get_memory_mapped_image()
        self.size = self.pe.OPTIONAL_HEADER.SizeOfImage
        self.text = next(s for s in self.pe.sections if s.Name.rstrip(b'\0') == b'.text')
        self.chunks = []  # (begin, end)
        seen = set()
        for e in self.pe.DIRECTORY_ENTRY_EXCEPTION:
            b, n = e.struct.BeginAddress, e.struct.EndAddress
            if b not in seen and n > b:
                seen.add(b)
                self.chunks.append((b, n))
        self.chunks.sort()
        self.starts = {b: n for b, n in self.chunks}
        self.md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
        self.cache = {}

    def insns(self, rva):
        """[(rva, size, mnemonic, op_str, targets)] for the chunk at rva; targets are the image addresses it reaches."""
        if rva in self.cache:
            return self.cache[rva]
        end = self.starts.get(rva)
        if end is None:
            return None
        out = []
        for a, sz, mn, ops in self.md.disasm_lite(self.image[rva:end], rva):
            targets = []
            if 'rip' in ops:
                m = re.search(r'rip ([+-]) (0x[0-9a-f]+|\d+)', ops)
                if m:
                    d = int(m.group(2), 0)
                    targets.append(('d', a + sz + (d if m.group(1) == '+' else -d)))
            elif mn == 'call' or mn.startswith('j') or mn.startswith('loop'):
                m = re.fullmatch(r'0x([0-9a-f]+)', ops)
                if m:
                    targets.append(('c' if mn == 'call' else 'j', int(m.group(1), 16)))
            else:
                for m in re.finditer(r'0x([0-9a-f]{9,})', ops):
                    v = int(m.group(1), 16)
                    if BASE <= v < BASE + self.size:
                        targets.append(('a', v - BASE))
            out.append((a, sz, mn, ops, targets))
        self.cache[rva] = out
        return out

    def tokens(self, rva, local_jumps=True):
        """The chunk's instructions with their addresses masked. local_jumps: a jump inside the chunk keeps its
        distance from the start (exact matching); without, it's masked too (fuzzy matching, where code moves)."""
        out = []
        start, end = rva, self.starts[rva]
        for a, sz, mn, ops, targets in self.insns(rva):
            if 'rip' in ops:
                ops = re.sub(r'rip [+-] (0x[0-9a-f]+|\d+)', 'rip+X', ops)
            elif targets and targets[0][0] in 'cj':
                t = targets[0][1]
                ops = ('L%x' % (t - start)) if local_jumps and start <= t < end else 'X'
            elif targets:
                ops = re.sub(r'0x[0-9a-f]{9,}', 'A', ops)
            out.append(mn + ' ' + ops)
        return out

    def norm_hash(self, rva):
        h = hashlib.blake2b(digest_size=12)
        for t in self.tokens(rva):
            h.update(t.encode())
            h.update(b';')
        return h.digest()


def align(a, b, x, y):
    """[(insn index in a's chunk x, in b's chunk y)] of the instructions that line up."""
    ta, tb = a.tokens(x, False), b.tokens(y, False)
    if ta == tb:
        return [(i, i) for i in range(len(ta))]
    sm = difflib.SequenceMatcher(None, ta, tb, autojunk=False)
    out = []
    for i, j, n in sm.get_matching_blocks():
        out.extend((i + k, j + k) for k in range(n))
    return out


def similarity(a, b, x, y):
    ta, tb = a.tokens(x, False), b.tokens(y, False)
    if not ta or not tb or max(len(ta), len(tb)) > 3 * min(len(ta), len(tb)):
        return 0.0
    sm = difflib.SequenceMatcher(None, ta, tb, autojunk=False)
    if sm.real_quick_ratio() < 0.6 or sm.quick_ratio() < 0.6:
        return 0.0
    return sm.ratio()


def main():
    a, b, out = Exe(sys.argv[1]), Exe(sys.argv[2]), sys.argv[3]
    print('chunks: %d and %d' % (len(a.chunks), len(b.chunks)), flush=True)

    def hashes(e, name):
        by = defaultdict(list)
        for i, (r, _) in enumerate(e.chunks):
            by[e.norm_hash(r)].append(r)
            if i % 20000 == 0:
                print('  %s: %d/%d' % (name, i, len(e.chunks)), flush=True)
        return by

    ha, hb = hashes(a, 'fh2'), hashes(b, 'other')
    pairs = {}
    for h, ra in ha.items():
        rb = hb.get(h)
        if rb and len(ra) == 1 and len(rb) == 1:
            pairs[ra[0]] = rb[0]
    print('unique hash pairs: %d' % len(pairs), flush=True)

    # Same hash but several of them on each side, or a few instructions changed: paired by the calls that reach
    # them, and by their place between paired neighbours (the linker kept the order).
    data_votes = defaultdict(lambda: defaultdict(int))
    walked = set()
    aligned = {}
    rounds = 0
    while True:
        rounds += 1
        call_votes = defaultdict(lambda: defaultdict(int))
        for x, y in [(x, y) for x, y in pairs.items() if (x, y) not in walked]:
            walked.add((x, y))
            ia, ib = a.insns(x), b.insns(y)
            if ia is None or ib is None:
                continue
            al = align(a, b, x, y)
            aligned[x] = al
            for i, j in al:
                ta, tb = ia[i][4], ib[j][4]
                if len(ta) != len(tb):
                    continue
                for (ka, va), (kb, vb) in zip(ta, tb):
                    if ka != kb:
                        continue
                    if ka in 'cj':
                        if va in a.starts and vb in b.starts:
                            call_votes[va][vb] += 1
                        elif ka == 'c' or not (x <= va < a.starts[x]):
                            data_votes[va][vb] += 1   # a leaf function (no .pdata entry), or a jump out of the chunk
                    else:
                        data_votes[va][vb] += 1
        new = 0
        taken = set(pairs.values())
        for va, cands in call_votes.items():
            if va in pairs:
                continue
            vb, n = max(cands.items(), key=lambda kv: kv[1])
            if len(cands) == 1 and vb not in taken:
                pairs[va] = vb
                taken.add(vb)
                new += 1
        print('round %d: %d new function pairs by calls (%d in all)' % (rounds, new, len(pairs)), flush=True)
        if new:
            continue
        # The gaps between paired neighbours.
        anchors = sorted(pairs.items())
        bstarts = [s for s, _ in b.chunks]
        astarts = [s for s, _ in a.chunks]
        for (x1, y1), (x2, y2) in zip(anchors, anchors[1:]):
            if not y1 < y2:
                continue
            ga = [s for s in astarts[bisect.bisect_right(astarts, x1):bisect.bisect_left(astarts, x2)] if s not in pairs]
            gb = [s for s in bstarts[bisect.bisect_right(bstarts, y1):bisect.bisect_left(bstarts, y2)] if s not in taken]
            if not ga or not gb or len(ga) * len(gb) > 400:
                continue
            scored = sorted(((similarity(a, b, s, t), s, t) for s in ga for t in gb), reverse=True)
            for score, s, t in scored:
                if score < 0.7:
                    break
                if s in pairs or t in taken:
                    continue
                pairs[s] = t
                taken.add(t)
                new += 1
        print('round %d: %d new function pairs by place (%d in all)' % (rounds, new, len(pairs)), flush=True)
        if not new:
            break

    # Vtables: a run of pointers to paired functions in .rdata, found again from the pairs.
    def ptr_runs(e):
        out = {}
        for rd in e.pe.sections:
            if rd.Name.rstrip(b'\0') not in (b'.rdata', b'.data'):
                continue
            lo, hi = rd.VirtualAddress, rd.VirtualAddress + rd.Misc_VirtualSize
            for off in range(lo, hi - 8, 8):
                v = int.from_bytes(e.image[off:off + 8], 'little')
                if BASE <= v < BASE + e.size and (v - BASE) in e.starts:
                    out[off] = v - BASE
        return out
    pa, pb = ptr_runs(a), ptr_runs(b)
    by_three = defaultdict(list)
    for off in pb:
        if off + 8 in pb and off + 16 in pb:
            by_three[(pb[off], pb[off + 8], pb[off + 16])].append(off)
    vt = 0
    for off in pa:
        if off - 8 in pa or off + 16 not in pa or off + 8 not in pa:
            continue   # vtables only from their first slot
        key = tuple(pairs.get(pa[off + k]) for k in (0, 8, 16))
        if None in key:
            continue
        hits = by_three.get(key, [])
        if len(hits) == 1:
            data_votes[off][hits[0]] += 1000   # stronger than any instruction's vote
            vt += 1
    print('vtables by their slots: %d' % vt, flush=True)

    data = []
    for va, cands in data_votes.items():
        vb, n = max(cands.items(), key=lambda kv: kv[1])
        rivals = sum(c for k, c in cands.items() if k != vb)
        data.append([va, vb, n, rivals])
    data.sort()
    with open(out, 'w') as f:
        json.dump({'functions': sorted(pairs.items()), 'data': data,
                   'aligned': {str(k): v for k, v in aligned.items() if v and any(i != j for i, j in v) or len(a.insns(k) or []) != len(b.insns(pairs[k]) or [])}}, f)
    print('functions %d, data %d' % (len(pairs), len(data)))


if __name__ == '__main__':
    main()
