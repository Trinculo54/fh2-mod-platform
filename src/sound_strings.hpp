// The game's FMOD string table, with car packs' engine sound paths added (car_packs.cpp).
//
// FH2 plays a car's engine from media\audio\fmodanthem\durango\PG_<engine MediaName>.bank and asks FMOD Studio for
// its events by path, event:/Master/PG_Cars/PG_<name>/PG_<name>_Engine and the rest. FMOD Studio (1.x) looks a path
// up only in the string tables it has loaded, and the game loads one: MasterBank.strings.bank's, which holds the
// stock cars' paths. A bank's own string table isn't read (a pack car with a bank of its own under a new name was
// silent, 6 Dec 2026), so a pack's engine sound under a new name needs its paths in that table. The platform
// writes a copy of the game's MasterBank.strings.bank with the paths of the pack banks' own tables added, where the
// game reads it ahead of its own.
//
// A string table (the STDT chunk) is a radix tree of the paths. Its layout, as FMOD Studio 1.x's own tool writes it:
//   u32 0
//   count(2N+1) count(8)   N nodes of 8 bytes: [u24 its label's offset in the pool (0xFFFFFF: none) | u8 the
//                          label's first character, lower case] [u24 its first child (a leaf: its GUID's index) |
//                          u8 its child count]
//   count(2G+1) count(16)  G GUIDs, sorted as FMOD compares them (Data1, Data2, Data3, then Data4's bytes)
//   count(P)               the pool: every labelled node's label, each its own, ending in a 0
//   count(G)               G u32: each GUID's leaf node
//   count(N)               N u32: each node's parent (the root's 0xFFFFFFFF)
// A "count" is 15 bits a 16-bit word, the top bit saying another word follows. Children are kept in the order they
// were added, and the tree is laid out depth first: a node's children take the next places when the walk reaches
// it. A path that ends where another goes on ends in a child with no label. Lookups ignore letter case.
//
// merge() keeps the game's tree as it is, adds each path at the end of its parent's children, and lays the tree out
// the same way, with the labels it hasn't changed at their old places in the pool and new ones at its end: with no
// path added it gives the game's table back byte for byte. Pure logic: tests\sound_strings_test.cpp checks it.
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace sound_strings {

using Guid = std::array<uint8_t, 16>;

struct Node {
    std::string label;
    std::vector<uint32_t> kids;   // node indices
    int guid = -1;                // a leaf's GUID (index into Table::guids)
    uint32_t pool_at = 0xFFFFFFFFu; // where its label is in the pool, while unchanged
};

struct Table {
    std::vector<Node> nodes;      // nodes[0] is the root
    std::vector<Guid> guids;
    std::string pool;
};

inline uint32_t u32(const std::string& s, std::size_t at) {
    uint32_t v;
    std::memcpy(&v, s.data() + at, 4);
    return v;
}

inline bool read_count(const std::string& s, std::size_t& at, uint64_t& out) {
    out = 0;
    for (int shift = 0; shift < 60; shift += 15) {
        if (at + 2 > s.size()) return false;
        const uint16_t w = static_cast<uint16_t>(static_cast<uint8_t>(s[at]) | (static_cast<uint8_t>(s[at + 1]) << 8));
        at += 2;
        out |= static_cast<uint64_t>(w & 0x7FFF) << shift;
        if (!(w & 0x8000)) return true;
    }
    return false;
}

inline void put_count(std::string& out, uint64_t n) {
    while (true) {
        const uint16_t w = n < 0x8000 ? static_cast<uint16_t>(n) : static_cast<uint16_t>((n & 0x7FFF) | 0x8000);
        out.push_back(static_cast<char>(w & 0xFF));
        out.push_back(static_cast<char>(w >> 8));
        if (n < 0x8000) return;
        n >>= 15;
    }
}

inline void put_u32(std::string& out, uint32_t v) {
    for (int i = 0; i < 4; ++i) out.push_back(static_cast<char>((v >> (8 * i)) & 0xFF));
}

inline char lower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }

