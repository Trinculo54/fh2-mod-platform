// pack_index.hpp: the list key, the list, and the answers (verify, then from the list, a disagreement turning it off).
#include "../src/pack_index.hpp"

#include <cstdio>
#include <cstring>
#include <set>

static int failed = 0;
#define CHECK(x)                                                         \
    do {                                                                 \
        if (!(x)) {                                                      \
            std::printf("FAIL line %d: %s\n", __LINE__, #x);             \
            ++failed;                                                    \
        }                                                                \
    } while (0)

int main() {
    using namespace pack_index;
    CHECK(key("Cars\\MAZ_Furai_08\\a.ZIP", 23) == "cars\\maz_furai_08\\a.zip");
    CHECK(key("\\cars/x\\", 8) == "cars\\x");
    CHECK(key("game:\\media\\cars\\x", 18) == "cars\\x");
    CHECK(key("game:\\cars", 10) == "cars");
    CHECK(key("cars\\\\x", 7) == "cars\\x");
    CHECK(key("", 0).empty());

    Index ix;
    ix.add("cars/MAZ_Furai_08/MAZ_Furai_08.zip");
    ix.add("audio\\fmodanthem\\durango\\PG_furai.bank");
    for (const char* k : {"cars", "cars\\maz_furai_08", "cars\\maz_furai_08\\maz_furai_08.zip", "audio", "audio\\fmodanthem",
                          "audio\\fmodanthem\\durango", "audio\\fmodanthem\\durango\\pg_furai.bank"})
        CHECK(ix.has(k));
    CHECK(!ix.has("cars\\bmw_m5e28_88") && !ix.has("stripped") && !ix.has(""));

    // A disk that agrees with the list: the first 3 answers ask it, then only names on the list do.
    std::set<std::string> on_disk = {"cars", "cars\\maz_furai_08", "cars\\maz_furai_08\\maz_furai_08.zip"};
    int disk_calls = 0;
    auto ask = [&](State& st, const char* path) {
        const std::string k = key(path, std::strlen(path));
        return answer(ix, st, path, std::strlen(path), 3, [&]() -> uint8_t { ++disk_calls; return on_disk.count(k) ? 1 : 0; });
    };
    State st;
    CHECK(ask(st, "cars\\bmw_m5e28_88") == 0 && disk_calls == 1);
    CHECK(ask(st, "cars\\maz_furai_08") == 1 && disk_calls == 2);
    CHECK(ask(st, "stripped\\gamedbrc.slt") == 0 && disk_calls == 3);
    CHECK(ask(st, "cars\\nis_370z_10") == 0 && disk_calls == 3);                          // from the list
    CHECK(ask(st, "Cars\\NIS_370Z_10\\nis_370z_10.zip") == 0 && disk_calls == 3);
    CHECK(ask(st, "cars\\maz_furai_08\\maz_furai_08.zip") == 1 && disk_calls == 4);      // listed: the disk answers
    CHECK(st.asked.load() == 6 && st.saved.load() == 2 && !st.off.load() && st.mismatch.load() == nullptr);

    // A disk that has a file the list hasn't (the key spelt differently in the game, say): caught while verifying,
    // and the disk answers from then on.
    State st2;
    on_disk.insert("cars\\extra.zip");
    disk_calls = 0;
    CHECK(ask(st2, "cars\\extra.zip") == 1 && st2.off.load() && st2.mismatch.load() != nullptr);
    CHECK(ask(st2, "cars\\bmw_m5e28_88") == 0 && disk_calls == 2);                         // the disk, not the list
    CHECK(ask(st2, "cars\\extra.zip") == 1 && disk_calls == 3);
    CHECK(st2.mismatch.load()->find("cars\\extra.zip") != std::string::npos);
    delete st2.mismatch.load();

    std::printf("%s\n", failed ? "pack_index_test: FAILED" : "pack_index_test: all passed");
    return failed ? 1 : 0;
}
