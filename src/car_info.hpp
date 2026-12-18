// What the platform knows of a car, for mods (API 13: car_info, player_car_id) and, through the platform DLL's exports,
// for DLLs that aren't platform mods: whether a car pack added it, where it came from, and a key that names the same
// car on every install. The rows come from the database the game reads (database.cpp, apply_database) and the packs'
// pack.ini; the player's car from an instruction hook in the car's per-frame update (car_info.cpp).
#pragma once
#include "fh2mod.h"

#include <cstdint>
#include <string>
#include <vector>

namespace fh2platform {

struct CarInfoRow {
    int32_t id        = 0;
    bool from_pack    = false;
    int32_t source_id = 0;   // pack.ini source_id
    int32_t base_id   = 0;   // pack.ini base, as FH2 numbers it
    std::string media, pack, game, source, source_media, base, name;
};

// car_info_rules.cpp: pure, tests\car_info_test.cpp checks them.
// The car's key: "fh2:<media>" for a game car; for a pack car, "mod:<media>" when it was made from a mod's car
// (pack_source_is_mod), "<game>:<source media>" when it names the car it was made from, else "pack:<media>". Lower case.
std::string car_key(const CarInfoRow& r);
// pack.ini's source names a mod: it has a word that isn't a game's code (fh6, fh5, fm), such as "mod", "fh5 mod",
// a mod's name, or (packs made before 2.9.4) the replaced car's media name.
bool pack_source_is_mod(const std::string& source);
// car_info's answer for `row` (nullptr: the database hasn't got that Id), `known` false before the database is read:
// 1, 0 or -1, and `info` filled up to its size (at least offsetof(FH2CarInfo, key), else -1).
int fill_car_info(const CarInfoRow* row, bool known, int32_t car_id, FH2CarInfo* info);
// pack.ini's source_id: a whole number from 1 up, else 0.
int32_t parse_source_id(const std::string& text);

// car_info.cpp
void set_car_info_rows(std::vector<CarInfoRow> rows);   // every Data_Car row the game reads (database.cpp)
void car_info_start(const FH2ModApi* api);              // the player's car, once the game's code is ready
void fill_car_info_api(FH2ModApi& api);
int car_info(int32_t car_id, FH2CarInfo* info);
int32_t player_car_id();

} // namespace fh2platform