// FMOD's order of GUIDs: Data1 (u32), Data2 (u16), Data3 (u16) as numbers, then Data4's 8 bytes.
inline bool guid_less(const Guid& a, const Guid& b) {
    uint32_t a1, b1;
    uint16_t a2, b2, a3, b3;
    std::memcpy(&a1, a.data(), 4), std::memcpy(&b1, b.data(), 4);
    if (a1 != b1) return a1 < b1;
    std::memcpy(&a2, a.data() + 4, 2), std::memcpy(&b2, b.data() + 4, 2);
    if (a2 != b2) return a2 < b2;
    std::memcpy(&a3, a.data() + 6, 2), std::memcpy(&b3, b.data() + 6, 2);
    if (a3 != b3) return a3 < b3;
    return std::memcmp(a.data() + 8, b.data() + 8, 8) < 0;
}

// The STDT chunk's data as a Table; false when it isn't one (out of range anywhere, or not a tree).
inline bool parse(const std::string& s, Table& t) {
    t = Table{};
    if (s.size() < 4) return false;
    std::size_t at = 4;
    uint64_t n2, size, g2, gsize, pool, gcount, pcount;
    if (!read_count(s, at, n2) || !read_count(s, at, size) || size != 8 || !(n2 & 1)) return false;
    const uint64_t n = n2 / 2;
    const std::size_t nodes_at = at;
    if (n == 0 || n > 0xFFFFFF || nodes_at + 8 * n > s.size()) return false;
    at += 8 * n;
    if (!read_count(s, at, g2) || !read_count(s, at, gsize) || gsize != 16 || !(g2 & 1)) return false;
    const uint64_t g = g2 / 2;
    if (g > 0xFFFFFF || at + 16 * g > s.size()) return false;
    t.guids.resize(g);
    for (uint64_t i = 0; i < g; ++i) std::memcpy(t.guids[i].data(), s.data() + at + 16 * i, 16);
    at += 16 * g;
    if (!read_count(s, at, pool) || at + pool > s.size()) return false;
    t.pool = s.substr(at, pool);
    at += pool;
    if (!read_count(s, at, gcount) || gcount != g || at + 4 * g > s.size()) return false;
    at += 4 * g;
    if (!read_count(s, at, pcount) || pcount != n || at + 4 * n != s.size()) return false;
    t.nodes.resize(n);
    std::vector<uint8_t> seen(n, 0);
    seen[0] = 1;
    for (uint64_t i = 0; i < n; ++i) {
        const uint32_t a = u32(s, nodes_at + 8 * i), c = u32(s, nodes_at + 8 * i + 4);
        const uint32_t x = a & 0xFFFFFF, first = c & 0xFFFFFF, count = c >> 24;
        Node& node = t.nodes[i];
        if (x != 0xFFFFFF) {
            const std::size_t end = t.pool.find('\0', x);
            if (x >= t.pool.size() || end == std::string::npos) return false;
            node.label   = t.pool.substr(x, end - x);
            node.pool_at = x;
        }
        if (count == 0) {
            if (i == 0 || first >= g) return false;
            node.guid = static_cast<int>(first);
        } else {
            if (first + count > n) return false;
            for (uint32_t k = first; k < first + count; ++k) {
                if (k == 0 || seen[k]) return false;   // each node is one node's child, and the root no one's
                seen[k] = 1;
                node.kids.push_back(k);
            }
        }
    }
    for (uint64_t i = 0; i < n; ++i)
        if (!seen[i]) return false;
    return true;
}

// Every path in the table with its GUID, in tree order.
inline std::vector<std::pair<Guid, std::string>> paths(const Table& t) {
    std::vector<std::pair<Guid, std::string>> out;
    if (t.nodes.empty()) return out;
    std::vector<std::pair<uint32_t, std::string>> stack{{0u, std::string{}}};
    while (!stack.empty()) {
        auto [i, prefix] = std::move(stack.back());
        stack.pop_back();
        const Node& node = t.nodes[i];
        prefix += node.label;
        if (node.kids.empty()) {
            if (node.guid >= 0) out.emplace_back(t.guids[node.guid], prefix);
            continue;
        }
        for (auto k = node.kids.rbegin(); k != node.kids.rend(); ++k) stack.emplace_back(*k, prefix);
    }
    return out;
}

enum class Added { added, there, path_taken, guid_taken };

