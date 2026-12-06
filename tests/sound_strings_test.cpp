// sound_strings.hpp: the string table's reading, adding and writing, and the chunk swap. With the game's
// MasterBank.strings.bank given (and any banks with string tables of their own after it), also: the game's table
// written again is the same bytes, and each bank's paths come out of the merged table with their GUIDs.
//   sound_strings_test.exe [<MasterBank.strings.bank> [<PG_x.bank> ...]]
#include "../src/sound_strings.hpp"

#include <cstdio>
#include <fstream>
#include <map>
#include <sstream>

static int failed = 0;
#define CHECK(x)                                                         \
    do {                                                                 \
        if (!(x)) {                                                      \
            std::printf("FAIL line %d: %s\n", __LINE__, #x);             \
            ++failed;                                                    \
        }                                                                \
    } while (0)

using namespace sound_strings;

static Guid guid(uint8_t a, uint8_t b = 0) {
    Guid g{};
    g[0] = a, g[15] = b;
    return g;
}

static std::map<std::string, Guid> as_map(const Table& t) {
    std::map<std::string, Guid> m;
    for (const auto& [g, p] : paths(t)) m[p] = g;
    return m;
}

static std::string read_file(const char* path) {
    std::ifstream f(path, std::ios::binary);
    std::ostringstream s;
    s << f.rdbuf();
    return s.str();
}

static std::string chunk(const char* id, const std::string& data) {
    std::string c(id, 4);
    put_u32(c, static_cast<uint32_t>(data.size()));
    c += data;
    if (data.size() & 1) c.push_back('\0');
    return c;
}

int main(int argc, char** argv) {
    // counts: 15 bits a word
    {
        std::string s;
        put_count(s, 5), put_count(s, 0x7FFF), put_count(s, 0x8000), put_count(s, 123456789);
        std::size_t at = 0;
        uint64_t v;
        CHECK(read_count(s, at, v) && v == 5);
        CHECK(read_count(s, at, v) && v == 0x7FFF);
        CHECK(read_count(s, at, v) && v == 0x8000);
        CHECK(read_count(s, at, v) && v == 123456789);
        CHECK(at == s.size());
    }
    // a table built from nothing, written, read back
    {
        Table t;
        CHECK(add(t, "event:/Master/PG_Cars/PG_A/PG_A_Engine", guid(3)) == Added::added);
        CHECK(add(t, "event:/Master/PG_Cars/PG_A/PG_A_Exhaust", guid(1)) == Added::added);
        CHECK(add(t, "event:/Master/PG_Cars/PG_AB/PG_AB_Engine", guid(2)) == Added::added);
        CHECK(add(t, "bank:/PG_A", guid(4)) == Added::added);
        CHECK(add(t, "bank:/PG_A_x", guid(5)) == Added::added);   // goes on from a leaf
        CHECK(add(t, "bank:/PG", guid(6)) == Added::added);       // ends inside a label
        CHECK(add(t, "BANK:/pg_a", guid(4)) == Added::there);     // case doesn't count
        CHECK(add(t, "bank:/PG_A", guid(9)) == Added::path_taken);
        CHECK(add(t, "bank:/other", guid(3)) == Added::guid_taken);
        const std::string s = write(t);
        Table back;
        CHECK(parse(s, back));
        const auto m = as_map(back);
        CHECK(m.size() == 6);
        CHECK(m.count("event:/Master/PG_Cars/PG_A/PG_A_Engine") && m.at("event:/Master/PG_Cars/PG_A/PG_A_Engine") == guid(3));
        CHECK(m.count("event:/Master/PG_Cars/PG_AB/PG_AB_Engine") && m.at("event:/Master/PG_Cars/PG_AB/PG_AB_Engine") == guid(2));
        CHECK(m.count("bank:/PG_A") && m.at("bank:/PG_A") == guid(4));
        CHECK(m.count("bank:/PG_A_x") && m.at("bank:/PG_A_x") == guid(5));
        CHECK(m.count("bank:/PG") && m.at("bank:/PG") == guid(6));
        CHECK(write(back) == s);   // what it reads, it writes the same
    }
    // tables that aren't: refused
    {
        Table t;
        CHECK(!parse("", t));
        CHECK(!parse(std::string(4, '\0'), t));
        std::string s = [] {
            Table a;
            add(a, "event:/x", guid(1));
            return write(a);
        }();
        CHECK(parse(s, t));
        CHECK(!parse(s.substr(0, s.size() - 1), t));
        CHECK(!parse(s + "x", t));
    }
    // the chunk swap: sizes put right, odd sizes padded, a bank with samples refused
    {
        const std::string proj = std::string("PROJ") + chunk("BNKI", std::string(16, 'b')) + chunk("STDT", "abc") + chunk("STBL", "");
        const std::string list = chunk("LIST", proj);
        const std::string f    = chunk("RIFF", std::string("FEV ") + chunk("FMT ", "12345678") + list);
        std::size_t at, size;
        CHECK(find_stdt(f, at, size) && size == 3 && f.compare(at, 3, "abc") == 0);
        const std::string g = replace_stdt(f, "longer table");
        const std::string want =
            chunk("RIFF", std::string("FEV ") + chunk("FMT ", "12345678") +
                              chunk("LIST", std::string("PROJ") + chunk("BNKI", std::string(16, 'b')) + chunk("STDT", "longer table") + chunk("STBL", "")));
        CHECK(g == want);
        CHECK(replace_stdt(g, "abc") == f);
        const std::string with_samples = chunk("RIFF", std::string("FEV ") + chunk("SNDH", std::string(12, 's')) + chunk("STDT", "abc"));
        CHECK(replace_stdt(with_samples, "x").empty());
        CHECK(replace_stdt(chunk("RIFF", "FEV "), "x").empty());
    }
    // the game's own
    if (argc > 1) {
        const std::string master = read_file(argv[1]);
        std::size_t at, size;
        CHECK(find_stdt(master, at, size));
        Table t;
        CHECK(parse(master.substr(at, size), t));
        std::printf("%s: %zu paths, %zu nodes\n", argv[1], paths(t).size(), t.nodes.size());
        CHECK(write(t) == master.substr(at, size));
        CHECK(replace_stdt(master, write(t)) == master);
        std::map<std::string, Guid> want = as_map(t);
        for (int i = 2; i < argc; ++i) {
            const std::string bank = read_file(argv[i]);
            Table own;
            if (!find_stdt(bank, at, size) || !parse(bank.substr(at, size), own)) {
                std::printf("%s: no string table of its own\n", argv[i]);
                continue;
            }
            int added = 0;
            for (const auto& [g, p] : paths(own))
                if (add(t, p, g) == Added::added) ++added, want[p] = g;
            std::printf("%s: %d path(s) added\n", argv[i], added);
        }
        const std::string merged = replace_stdt(master, write(t));
        Table back;
        CHECK(find_stdt(merged, at, size) && parse(merged.substr(at, size), back));
        CHECK(as_map(back) == want);
        std::printf("merged: %zu paths, %zu bytes\n", paths(back).size(), merged.size());
        if (const char* out = std::getenv("SOUND_STRINGS_OUT")) std::ofstream(out, std::ios::binary) << merged;
    }
    std::printf(failed ? "%d check(s) failed\n" : "all passed\n", failed);
    return failed ? 1 : 0;
}
