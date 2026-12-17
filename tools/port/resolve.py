"""Finds Fast & Furious's counterpart of FH2 offsets, with the pairs match_exes.py made.

Usage: python -I resolve.py <fh2 exe> <other exe> <map.json> <rva>... | --file <list>
Prints one line per offset: fh2 rva, other rva (or -), how it was found, and the bytes there in each exe.

An offset is resolved as
  func   the start of a paired chunk
  insn   an instruction inside a paired chunk, by its index (the two chunks having the same instructions)
  data   a global, vtable or string a paired instruction reaches, with no rival votes
  near   data within 0x400 bytes after a resolved one, at the same distance, when the bytes there agree
"""
import bisect
import json
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
TEXT_END = 0x1DB5000   # FH2's .text ends here; the other's ends a little later, under 0x1DDC000
from match_exes import Exe, align, similarity  # noqa: E402


def cstring(e, r):
    """The NUL-terminated text at r (with its NUL), if it's printable text of 4 characters or more and starts there."""
    if r and e.image[r - 1] not in (0,):
        return None
    end = e.image.find(b'\0', r, r + 512)
    s = e.image[r:end]
    if end < 0 or len(s) < 4 or any(ch < 0x20 or ch > 0x7e for ch in s):
        return None
    return s + b'\0'


def find_all(e, s):
    out, at = [], e.image.find(s)
    while at != -1 and len(out) < 10:
        if at == 0 or e.image[at - 1] == 0:
            out.append(at)
        at = e.image.find(s, at + 1)
    return out