// Adds path -> guid. there: the table has it already, with that GUID; path_taken: with another GUID; guid_taken: the
// GUID is another path's. The table is unchanged unless it's added.
inline Added add(Table& t, const std::string& path, const Guid& guid) {
    if (t.nodes.empty()) t.nodes.emplace_back();
    for (const auto& [g, p] : paths(t)) {
        const bool same_path = p.size() == path.size() &&
                               std::equal(p.begin(), p.end(), path.begin(), [](char a, char b) { return lower(a) == lower(b); });
        if (same_path) return g == guid ? Added::there : Added::path_taken;
        if (g == guid) return Added::guid_taken;
    }
    const int gi = static_cast<int>(t.guids.size());
    t.guids.push_back(guid);
    uint32_t at = 0;
    std::size_t done = 0;
    while (true) {
        const std::string rest = path.substr(done);
        if (rest.empty()) {
            Node leaf;
            leaf.guid = gi;
            t.nodes.push_back(leaf);
            t.nodes[at].kids.push_back(static_cast<uint32_t>(t.nodes.size() - 1));
            return Added::added;
        }
        uint32_t hit = 0;
        bool found = false;
        for (uint32_t k : t.nodes[at].kids)
            if (!t.nodes[k].label.empty() && lower(t.nodes[k].label[0]) == lower(rest[0])) {
                hit = k, found = true;
                break;
            }
        if (!found) {
            Node leaf;
            leaf.label = rest;
            leaf.guid  = gi;
            t.nodes.push_back(leaf);
            t.nodes[at].kids.push_back(static_cast<uint32_t>(t.nodes.size() - 1));
            return Added::added;
        }
        const std::string label = t.nodes[hit].label;
        std::size_t n = 0;
        while (n < label.size() && n < rest.size() && lower(label[n]) == lower(rest[n])) ++n;
        if (n < label.size()) {   // the path leaves the label part way: hit keeps the shared part, its old self below
            Node tail;
            tail.label = label.substr(n);
            tail.kids  = t.nodes[hit].kids;
            tail.guid  = t.nodes[hit].guid;
            t.nodes.push_back(tail);
            Node& h   = t.nodes[hit];
            h.label   = label.substr(0, n);
            h.kids    = {static_cast<uint32_t>(t.nodes.size() - 1)};
            h.guid    = -1;
            h.pool_at = 0xFFFFFFFFu;
        } else if (t.nodes[hit].kids.empty()) {   // a leaf the path goes on from: its own end becomes a child
            Node end;
            end.guid = t.nodes[hit].guid;
            t.nodes.push_back(end);
            t.nodes[hit].kids = {static_cast<uint32_t>(t.nodes.size() - 1)};
            t.nodes[hit].guid = -1;
        }
        at = hit;
        done += n;
    }
}

// The table as STDT chunk data, laid out as FMOD's tool does (see the top).
inline std::string write(const Table& t) {
    std::vector<uint32_t> order{0};          // place -> node
    std::vector<uint32_t> first(t.nodes.size(), 0), parent{0xFFFFFFFFu};
    // depth first: when the walk reaches a node, its children take the next places
    std::vector<uint32_t> walk{0};
    std::vector<uint32_t> place_of(t.nodes.size(), 0);
    while (!walk.empty()) {
        const uint32_t i = walk.back();
        walk.pop_back();
        first[i] = static_cast<uint32_t>(order.size());
        for (uint32_t k : t.nodes[i].kids) {
            place_of[k] = static_cast<uint32_t>(order.size());
            order.push_back(k);
            parent.push_back(place_of[i]);
        }
        for (auto k = t.nodes[i].kids.rbegin(); k != t.nodes[i].kids.rend(); ++k) walk.push_back(*k);
    }
    std::vector<uint32_t> sorted(t.guids.size());
    for (uint32_t i = 0; i < sorted.size(); ++i) sorted[i] = i;
    std::sort(sorted.begin(), sorted.end(), [&](uint32_t a, uint32_t b) { return guid_less(t.guids[a], t.guids[b]); });
    std::vector<uint32_t> rank(t.guids.size());
    for (uint32_t r = 0; r < sorted.size(); ++r) rank[sorted[r]] = r;
    std::string pool = t.pool;
    std::string records;
    std::vector<uint32_t> g2n(t.guids.size(), 0);
    for (uint32_t place = 0; place < order.size(); ++place) {
        const Node& n = t.nodes[order[place]];
        uint32_t a = 0xFFFFFF;
        if (!n.label.empty()) {
            uint32_t off = n.pool_at;
            if (off == 0xFFFFFFFFu || off + n.label.size() >= pool.size() || pool.compare(off, n.label.size(), n.label) != 0 ||
                pool[off + n.label.size()] != '\0') {
                off = static_cast<uint32_t>(pool.size());
                pool += n.label;
                pool.push_back('\0');
            }
            a = off | (static_cast<uint32_t>(static_cast<uint8_t>(lower(n.label[0]))) << 24);
        }
        uint32_t c;
        if (!n.kids.empty())
            c = first[order[place]] | (static_cast<uint32_t>(n.kids.size()) << 24);
        else {
            c = rank[n.guid];
            g2n[rank[n.guid]] = place;
        }
        put_u32(records, a);
        put_u32(records, c);
    }
    std::string out;
    put_u32(out, 0);
    put_count(out, 2 * order.size() + 1);
    put_count(out, 8);
    out += records;
    put_count(out, 2 * sorted.size() + 1);
    put_count(out, 16);
    for (uint32_t i : sorted) out.append(reinterpret_cast<const char*>(t.guids[i].data()), 16);
    put_count(out, pool.size());
    out += pool;
    put_count(out, g2n.size());
    for (uint32_t v : g2n) put_u32(out, v);
    put_count(out, parent.size());
    for (uint32_t v : parent) put_u32(out, v);
    return out;
}

