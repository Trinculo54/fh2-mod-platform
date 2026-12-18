// car_info's answers (src/car_info_rules.cpp), with no game: keys, the struct filled up to the size asked, and
// pack.ini's source_id. Exits 0 when every check passes.
#include "car_info.hpp"

#include <cstddef>
#include <cstdio>
#include <cstring>
#include <string>

using namespace fh2platform;

namespace {

int g_failed = 0;

void check(bool ok, const std::string& what) {
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str());
    if (!ok) ++g_failed;
}

CarInfoRow pack_car() {
    CarInfoRow r;
    r.id           = 3055;
    r.from_pack    = true;
    r.source_id    = 3434;
    r.base_id      = 1690;
    r.media        = "BMW_M6_20";
    r.pack         = "bmw-m2-comp";
    r.game         = "fh6";
    r.source_media = "BMW_M2Comp_20";
    r.base         = "BMW_M2_15";
    r.name         = "M2 Competition Coup\xC3\xA9";
    return r;
}

} // namespace

int main() {
    // keys
    CarInfoRow game;
    game.id    = 1690;
    game.media = "BMW_M2_15";
    check(car_key(game) == "fh2:bmw_m2_15", "a game car's key is fh2:<media>, lower case");
    check(car_key(pack_car()) == "fh6:bmw_m2comp_20", "a pack car's key is <game>:<source media>");
    CarInfoRow fm = pack_car();
    fm.game = "fm", fm.source = "fm", fm.source_media = "BMW_25_MHybrid_23";
    check(car_key(fm) == "fm:bmw_25_mhybrid_23", "a Motorsport car's key");
    CarInfoRow hand = pack_car();
    hand.game.clear(), hand.source_media.clear();
    check(car_key(hand) == "pack:bmw_m6_20", "a pack car with no source: pack:<media>");
    CarInfoRow mod = pack_car();
    mod.game = "fh6", mod.source = "SomeFH6Mod";
    check(car_key(mod) == "mod:bmw_m6_20", "an FH6 mod's car: mod:<its own media>, not the car it replaces");
    mod.source = "mod";
    check(car_key(mod) == "mod:bmw_m6_20", "source = mod (the importer's FH6 mod car)");
    mod.game = "fh5", mod.source = "fh5 mod";
    check(car_key(mod) == "mod:bmw_m6_20", "source = fh5 mod (an FH5 mod's car)");
    mod.source = "BMW_M5_12";
    check(car_key(mod) == "mod:bmw_m6_20", "source = a media name (packs made before 2.9.4)");
    CarInfoRow fh6 = pack_car();
    fh6.source = "fh6";
    check(car_key(fh6) == "fh6:bmw_m2comp_20", "source = fh6 is the game, not a mod");
    check(!pack_source_is_mod("") && !pack_source_is_mod(" FM ") && !pack_source_is_mod("fh5") &&
              pack_source_is_mod("fm mod") && pack_source_is_mod("Cool Mod"),
          "a mod is any word that isn't a game's code");

    // answers
    FH2CarInfo info{};
    info.size      = sizeof info;
    const auto pc  = pack_car();
    check(fill_car_info(&pc, true, 3055, &info) == 1, "a pack car answers 1");
    check(info.from_pack == 1 && info.car_id == 3055 && info.source_id == 3434 && info.base_id == 1690, "its numbers");
    check(std::strcmp(info.key, "fh6:bmw_m2comp_20") == 0 && std::strcmp(info.pack, "bmw-m2-comp") == 0 &&
              std::strcmp(info.game, "fh6") == 0 && std::strcmp(info.source_media, "BMW_M2Comp_20") == 0 &&
              std::strcmp(info.base, "BMW_M2_15") == 0 && std::strcmp(info.media, "BMW_M6_20") == 0,
          "its text");
    check(std::strcmp(info.name, "M2 Competition Coup\xC3\xA9") == 0, "its name, UTF-8");
    check(info.size == sizeof info, "size set to what was filled");

    info      = FH2CarInfo{};
    info.size = sizeof info;
    std::memset(info.pack, 'x', sizeof info.pack);
    check(fill_car_info(&game, true, 1690, &info) == 0, "a game car answers 0");
    check(info.from_pack == 0 && info.source_id == 0 && info.base_id == 0 && std::strcmp(info.game, "fh2") == 0 &&
              std::strcmp(info.key, "fh2:bmw_m2_15") == 0 && info.pack[0] == 0,
          "a game car: fh2, its key, no pack fields (old contents cleared)");

    info      = FH2CarInfo{};
    info.size = sizeof info;
    check(fill_car_info(nullptr, true, 77777, &info) == -1 && info.car_id == 77777 && info.key[0] == 0,
          "an Id the database hasn't got answers -1, the struct cleared");
    check(fill_car_info(&pc, false, 3055, &info) == -1 && info.from_pack == 0, "before the database is read: -1");
    check(fill_car_info(&pc, true, 3055, nullptr) == -1, "no struct: -1");

    // a smaller struct (a mod built against fewer members): filled only that far
    struct Small {
        uint32_t size;
        int32_t car_id, from_pack, source_id, base_id, reserved;
        char key[96];
        uint32_t guard;
    } small{};
    small.size  = offsetof(FH2CarInfo, media);
    small.guard = 0xDEADBEEF;
    check(fill_car_info(&pc, true, 3055, reinterpret_cast<FH2CarInfo*>(&small)) == 1, "a smaller struct still answers");
    check(small.size == offsetof(FH2CarInfo, media) && std::strcmp(small.key, "fh6:bmw_m2comp_20") == 0 && small.guard == 0xDEADBEEF,
          "filled to its size and no further");
    small.size = offsetof(FH2CarInfo, key) - 4;
    check(fill_car_info(&pc, true, 3055, reinterpret_cast<FH2CarInfo*>(&small)) == -1, "too small for the numbers: -1");

    // text cut to fit, never inside a letter
    CarInfoRow longname = pack_car();
    longname.name.assign(126, 'a');
    longname.name += "\xC3\xA9\xC3\xA9";   // 130 bytes: the first e-acute would straddle the end
    info      = FH2CarInfo{};
    info.size = sizeof info;
    fill_car_info(&longname, true, 3055, &info);
    check(std::strlen(info.name) == 126, "a long name cut before a letter that wouldn't fit");

    // source_id
    check(parse_source_id("3434") == 3434 && parse_source_id(" 12 ") == 12, "source_id read");
    check(parse_source_id("") == 0 && parse_source_id("x1") == 0 && parse_source_id("-5") == 0 && parse_source_id("1234567890") == 0,
          "a source_id that isn't a whole number from 1 up, or too long: 0");

    std::printf("%s: %d failed\n", g_failed ? "FAILED" : "ALL PASSED", g_failed);
    return g_failed ? 1 : 0;
}
