// The Modded bucket's rules (car_buckets.hpp), with no game in them: its rows in the database, and the code the
// filter's hook relies on. The platform (database.cpp, car_buckets.cpp) and tests/car_buckets_test.cpp use them.
#include "car_buckets.hpp"

#include "sqlite3.h"

#include <cctype>
#include <cstdlib>

namespace fh2platform {

std::string pack_car_game(const std::string& source, bool has_fh6) {
    // its first word: the importer writes "fh5 <mod>" for an FH5 mod's car
    std::size_t a = 0;
    while (a < source.size() && std::isspace(static_cast<unsigned char>(source[a]))) ++a;
    std::string s;
    for (; a < source.size() && !std::isspace(static_cast<unsigned char>(source[a])); ++a)
        s += static_cast<char>(std::tolower(static_cast<unsigned char>(source[a])));
    if (s == "fh5" || s == "fm") return s;
    return has_fh6 ? "fh6" : "";
}

int64_t add_modded_bucket(sqlite3* db, const std::vector<std::string>& cars, const std::vector<std::string>& games, std::string& why,
                          std::vector<std::string>& left_out, std::vector<uint16_t>& name_keys) {
    left_out.clear();
    name_keys.clear();
    // Its name is a CarBuckets.str reference like the game's own buckets': their high 16 bits name the table.
    sqlite3_stmt* q = nullptr;
    int64_t table   = 0;
    if (sqlite3_prepare_v2(db, "SELECT Name FROM CarBuckets WHERE substr(Name, 1, 2) = '_&' LIMIT 1", -1, &q, nullptr) == SQLITE_OK &&
        sqlite3_step(q) == SQLITE_ROW)
        table = std::strtoll(reinterpret_cast<const char*>(sqlite3_column_text(q, 0)) + 2, nullptr, 10) >> 16;
    sqlite3_finalize(q);
    if (!table) {
        why = "CarBuckets has no name from CarBuckets.str to go by";
        return 0;
    }
    const auto exec = [&](const char* sql) {
        char* err = nullptr;
        if (sqlite3_exec(db, sql, nullptr, nullptr, &err) == SQLITE_OK) return true;
        why = err ? err : sqlite3_errmsg(db);
        sqlite3_free(err);
        return false;
    };
    if (!exec("SAVEPOINT modded_bucket")) return 0;
    sqlite3_stmt* put = nullptr;   // a car in a category of the platform's
    const auto fail   = [&] {
        sqlite3_finalize(put);
        sqlite3_exec(db, "ROLLBACK TO modded_bucket; RELEASE modded_bucket", nullptr, nullptr, nullptr);
        name_keys.clear();
        return int64_t{0};
    };
    if (!exec("CREATE TABLE PlatformCarBuckets (CarId INTEGER, CarBucket INTEGER)") ||
        !exec("INSERT INTO PlatformCarBuckets SELECT CarId, CarBucket FROM Data_Car_Buckets"))
        return fail();
    // A category: the next free Id, its own parent, named by CarBuckets.str's `key`, listed by `sort`. -> its Id, or 0.
    const auto make = [&](uint16_t key, int sort) {
        const std::string name = "_&" + std::to_string(table << 16 | key);
        int64_t id             = 0;
        if (sqlite3_prepare_v2(db, "INSERT INTO CarBuckets (Id, Name, ParentBucketId, SortPriority) "
                                   "SELECT max(Id) + 1, ?1, max(Id) + 1, ?2 FROM CarBuckets",
                               -1, &q, nullptr) == SQLITE_OK) {
            sqlite3_bind_text(q, 1, name.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_bind_int(q, 2, sort);
            if (sqlite3_step(q) == SQLITE_DONE) id = sqlite3_last_insert_rowid(db);
        }
        if (!id) why = sqlite3_errmsg(db);
        sqlite3_finalize(q);
        if (id) name_keys.push_back(key);
        return id;
    };
    // Only a car with a category of its own: the filter finds cars by their Data_Car_Buckets row.
    if (sqlite3_prepare_v2(db, "INSERT INTO PlatformCarBuckets SELECT CarId, ?1 FROM Data_Car_Buckets WHERE CarId = "
                               "(SELECT Id FROM Data_Car WHERE MediaName = ?2 COLLATE NOCASE)",
                           -1, &put, nullptr) != SQLITE_OK) {
        why = sqlite3_errmsg(db);
        return fail();
    }
    const auto put_car = [&](int64_t id, const std::string& car) {
        sqlite3_reset(put);
        sqlite3_bind_int64(put, 1, id);
        sqlite3_bind_text(put, 2, car.c_str(), -1, SQLITE_TRANSIENT);
        return sqlite3_step(put) == SQLITE_DONE && sqlite3_changes(db) > 0;
    };
    const int64_t id = make(kModdedNameKey, 100000);
    if (!id) return fail();
    std::vector<bool> in(cars.size());
    for (std::size_t i = 0; i < cars.size(); ++i)
        if (!(in[i] = put_car(id, cars[i]))) left_out.push_back(cars[i]);
    if (left_out.size() == cars.size()) {
        why = "none of the cars is in the database with a category of its own";
        return fail();
    }
    // Each game's, listed after Modded in kGameBuckets' order, when a car of Modded's comes from it.
    int sort = 100000;
    for (const GameBucket& g : kGameBuckets) {
        ++sort;
        const auto of = [&](std::size_t i) { return in[i] && i < games.size() && games[i] == g.game; };
        bool any      = false;
        for (std::size_t i = 0; i < cars.size(); ++i) any = any || of(i);
        if (!any) continue;
        const int64_t gid = make(g.name_key, sort);
        if (!gid) return fail();
        for (std::size_t i = 0; i < cars.size(); ++i)
            if (of(i) && !put_car(gid, cars[i])) {
                why = sqlite3_errmsg(db);
                return fail();
            }
    }
    sqlite3_finalize(put);
    put = nullptr;
    return exec("RELEASE modded_bucket") ? id : fail();
}

// From the exe on disk (forza_durango_release_final.exe of 24 Nov 2015). Each range is whole instructions.
// clang-format off
const GuardCodeCheck kBucketCodeChecks[] = {
    {0x1EA0F80, "44 61 74 61 5F 43 61 72 5F 42 75 63 6B 65 74 73 2E 43 61 72 42 75 63 6B 65 74 3D 25 64 00",
     "the bucket filter's text, \"Data_Car_Buckets.CarBucket=%d\""},
    // the formatter the sites call: _vsnprintf into the 0x100 bytes at rcx
    {0x2158C0, "48 89 54 24 10 4C 89 44 24 18 4C 89 4C 24 20 48 83 EC 28 4C 8B C2 4C 8D 4C 24 40 BA 00 01 00 00",
     "the formatter of 0x100 bytes"},
    {0x910F7B, "48 8D 15 FE FF 58 01 48 8D 4C 24 30 E8 34 49 90 FF", "the bucket filter, site 1"},
    {0xCA57DC, "48 8D 15 9D B7 1F 01 48 8D 4C 24 30 E8 D3 00 57 FF", "the bucket filter, site 2"},
    {0xCCA87E, "48 8D 15 FB 66 1D 01 48 8D 4C 24 30 E8 31 B0 54 FF", "the bucket filter, site 3"},
    {0xCCA95A, "48 8D 15 1F 66 1D 01 48 8D 4C 24 30 E8 55 AF 54 FF", "the bucket filter, site 4"},
    // the filter entries' check, from "lea rsi, [rcx+0x10]" to the end of its loop over the list's rows
    {0xC967D0, "48 8D 71 10 48 8B 16 C6 46 FC 01 49 8B 07 48 8B 88 28 04 00 00 E8 86 5D 77 00 84 C0 0F 84 91 00 00 00 "
               "49 8B 07 33 ED 48 8B 88 28 04 00 00 48 8B 41 30 48 83 C1 30 FF 50 48 85 C0 7E 76 45 33 F6 49 8B 07 48 8B "
               "88 28 04 00 00 48 8B 41 50 48 8B 48 28 48 8B 59 28 49 8B 1C 1E 48 85 DB 74 17 48 8B 3B 33 C9 E8 57 4F FB "
               "FF 48 8B CB 48 8B D0 FF 57 30 84 C0 75 11 48 8B 03 48 8B 16 48 8B CB FF 50 38 3B 46 08 74 21 49 8B 07 FF "
               "C5 49 83 C6 08 48 8B 88 28 04 00 00 48 8B 41 30 48 83 C1 30 FF 50 48 3B E8 7C 9A EB 0B 49 8B 47 08 C6 00 "
               "01 C6 46 FC 00",
     "the filter entries' check"},
    {0x1E03680, "43 61 72 42 75 63 6B 65 74 00", "the column name \"CarBucket\""},
    {0x140C570, "48 8B C4 57 41 56 41 57 48 83 EC 50 48 C7 40 B8 FE FF FF FF 48 89 58 10 48 89 68 18 48 89 70 20 48 8B FA 4C "
                "8B F1",
     "the list's \"has this column\""},
    {0xC4B790, "48 8D 05 D9 60 8B 02 C3", "the row type the entries' check passes over"},
    // the filter's test of a car, from "mov rdi, [rdi]" (the picked columns) to the search's "not found"
    {0xDB1140, "48 8B 3F 48 8B 1F 48 3B DF 0F 84 88 00 00 00 90 48 8B 06 48 8B 53 20 48 8B CE FF 50 38 48 8B 53 30 48 8B 4B "
               "28 48 3B CA 74 7F 66 0F 1F 44 00 00 39 01 74 09 48 83 C1 04 48 3B CA 75 F3 48 3B CA 74 67",
     "the filter's test of a car"},
    // a row's int in a column its record set doesn't have: the column's index is -1, and the value 0x7FFFFFFF
    {0x1090EA9, "BF FF FF FF 7F", "a row's value for a missing column"},
    {0x1090ED7, "85 ED 78 5E", "a row's value for a missing column (the index test)"},
};
// clang-format on
const std::size_t kBucketCodeCheckCount = sizeof kBucketCodeChecks / sizeof kBucketCodeChecks[0];

} // namespace fh2platform