// Where a RIFF file's STDT chunk data is (searching RIFF and LIST chunks): [at, at + size), or false.
inline bool find_stdt(const std::string& f, std::size_t& at, std::size_t& size) {
    std::vector<std::pair<std::size_t, std::size_t>> spans{{0, f.size()}};
    while (!spans.empty()) {
        auto [p, end] = spans.back();
        spans.pop_back();
        while (p + 8 <= end) {
            const uint32_t sz = u32(f, p + 4);
            if (sz > end - p - 8) return false;
            if (!f.compare(p, 4, "RIFF") || !f.compare(p, 4, "LIST")) {
                if (sz < 4) return false;
                spans.emplace_back(p + 12, p + 8 + sz);
            } else if (!f.compare(p, 4, "STDT")) {
                at = p + 8, size = sz;
                return true;
            }
            p += 8 + sz + (sz & 1);
        }
    }
    return false;
}

// The RIFF file f with its STDT chunk's data replaced by stdt, the sizes of the chunks around it put right. Empty when
// f has no STDT chunk, or has a chunk that could hold an offset into the file (a non-empty SNDH, as a bank with
// samples has: the master strings bank has none).
inline std::string replace_stdt(const std::string& f, const std::string& stdt) {
    std::size_t at, size;
    if (!find_stdt(f, at, size)) return {};
    // the chunks that hold it: every RIFF/LIST whose data spans it
    std::vector<std::size_t> holders;
    std::vector<std::pair<std::size_t, std::size_t>> spans{{0, f.size()}};
    bool sndh = false;
    while (!spans.empty()) {
        auto [p, end] = spans.back();
        spans.pop_back();
        while (p + 8 <= end) {
            const uint32_t sz = u32(f, p + 4);
            if (sz > end - p - 8) return {};
            if (!f.compare(p, 4, "RIFF") || !f.compare(p, 4, "LIST")) {
                if (p < at && at < p + 8 + sz) holders.push_back(p);
                spans.emplace_back(p + 12, p + 8 + sz);
            } else if (!f.compare(p, 4, "SNDH") && sz) {
                sndh = true;
            }
            p += 8 + sz + (sz & 1);
        }
    }
    if (sndh) return {};
    const std::size_t old_padded = size + (size & 1), new_padded = stdt.size() + (stdt.size() & 1);
    std::string out = f.substr(0, at - 8);
    out += "STDT";
    put_u32(out, static_cast<uint32_t>(stdt.size()));
    out += stdt;
    if (stdt.size() & 1) out.push_back('\0');
    out += f.substr(at + old_padded);
    const int64_t grew = static_cast<int64_t>(new_padded) - static_cast<int64_t>(old_padded);
    for (std::size_t h : holders) {
        const uint32_t v = static_cast<uint32_t>(static_cast<int64_t>(u32(f, h + 4)) + grew);
        std::memcpy(&out[h + 4], &v, 4);
    }
    return out;
}

} // namespace sound_strings
