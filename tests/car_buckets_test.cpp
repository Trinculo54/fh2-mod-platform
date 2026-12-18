// The Modded category's rules (src/car_bucket_rules.cpp) on a copy of the game's database: the bucket and its rows,
// the game's own bucket queries on it, and the Autoshow's and garages' join with the game's filter and the platform's.
// Given the game's exe, it also checks every byte the filter's hook relies on against it.
//   car_buckets_test.exe <gamedbRC.slt> [forza_durango_release_final.exe]
// Exits 0 when every check passes.
#include "car_buckets.hpp"

#include <windows.h>

#include "sqlite3.h"

#include <algorithm>
#include <climits>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <string>
#include <vector>

using namespace fh2platform;
namespace fs = std::filesystem;

namespace {

int g_failed = 0;

void check(bool ok, const char* what) {
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++g_failed;
}

// The rows of a query: each row's columns joined by '|'.
std::vector<std::string> rows(sqlite3* db, const std::string& sql) {
    std::vector<std::string> out;
    sqlite3_stmt* q = nullptr;
    if (sqlite3_prepare_v2(db, sql.c_str(), -1, &q, nullptr) != SQLITE_OK) {
        std::printf("     %s: %s\n", sql.c_str(), sqlite3_errmsg(db));
        return {"error"};
    }
    while (sqlite3_step(q) == SQLITE_ROW) {
        std::string r;
        for (int c = 0; c < sqlite3_column_count(q); ++c) {
            const auto* t = reinterpret_cast<const char*>(sqlite3_column_text(q, c));
            r += (c ? "|" : "") + std::string(t ? t : "NULL");
        }
        out.push_back(r);
    }
    sqlite3_finalize(q);
    return out;
}
std::string one(sqlite3* db, const std::string& sql) {
    const auto r = rows(db, sql);
    return r.empty() ? "" : r[0];
}

// A filter as the game formats it (the 0x100 bytes of game+0x2158C0).
std::string filter(const char* format, long long bucket) {
    char b[0x100];
    std::snprintf(b, sizeof b, format, static_cast<int>(bucket));
    return b;
}

// The Autoshow's join as its query has it (game+0x1F1A9D0, "LEFT JOIN Data_Car_Buckets ON Data_Car_Buckets.CarId=Garage.Id"),
// with a filter in its WHERE.
std::vector<std::string> listed(sqlite3* db, const std::string& where) {
    return rows(db, "SELECT Garage.Id, Data_Car_Buckets.CarBucket AS CarBucket FROM Data_Car AS Garage LEFT JOIN Data_Car_Buckets "
                    "ON Data_Car_Buckets.CarId=Garage.Id WHERE " + where + " AND Garage.Id!=-1 ORDER BY Garage.Id");
}

std::vector<char> g_exe;
const char* exe_at(uint32_t rva, std::size_t n) {
    if (g_exe.size() < 0x1000) return nullptr;
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(g_exe.data());
    const auto* nt  = reinterpret_cast<const IMAGE_NT_HEADERS64*>(g_exe.data() + dos->e_lfanew);
    const auto* sec = IMAGE_FIRST_SECTION(nt);
    for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i)
        if (rva >= sec[i].VirtualAddress && rva + n <= sec[i].VirtualAddress + sec[i].SizeOfRawData)
            return g_exe.data() + sec[i].PointerToRawData + (rva - sec[i].VirtualAddress);
    return nullptr;
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::printf("usage: car_buckets_test <gamedbRC.slt> [forza_durango_release_final.exe]\n");
        return 2;
    }
    check(std::strlen(filter(kBucketFilter, INT_MIN).c_str()) < 0x100 - 1, "the filter fits the game's 0x100 bytes with any Id");
    check(pack_car_game("", true) == "fh6" && pack_car_game("fm", true) == "fm" && pack_car_game("FH5", false) == "fh5" &&
              pack_car_game("BMW_M4CS_25", true) == "fh6" && pack_car_game("mediapc", true) == "fh6" &&
              pack_car_game("", false).empty() && pack_car_game("fm", false) == "fm" &&
              pack_car_game("fh5 mod", true) == "fh5" && pack_car_game(" FH5  Cool Mod", true) == "fh5" &&
              pack_car_game("fm mod", false) == "fm" && pack_car_game("mod", true) == "fh6",
          "a car's game: source='s first word fh5 or fm, else FH6 with fh6= (older packs, FH6 mods), else none");

    const fs::path copy = fs::temp_directory_path() / "car_buckets_test.slt";
    std::error_code ec;
    fs::copy_file(argv[1], copy, fs::copy_options::overwrite_existing, ec);
    sqlite3* db = nullptr;
    if (ec || sqlite3_open(copy.string().c_str(), &db) != SQLITE_OK) {
        std::printf("FAIL couldn't copy and open %s\n", argv[1]);
        return 1;
    }
    // Two cars with a category of their own play the packs' cars; one without and a name the database hasn't are left out.
    const auto two = rows(db, "SELECT Data_Car.MediaName, Data_Car_Buckets.CarBucket FROM Data_Car JOIN Data_Car_Buckets ON "
                              "Data_Car_Buckets.CarId = Data_Car.Id ORDER BY Data_Car.Id LIMIT 2");
    const std::string none = one(db, "SELECT MediaName FROM Data_Car WHERE Id NOT IN (SELECT CarId FROM Data_Car_Buckets) LIMIT 1");
    check(two.size() == 2 && !none.empty(), "the database has cars with a category and one without");
    if (two.size() != 2) return 1;
    const std::string car1 = two[0].substr(0, two[0].find('|')), car2 = two[1].substr(0, two[1].find('|'));
    const std::string max_before = one(db, "SELECT max(Id) FROM CarBuckets"), buckets_before = one(db, "SELECT count(*) FROM CarBuckets");
    std::map<long long, std::vector<std::string>> before;   // each bucket's cars with the game's own filter
    for (const auto& b : rows(db, "SELECT Id FROM CarBuckets")) before[std::stoll(b)] = listed(db, filter("Data_Car_Buckets.CarBucket=%d", std::stoll(b)));

    std::string why;
    std::vector<std::string> left_out;
    std::vector<uint16_t> keys;
    // car1 from FH6, car2 from Forza Motorsport; FH5's only car is left out, so FH5 gets no category
    const int64_t id = add_modded_bucket(db, {car1, "NOPE_Car_99", car2, none}, {"fh6", "fh5", "fm", "fh5"}, why, left_out, keys);
    check(id == std::stoll(max_before) + 1, "Modded has the next free Id");
    check(left_out == std::vector<std::string>{"NOPE_Car_99", none}, "a car the database hasn't and one without a category are left out");
    check(one(db, "SELECT ParentBucketId FROM CarBuckets WHERE Id = " + std::to_string(id)) == std::to_string(id), "its parent is itself");
    const int64_t fh6 = id + 1, fm = id + 2;
    check(keys == std::vector<uint16_t>{kModdedNameKey, 0xFF01, 0xFF03} &&
              one(db, "SELECT count(*) FROM CarBuckets") == std::to_string(std::stoll(buckets_before) + 3) &&
              one(db, "SELECT count(*) FROM CarBuckets WHERE Id = ParentBucketId AND Id IN (" + std::to_string(fh6) + "," +
                          std::to_string(fm) + ")") == "2",
          "FH6 and Forza Motorsport get a category each, their own parent, after Modded; FH5, with no car, none");
    const std::string name = one(db, "SELECT Name FROM CarBuckets WHERE Id = " + std::to_string(id));
    check(name.rfind("_&", 0) == 0 && (std::stoull(name.substr(2)) & 0xFFFF) == kModdedNameKey &&
              (std::stoull(name.substr(2)) >> 16) == (std::stoull(one(db, "SELECT substr(Name, 3) FROM CarBuckets WHERE Id = 1")) >> 16),
          "its name is CarBuckets.str's key 0xFF00");

    // The game's own bucket queries.
    const auto filter_list = rows(db, "SELECT CarBuckets.Id, CarBuckets.Name FROM CarBuckets LEFT JOIN CarBuckets parents on "
                                      "CarBuckets.ParentBucketId = parents.Id WHERE CarBuckets.ParentBucketId!=0 ORDER BY "
                                      "parents.SortPriority, CarBuckets.SortPriority");   // game+0x1F60EE0
    const auto named = [&](int64_t b) { return std::to_string(b) + "|" + one(db, "SELECT Name FROM CarBuckets WHERE Id = " + std::to_string(b)); };
    check(filter_list.size() >= 3 && filter_list.end()[-3] == std::to_string(id) + "|" + name && filter_list.end()[-2] == named(fh6) &&
              filter_list.back() == named(fm),
          "the filter's list has Modded, then FH6, then Forza Motorsport, last");
    check((std::stoull(named(fm).substr(named(fm).find('|') + 3)) & 0xFFFF) == 0xFF03, "Forza Motorsport's name is CarBuckets.str's key 0xFF03");
    bool on_pages = false;   // the championships' pages: the parents, then each parent's children (game+0x3A9380)
    for (const auto& p : rows(db, "SELECT Id FROM CarBuckets WHERE ParentBucketId = 0"))
        for (const auto& c : rows(db, "SELECT Id FROM CarBuckets buckets WHERE buckets.ParentBucketId = " + p))
            for (const int64_t b : {id, fh6, fm}) on_pages = on_pages || c == std::to_string(b) || p == std::to_string(b);
    check(!on_pages, "the championships' bucket pages don't have them");
    check(rows(db, "SELECT CarBucket FROM Data_Car_Buckets WHERE CarId = (SELECT Id FROM Data_Car WHERE MediaName = '" + car1 + "')") ==
              std::vector<std::string>{two[0].substr(two[0].find('|') + 1)},
          "a car's own category, which championships read, is as it was");

    // The lists, unfiltered and filtered.
    const auto all = listed(db, "1=1");
    std::set<std::string> ids;
    for (const auto& r : all) ids.insert(r.substr(0, r.find('|')));
    check(ids.size() == all.size() && all.size() == std::stoull(one(db, "SELECT count(*) FROM Data_Car")),
          "unfiltered, every car is listed once");
    bool same = true;
    for (const auto& [b, cars] : before) same = same && listed(db, filter(kBucketFilter, b)) == cars;
    check(same, "with the platform's filter, every bucket of the game's lists the same cars as with the game's");
    const auto modded = listed(db, filter(kBucketFilter, id));
    const auto id_of  = [&](const std::string& car) { return one(db, "SELECT Id FROM Data_Car WHERE MediaName = '" + car + "'"); };
    check(modded == std::vector<std::string>{id_of(car1) + "|" + two[0].substr(two[0].find('|') + 1),
                                             id_of(car2) + "|" + two[1].substr(two[1].find('|') + 1)},
          "filtered by Modded, the packs' cars are listed once each, with their own category");
    check(listed(db, filter("Data_Car_Buckets.CarBucket=%d", id)).empty(), "the game's own filter finds no car in Modded");
    check(listed(db, filter(kBucketFilter, fh6)) == std::vector<std::string>{id_of(car1) + "|" + two[0].substr(two[0].find('|') + 1)} &&
              listed(db, filter(kBucketFilter, fm)) == std::vector<std::string>{id_of(car2) + "|" + two[1].substr(two[1].find('|') + 1)},
          "filtered by a game, its car is listed once, with its own category");

    // What the platform reads back for the filter's hooks: the platform's categories' Ids, Modded first, then each one's cars'
    // Ids in order.
    check(rows(db, kModdedBucketsSql) == std::vector<std::string>{std::to_string(id) + "|" + name, named(fh6), named(fm)},
          "the platform's categories are read back from the database, Modded first");
    {
        const auto cars_of = [&](int64_t b) {
            std::vector<std::string> got;
            sqlite3_stmt* q = nullptr;
            if (sqlite3_prepare_v2(db, kModdedCarsSql, -1, &q, nullptr) == SQLITE_OK) {
                sqlite3_bind_int64(q, 1, b);
                while (sqlite3_step(q) == SQLITE_ROW) got.push_back(std::to_string(sqlite3_column_int64(q, 0)));
            }
            sqlite3_finalize(q);
            return got;
        };
        std::vector<std::string> want{id_of(car1), id_of(car2)};
        std::sort(want.begin(), want.end(), [](const std::string& a, const std::string& b) { return std::stoll(a) < std::stoll(b); });
        check(cars_of(id) == want && cars_of(fh6) == std::vector<std::string>{id_of(car1)} && cars_of(fm) == std::vector<std::string>{id_of(car2)},
              "each one's cars' Ids are read back, in order");
    }
    {
        sqlite3* stock = nullptr;   // the game's own database: no Modded
        sqlite3_open_v2(argv[1], &stock, SQLITE_OPEN_READONLY, nullptr);
        check(stock && rows(stock, kModdedBucketsSql).empty(), "the game's own database has no Modded to read back");
        sqlite3_close(stock);
    }

    // Done twice (a database that has it already), nothing changes.
    check(add_modded_bucket(db, {car1}, {"fh6"}, why, left_out, keys) == 0 && keys.empty() &&
              one(db, "SELECT count(*) FROM CarBuckets") == std::to_string(std::stoll(buckets_before) + 3),
          "a second time changes nothing");
    sqlite3_close(db);
    fs::remove(copy, ec);

    // ---- against the exe on disk
    if (argc > 2) {
        std::ifstream in{argv[2], std::ios::binary};
        g_exe.assign(std::istreambuf_iterator<char>(in), {});
        std::size_t bad = 0;
        for (std::size_t i = 0; i < kBucketCodeCheckCount; ++i) {
            const GuardCodeCheck& c = kBucketCodeChecks[i];
            uint8_t want[256];
            const std::size_t n = guard_parse_hex(c.hex, want, sizeof want);
            const char* p       = exe_at(c.rva, n);
            if (!n || !p || std::memcmp(p, want, n) != 0) {
                std::printf("FAIL game+0x%X (%s) isn't what the exe has\n", c.rva, c.what);
                ++bad;
            }
        }
        check(bad == 0, "every byte the filter's hook relies on is what the exe has");
        bool covered = true;   // each hooked instruction is lea rcx, [rsp+0x30], inside its site's check
        for (const uint32_t site : kBucketFilterSites) {
            const char* p = exe_at(site + kBucketFilterHookOffset, kBucketFilterHookLen);
            covered       = covered && p && std::memcmp(p, "\x48\x8D\x4C\x24\x30", kBucketFilterHookLen) == 0;
            bool in       = false;
            for (std::size_t i = 0; i < kBucketCodeCheckCount; ++i) {
                uint8_t b[256];
                in = in || (site == kBucketCodeChecks[i].rva &&
                            kBucketFilterHookOffset + kBucketFilterHookLen < guard_parse_hex(kBucketCodeChecks[i].hex, b, sizeof b));
            }
            covered = covered && in;
        }
        check(covered, "each hook replaces lea rcx, [rsp+0x30], inside its site's code check");
        // the entries' check: "mov rax, [r15]; mov rcx, [rax+0x428]" (10 bytes), inside its code check, after the entry
        // is marked hidden ("mov byte [rsi-4], 1" just before)
        const char* p = exe_at(kBucketShownSite - 4, 4 + kBucketShownHookLen);
        bool inside   = false;
        for (std::size_t i = 0; i < kBucketCodeCheckCount; ++i) {
            uint8_t b[256];
            const std::size_t n = guard_parse_hex(kBucketCodeChecks[i].hex, b, sizeof b);
            inside = inside || (kBucketCodeChecks[i].rva <= kBucketShownSite - 4 && kBucketShownSite + kBucketShownHookLen <= kBucketCodeChecks[i].rva + n);
        }
        check(p && std::memcmp(p, "\xC6\x46\xFC\x01\x49\x8B\x07\x48\x8B\x88\x28\x04\x00\x00", 14) == 0 && inside,
              "the entries' check's hook replaces mov rax, [r15]; mov rcx, [rax+0x428], inside its code check");
        // the filter's test: "call [rax+0x38]" (the car's value) just before, then "mov rdx, [rbx+0x30]; mov rcx, [rbx+0x28]"
        // (8 bytes), inside its code check
        p      = exe_at(kBucketMatchSite - 3, 3 + kBucketMatchHookLen);
        inside = false;
        for (std::size_t i = 0; i < kBucketCodeCheckCount; ++i) {
            uint8_t b[256];
            const std::size_t n = guard_parse_hex(kBucketCodeChecks[i].hex, b, sizeof b);
            inside = inside || (kBucketCodeChecks[i].rva <= kBucketMatchSite - 3 && kBucketMatchSite + kBucketMatchHookLen <= kBucketCodeChecks[i].rva + n);
        }
        check(p && std::memcmp(p, "\xFF\x50\x38\x48\x8B\x53\x30\x48\x8B\x4B\x28", 11) == 0 && inside,
              "the filter's test's hook replaces mov rdx, [rbx+0x30]; mov rcx, [rbx+0x28], inside its code check");
        check(exe_at(kRvaCarBucketColumn, 10) && std::memcmp(exe_at(kRvaCarBucketColumn, 10), "CarBucket", 10) == 0,
              "the bucket entries' column name is \"CarBucket\"");
    } else {
        std::printf("     (no exe given: its code isn't checked)\n");
    }
    std::printf(g_failed ? "%d check(s) FAILED\n" : "all checks passed\n", g_failed);
    return g_failed ? 1 : 0;
}
