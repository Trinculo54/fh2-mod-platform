// The Modded car category (bucket): every car pack car is listed under it in the Autoshow's and the garages' category
// filter, and keeps its own category, the one its Data_Car_Buckets row gives, which championships, AI pools and the
// lists' labels go by.
//
// FH2 has one category per car: Data_Car_Buckets(CarId INTEGER PRIMARY KEY, CarBucket, BucketHero). A second row for a
// car makes the Autoshow list it once per row (its queries LEFT JOIN the table; tried in game 2026-12-02), so that table
// stays as it is. The second category goes in a table of the platform's, PlatformCarBuckets(CarId, CarBucket): every
// Data_Car_Buckets row, and a row in Modded for each pack car. Pages opened on one bucket (Horizon Recommends, the
// destination and career flows) ask "is this car in bucket N" in SQL: the game formats "Data_Car_Buckets.CarBucket=%d"
// (game+0x1EA0F80) into the WHERE of their queries at four sites, and the platform has those sites format kBucketFilter
// instead, which asks PlatformCarBuckets. For every bucket but Modded that's the same cars as before, and no list ever
// gets a row more. The Autoshow's and garages' CAR TYPE filter doesn't use SQL (their lists are queried with "1=1").
//
// Modded is a CarBuckets row with the next free Id, whose parent is itself. The filter lists the buckets that have a
// parent (ParentBucketId != 0, game+0x1F60EE0), ordered by their parent's SortPriority, so Modded is in it, last. The
// championships' bucket pages list the parents (ParentBucketId = 0) and then a parent's children, so it's never on
// them. Its name is a new key in CarBuckets.str (kModdedNameKey), written into every language's table.
//
// The filter only shows an entry that some car in the page's list matches (game+0xC967A0, tried in game 2026-12-02:
// Modded wasn't shown). It checks each loaded car's CarBucket column against the entry's Id, and a pack car's is its own
// category, never Modded's. So a fifth hook, before that check of each entry (kBucketShownSite), shows Modded itself
// when a car in the page's list is one of Modded's: it reads the cars as the game's check does, by their CarId (the
// garages' lists, from the save's Career_Garage) or else their Id (the lists of Data_Car's rows, the Autoshow's).
//
// Picking entries filters the page's list in memory (tried in game 2026-12-02: Modded gave "no cars"): game+0xDB7720
// makes a test of a car from the picked entries, one list of values per column, and the list keeps a car whose value in
// each column is in that column's list (the lambda at game+0xDB1110, for the Autoshow and every garage). A sixth hook, on
// that test once it has read the car's CarBucket (kBucketMatchSite), gives a car of Modded's the value Modded when
// Modded is picked, so the test finds it; the car is read as above.
//
// Each pack car is also in the category of the game it comes from (kGameBuckets: Forza Horizon 6, Forza Horizon 5,
// Forza Motorsport), made the same way as Modded and listed after it, one for each game that has a car. The hooks treat
// every category the platform made (a CarBuckets row whose parent is itself, in a database with PlatformCarBuckets)
// as they treat Modded. Picks in the filter are one list of values, so picking two of them gives the cars of either.
//
// The rules (the database's side and the code the hook relies on) have no game in them: tests/car_buckets_test.cpp
// runs them on the game's database and checks them against its exe.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "db_guards.hpp"   // GuardCodeCheck, guard_parse_hex

struct sqlite3;
struct FH2ModApi;