def main():
    args = sys.argv[1:]
    a, b = Exe(args[0]), Exe(args[1])
    m = json.load(open(args[2]))
    rvas = []
    rest = args[3:]
    if rest and rest[0] == '--file':
        for line in open(rest[1]):
            line = line.split('#')[0].strip()
            if line:
                rvas.append(int(line, 16))
    else:
        rvas = [int(x, 16) for x in rest]
    funcs = {x: y for x, y in m['functions']}
    data = {x: (y, n, r) for x, y, n, r in m['data']}
    data_keys = sorted(data)
    starts = [s for s, _ in a.chunks]
    bstarts = [s for s, _ in b.chunks]
    fkeys = sorted(funcs)
    paired_b = set(funcs.values())

    def chunk_of(rva):
        i = bisect.bisect_right(starts, rva) - 1
        if i < 0:
            return None
        s = starts[i]
        return s if rva < a.starts[s] else None

    xref_b = {}

    def xrefs():
        """Other exe: data address -> the chunks whose instructions reach it."""
        if not xref_b:
            for c, _ in b.chunks:
                for _, _, _, _, t in b.insns(c):
                    for k, v in t:
                        if k == 'd':
                            xref_b.setdefault(v, set()).add(c)
        return xref_b

    def text_at(e, v):
        """(bytes as stored, with their terminator) of a narrow or wide string of 4+ characters at v, or None."""
        n = cstring(e, v)
        if n:
            return n
        raw = e.image[v:v + 512]
        end = 0
        while end + 1 < len(raw) and (raw[end] or raw[end + 1]):
            end += 2
        w = raw[:end]
        if end >= 8 and all(32 <= w[i] < 127 and w[i + 1] == 0 for i in range(0, end, 2)):
            return w + b'\0\0'
        return None

    def anchor(c):
        """The other's chunk that reaches the same strings as c, when c reaches some and exactly one does."""
        texts = set()
        for _, _, _, _, t in a.insns(c):
            for k, v in t:
                if k == 'd' and 0 <= v < a.size:
                    x = text_at(a, v)
                    if x:
                        texts.add(x)
        if not texts:
            return None, 0
        common = None
        for x in texts:
            hits, at = set(), b.image.find(x)
            while at != -1 and len(hits) < 20:
                hits |= xrefs().get(at, set())
                at = b.image.find(x, at + 1)
            common = hits if common is None else common & hits
        return (next(iter(common)), len(texts)) if common and len(common) == 1 else (None, len(texts))

    def texts_of(e, c):
        out = set()
        for _, _, _, _, t in e.insns(c):
            for k, v in t:
                if k == 'd' and 0 <= v < e.size:
                    x = text_at(e, v)
                    if x:
                        out.add(x)
        return out

    def shared_texts(c, y0):
        ta = texts_of(a, c)
        return len(ta & texts_of(b, y0)), len(ta)

    calls_a = {}

    def via_calls(r):
        """A function FH2 calls from paired code: what the other's instruction there calls."""
        if not calls_a:
            for x, _ in a.chunks:
                for a_, _, mn, _, t in a.insns(x) or []:
                    for k, v in t:
                        if k in 'cj' and not (x <= v < a.starts[x]):
                            calls_a.setdefault(v, []).append((x, a_))
        found = {}
        for x, site in calls_a.get(r, [])[:40]:
            y0 = funcs.get(x)
            if y0 is None:
                y0 = anchor(x)[0]
            if y0 is None:
                continue
            ia, ib = a.insns(x), b.insns(y0)
            pos = {i: j for i, j in align(a, b, x, y0)}
            for i, (xa, _, mn, _, t) in enumerate(ia):
                if xa == site and i in pos:
                    _, _, mb, _, tb = ib[pos[i]]
                    if mb == mn and tb and tb[0][0] in 'cj':
                        found[tb[0][1]] = found.get(tb[0][1], 0) + 1
        if len(found) == 1:
            (y, n), = found.items()
            return y, 'called from %d paired site(s)' % n
        return None

    slots_a = {}

    def via_slot(c, r):
        """A function in a vtable's slot: the same slot of the other's vtable (found by RTTI)."""
        if not slots_a:
            for sec in a.pe.sections:
                if sec.Name.rstrip(b'\0') not in (b'.rdata', b'.data'):
                    continue
                lo, hi = sec.VirtualAddress, sec.VirtualAddress + sec.Misc_VirtualSize
                for off in range(lo, hi - 8, 8):
                    v = int.from_bytes(a.image[off:off + 8], 'little') - 0x140000000
                    if 0 < v < TEXT_END:
                        slots_a.setdefault(v, []).append(off)
        found = set()
        for slot in slots_a.get(c if c is not None else r, [])[:20]:
            m = rtti_slot(slot) or rtti_vtable(slot)
            if m and m[0] is not None:
                p = int.from_bytes(b.image[m[0]:m[0] + 8], 'little') - 0x140000000
                if 0 < p < TEXT_END:
                    found.add(p)
        if len(found) == 1:
            y = found.pop()
            return in_pair(c, y, r, 'vtable slot') if c is not None else (y, 'vtable slot (a leaf)')
        return None

    def in_pair(c, y0, r, how):
        if r == c:
            return y0, how
        ia, ib = a.insns(c), b.insns(y0)
        pos = {i: j for i, j in align(a, b, c, y0)}
        for i, (x, sx, _, _, _) in enumerate(ia):
            if x <= r < x + sx:
                if i not in pos:
                    return None, 'insn %d of %x+%x isn\'t in the other' % (i, c, r - c)
                y, sy, _, _, _ = ib[pos[i]]
                if r != x and sx != sy:
                    return None, 'insn differs in size'
                return y + (r - x), how + '-insn'
        return None, 'not an instruction'

    def resolve(r):
        c = chunk_of(r)
        if c is not None:
            y_anchor, n_texts = anchor(c)
            if c in funcs:
                y0 = funcs[c]
                exact = a.tokens(c, False) == b.tokens(y0, False)
                if y_anchor is not None and y_anchor != y0:
                    return in_pair(c, y_anchor, r, 'anchor %d strings (not %x)' % (n_texts, y0))
                if exact:
                    return in_pair(c, y0, r, 'func')
                if n_texts and y_anchor is None:
                    have, n = shared_texts(c, y0)
                    if 2 * have < n:
                        return None, 'func~ %x, but only %d of its %d strings are in it' % (y0, have, n)
                return in_pair(c, y0, r, 'func~%.2f' % similarity(a, b, c, y0))
            if y_anchor is not None:
                return in_pair(c, y_anchor, r, 'anchor %d strings' % n_texts)
            v = via_slot(c, r)
            if v:
                return v
            if r == c:
                v = via_calls(r)
                if v:
                    return v
            cands = candidates(c)
            if not n_texts and cands and cands[0][0] >= 0.9 and (len(cands) == 1 or cands[1][0] < cands[0][0] - 0.05):
                return in_pair(c, cands[0][1], r, 'gap %.2f' % cands[0][0])
            return None, 'unpaired %x+%x; candidates %s' % (c, r - c, ' '.join('%x:%.2f' % (y, s) for s, y in cands[:3]))
        if r < TEXT_END:
            v = via_slot(None, r) or via_calls(r)
            if v:
                return v
        s = cstring(a, r)
        if s:
            hits = find_all(b, s)
            if len(hits) == 1:
                return hits[0], 'string %r' % s[:-1][:24].decode('latin1')
            return None, 'string %r found %d times' % (s[:-1][:24].decode('latin1'), len(hits))
        v = rtti_vtable(r)
        if v:
            return v
        v = rtti_slot(r)
        if v:
            return v
        v = pointer_to(r)
        if v:
            return v
        v = vtable(r)
        if v and v[0] is not None:
            return v
        if r in data:
            y, n, rivals = data[r]
            if not rivals or n >= 10 * rivals:
                return y, 'data %d votes' % n + (', %d rival' % rivals if rivals else '')
            return None, 'data %d votes, %d rival' % (n, rivals)
        if v:
            return v
        i = bisect.bisect_right(data_keys, r) - 1
        if i >= 0 and r - data_keys[i] <= 0x400:
            k = data_keys[i]
            y, n, rivals = data[k]
            if not rivals:
                return y + (r - k), 'near %x+%x (%d votes)' % (k, r - k, n)
        return None, 'unreached data'

    def candidates(c):
        """[(similarity, other chunk)] in the gap between c's paired neighbours, best first."""
        i = bisect.bisect_left(fkeys, c)
        lo = fkeys[i - 1] if i else None
        hi = fkeys[i] if i < len(fkeys) else None
        y1 = funcs[lo] if lo is not None else 0
        y2 = funcs[hi] if hi is not None else b.size
        if y2 <= y1:
            return []
        taken = paired_b
        gb = [s for s in bstarts[bisect.bisect_right(bstarts, y1):bisect.bisect_left(bstarts, y2)] if s not in taken]
        out = sorted(((similarity(a, b, c, t), t) for t in gb[:200]), reverse=True)
        out = [x for x in out if x[0] > 0]
        if not out or out[0][0] < 0.9:
            out = sorted(out + global_candidates(c), reverse=True)
        return out

    def global_candidates(c):
        """Anywhere in the other exe: its unpaired chunks of about the same length."""
        n = len(a.insns(c))
        if n < 6:
            return []
        out = []
        for t in bstarts:
            if t in paired_b:
                continue
            ib = b.insns(t)
            if not ib or abs(len(ib) - n) > max(3, n // 4):
                continue
            s = similarity(a, b, c, t)
            if s >= 0.75:
                out.append((s, t))
        return sorted(out, reverse=True)[:5]

    def col_name(e, r):
        """(class name, offset, cd offset) of the vtable at r, by its Complete Object Locator at r-8 (MSVC RTTI)."""
        p = int.from_bytes(e.image[r - 8:r], 'little') - 0x140000000
        if not 0 < p < e.size - 24:
            return None
        sig, off, cd, td = struct.unpack_from('<IIII', e.image, p)
        if sig != 1 or not 0 < td < e.size - 16:
            return None
        end = e.image.find(b'\0', td + 16, td + 16 + 512)
        name = e.image[td + 16:end]
        return (name, off, cd) if name.startswith(b'.?A') else None

    rtti_b = {}

    def rtti_index():
        if rtti_b:
            return rtti_b
        for rd in b.pe.sections:
            if rd.Name.rstrip(b'\0') not in (b'.rdata', b'.data'):
                continue
            lo, hi = rd.VirtualAddress, rd.VirtualAddress + rd.Misc_VirtualSize
            for off in range(lo + 8, hi, 8):
                k = col_name(b, off)
                if k:
                    rtti_b.setdefault(k, []).append(off)
        return rtti_b

    def rtti_vtable(r):
        k = col_name(a, r)
        if not k:
            return None
        hits = rtti_index().get(k, [])
        if len(hits) == 1:
            return hits[0], 'rtti %s' % k[0].decode('latin1')[:40]
        return None, 'rtti %s: %d places' % (k[0].decode('latin1')[:40], len(hits))

    def rtti_slot(r):
        """A slot inside a vtable: its vtable found by RTTI walking back, and the same slot in the other's."""
        text = next(x for x in a.pe.sections if x.Name.rstrip(b'\0') == b'.text')
        lo, hi = text.VirtualAddress, text.VirtualAddress + text.Misc_VirtualSize
        for back in range(0, 0x800, 8):
            p = int.from_bytes(a.image[r - back:r - back + 8], 'little') - 0x140000000
            if not lo <= p < hi:
                return None   # not a run of code pointers back to here: not a vtable's slot
            if back and col_name(a, r - back):
                v = rtti_vtable(r - back)
                if v and v[0] is not None:
                    return v[0] + back, 'rtti slot +0x%x of %s' % (back, v[1][5:])
                return None
        return None

    def pointer_to(r):
        """A qword holding a pointer to a string the other exe has too: the one qword there that points to its."""
        p = int.from_bytes(a.image[r:r + 8], 'little') - 0x140000000
        if not 0 < p < a.size:
            return None
        t = cstring(a, p)
        if not t:
            return None
        hits = find_all(b, t)
        if len(hits) != 1:
            return None
        needle = (0x140000000 + hits[0]).to_bytes(8, 'little')
        refs, at = [], b.image.find(needle)
        while at != -1 and len(refs) < 3:
            if at % 8 == 0:
                refs.append(at)
            at = b.image.find(needle, at + 1)
        if len(refs) == 1:
            return refs[0], 'pointer to %r' % t[:-1][:24].decode('latin1')
        return None, 'pointer to %r: %d places' % (t[:-1][:24].decode('latin1'), len(refs))

    def vtable(r):
        """A vtable (or a run of pointers to functions) found again by its slots' pairs."""
        slots = []
        for k in range(0, 64, 8):
            p = int.from_bytes(a.image[r + k:r + k + 8], 'little') - 0x140000000
            if not 0 <= p < a.size:
                break
            if p in a.starts:
                slots.append(funcs.get(p, -1))
            elif p in data and not data[p][2]:
                slots.append(data[p][0])
            else:
                slots.append(None)
        known = [(k, s) for k, s in enumerate(slots) if s not in (None, -1)]
        if len(known) < 2:
            return None
        k0, s0 = known[0]
        needle = (0x140000000 + s0).to_bytes(8, 'little')
        hits = []
        at = b.image.find(needle)
        while at != -1 and len(hits) < 50:
            base = at - 8 * k0
            if all(int.from_bytes(b.image[base + 8 * k:base + 8 * k + 8], 'little') - 0x140000000 == s for k, s in known):
                hits.append(base)
            at = b.image.find(needle, at + 1)
        if len(hits) == 1:
            return hits[0], 'vtable %d slots' % len(known)
        return None, 'vtable %d slots, %d places' % (len(known), len(hits))

    for r in rvas:
        y, how = resolve(r)
        ba = a.image[r:r + 12].hex()
        bb = b.image[y:y + 12].hex() if y is not None else ''
        same = 'same' if y is not None and ba == bb else ''
        print('%08X %s %-40s %s %s %s' % (r, ('%08X' % y) if y is not None else '-' * 8, how, ba, bb, same))


if __name__ == '__main__':
    main()