namespace fh2platform {

// CarBuckets.str's key for Modded's name; the game's own keys end at 0xDD95.
inline constexpr uint16_t kModdedNameKey = 0xFF00;
// What the four sites format with a bucket's Id, in place of the game's "Data_Car_Buckets.CarBucket=%d". The game
// formats it into a 256-byte buffer, and the lists' queries into 2048 bytes, with room to spare for these 52 more.
inline constexpr const char* kBucketFilter = "Data_Car_Buckets.CarId IN(SELECT CarId FROM PlatformCarBuckets WHERE CarBucket=%d)";

// The games a pack's car can come from, each a category beside Modded: its code (pack_car_game), its name's key in
// CarBuckets.str and its name, the same in every language.
struct GameBucket {
    const char* game;
    uint16_t name_key;
    const char* name;
};
inline constexpr GameBucket kGameBuckets[] = {
    {"fh6", 0xFF01, "Forza Horizon 6"}, {"fh5", 0xFF02, "Forza Horizon 5"}, {"fm", 0xFF03, "Forza Motorsport"}};
// A pack car's game from its pack.ini [car] section: source='s first word fh5 or fm (the importer writes it for those
// games' cars, and "fh5 <mod>" for an FH5 mod's), else "fh6" when it has fh6= (an FH6 car, made before source= was
// written, or an FH6 mod's, whose source= is the mod's name), else "" (a pack made by hand).
std::string pack_car_game(const std::string& source, bool has_fh6);

// On `db`, once every pack's and mod's SQL has run: Modded, PlatformCarBuckets, and in it each car whose MediaName is in
// `cars` and which has a Data_Car_Buckets row; then a category for each game of `games` (each car's, pack_car_game, as
// many as `cars`) that one of those cars comes from, with its cars. Returns the Modded bucket's Id, or 0 with nothing
// changed and `why` saying why. `left_out`: the cars of `cars` that aren't put in Modded (not in Data_Car, or without a
// category of their own). `name_keys`: the CarBuckets.str keys of the categories made, Modded's first.
int64_t add_modded_bucket(sqlite3* db, const std::vector<std::string>& cars, const std::vector<std::string>& games, std::string& why,
                          std::vector<std::string>& left_out, std::vector<uint16_t>& name_keys);

// The four sites: "lea rdx, [the filter's text]; lea rcx, [rsp+0x30]; call game+0x2158C0" (the formatter, 0x100 bytes).
// The hook is on the second instruction (5 bytes, rva + 7), and gives rdx kBucketFilter.
inline constexpr uint32_t kBucketFilterSites[] = {0x910F7B, 0xCA57DC, 0xCCA87E, 0xCCA95A};
inline constexpr uint32_t kBucketFilterHookOffset = 7, kBucketFilterHookLen = 5;
// The filter entries' check (game+0xC967A0, for each entry; rsi = the entry + 0x10: its column's name, then its value;
// the byte at rsi - 4 is 1 while it's hidden; r15 = {the page, the "one is shown" flag}). The hook is on
// "mov rax, [r15]" (3 bytes) and the 7-byte "mov rcx, [rax+0x428]" after it, once the entry has been marked hidden.
inline constexpr uint32_t kBucketShownSite = 0xC967DB;
inline constexpr uint32_t kBucketShownHookLen = 10;
inline constexpr uint32_t kRvaCarBucketColumn = 0x1E03680;   // "CarBucket", the column name the bucket entries point at
inline constexpr uint32_t kRvaHasColumn       = 0x140C570;   // bool (list, const char* column): the list has that column
inline constexpr uint32_t kRvaRowSkipType     = 0x3501870;   // what game+0xC4B790 returns: rows of that type aren't checked
// The list (the page + 0x428): its rows' count from [list+0x30]'s vtable +0x48; the rows at [[[list+0x50]+0x28]+0x28].
// A row's vtable: +0x30 (row, type) is it of that type, +0x38 (row, const char* column) its int in that column, or
// kRowNoValue for a column its list doesn't have (the database's record set, game+0x1090E80).
inline constexpr int32_t kRowNoValue = 0x7FFFFFFF;
// The filter's test of a car (the lambda at game+0xDB1110; rsi = the car's row, rbx = a picked column's node: its name at
// +0x20, its picked values from int32 [+0x28] to [+0x30]; eax = the car's value in that column, just read). The hook is
// on the two 4-byte movs after that read, which load the values' end and start for the search that follows.
inline constexpr uint32_t kBucketMatchSite = 0xDB115D;
inline constexpr uint32_t kBucketMatchHookLen = 8;

// The categories the platform made (add_modded_bucket), Modded first, with their names; then a category's cars' Ids. In
// that order, one row each.
inline constexpr const char* kModdedBucketsSql =
    "SELECT Id, Name FROM CarBuckets WHERE Id = ParentBucketId AND EXISTS (SELECT 1 FROM sqlite_master WHERE type = 'table' "
    "AND name = 'PlatformCarBuckets') ORDER BY Id";
inline constexpr const char* kModdedCarsSql = "SELECT CarId FROM PlatformCarBuckets WHERE CarBucket = ?1 ORDER BY CarId";

extern const GuardCodeCheck kBucketCodeChecks[];
extern const std::size_t kBucketCodeCheckCount;

// Starts a thread that waits for the game's code and, when the database the game reads has Modded (modded_buckets()),
// checks the code and hooks the four sites, the entries' check and the filter's test. Call once, after the database is built.
void car_buckets_start(const FH2ModApi* api);

} // namespace fh2platform
