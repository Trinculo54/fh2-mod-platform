// The wheel spacers' rules, with no game in them (spacers.hpp): the rows made when the database is built, the
// options as the hooks look them up, the parts view's statement, the car build's slots and track, and the code the
// hooks rely on. The platform (database.cpp, spacers.cpp) and tests/spacers_test.cpp both use them.
#include "spacers.hpp"

#include "sqlite3.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace fh2platform {
namespace {

bool run(sqlite3* db, const std::string& sql) { return sqlite3_exec(db, sql.c_str(), nullptr, nullptr, nullptr) == SQLITE_OK; }

// The first column of the first row, or `none`.
int64_t number(sqlite3* db, const std::string& sql, int64_t none = 0) {
    sqlite3_stmt* q = nullptr;
    int64_t v       = none;
    if (sqlite3_prepare_v2(db, sql.c_str(), -1, &q, nullptr) == SQLITE_OK && sqlite3_step(q) == SQLITE_ROW &&
        sqlite3_column_type(q, 0) != SQLITE_NULL)
        v = sqlite3_column_int64(q, 0);
    sqlite3_finalize(q);
    return v;
}

bool has_table(sqlite3* db, const char* name) {
    return number(db, std::string("SELECT count(*) FROM sqlite_master WHERE type = 'table' AND name = '") + name + "'") > 0;
}

// One end of the car: the pack's table, the slot it borrows and what goes with it.
struct Axle {
    const char* table;
    int slot;
    int32_t first;       // kSpacerFrontParts or kSpacerRearParts
    const char* end;     // "front"
    const char* name;    // the category
    const char* about;
    const char* carrier; // the slot's own kind of row, for no engine or motor
    const char* taken;   // whether the car `b.Ordinal` has parts of the slot's own
    const char* why;     // and how the log says so
    int rim;             // the game's rim size category at this end (PartEnum), for the area, the place and the pictures
};
constexpr Axle kAxles[] = {
    {"List_UpgradeCarBodyTrackSpacingFront", kSpacerFrontSlot, kSpacerFrontParts, "front", "Front Track Width",
     "Fit wheel spacers to move the front wheels outwards, for a wider front track.",
     "INSERT OR IGNORE INTO List_UpgradeEngineRestrictorPlate (Id, EngineID, Level, IsStock, ManufacturerID, MassDiff, Price, "
     "TorqueScale) SELECT PartId, -1, Level, IsStock, 0, 0.0, Price, 1.0 FROM Platform_WheelSpacers WHERE PartEnum = 22",
     "EXISTS (SELECT 1 FROM List_UpgradeEngine AS e JOIN List_UpgradeEngineRestrictorPlate AS r ON r.EngineID = e.EngineID "
     "WHERE e.Ordinal = b.Ordinal)",
     "an engine of its has restrictor plates, which are kept in the same part slot", 10},
    {"List_UpgradeCarBodyTrackSpacingRear", kSpacerRearSlot, kSpacerRearParts, "rear", "Rear Track Width",
     "Fit wheel spacers to move the rear wheels outwards, for a wider rear track.",
     "INSERT OR IGNORE INTO List_UpgradeMotorParts (Id, MotorID, Level, IsStock, ManufacturerID, MassDiff, WeightDistDiff, Price, "
     "TorqueScale) SELECT PartId, -1, Level, IsStock, 0, 0.0, 0.0, Price, 1.0 FROM Platform_WheelSpacers WHERE PartEnum = 42",
     "EXISTS (SELECT 1 FROM List_UpgradeMotor AS m JOIN List_UpgradeMotorParts AS p ON p.MotorID = m.MotorID "
     "WHERE m.Ordinal = b.Ordinal)",
     "its electric motor has parts, which are kept in the same part slot", 11},
};

// An option's name and what the shop says about it, by Level. The same for every car, as every part's is: how far a
// car's wheels move is the pack's to say, car by car.
std::string level_name(int level) {
    switch (level) {
    case 0: return "Stock Track Width";
    case 1: return "Street Wheel Spacers";
    case 2: return "Sport Wheel Spacers";
    case 3: return "Race Wheel Spacers";
    }
    return "Wheel Spacers, Step " + std::to_string(level);
}
std::string level_about(int level, const char* end) {
    const std::string e = end;
    switch (level) {
    case 0: return "The " + e + " wheels where the factory put them.";
    case 1: return "Thin spacers behind the " + e + " wheels: each wheel moves out a little, for a slightly wider track.";
    case 2: return "Thicker spacers behind the " + e + " wheels: each wheel moves out further, for a wider track.";
    case 3: return "The thickest spacers behind the " + e + " wheels: each wheel moves out as far as it can go, for the widest track.";
    }
    return "Spacers behind the " + e + " wheels, for a wider track.";
}

} // namespace

// ---- the rows -------------------------------------------------------------------------------------------------

SpacerRows spacer_rows(sqlite3* db) {
    SpacerRows out;
    bool any = false;
    for (const Axle& a : kAxles)
        any = any || (has_table(db, a.table) && number(db, std::string("SELECT count(*) FROM ") + a.table + " WHERE ifnull(IsStock, 0) = 0") > 0);
    if (!any) return out;
    for (const char* t : {"List_UpgradeCarBody", "List_UpgradeEngine", "List_UpgradeEngineRestrictorPlate", "List_UpgradeMotor",
                          "List_UpgradeMotorParts", "UpgradeTypes", "Upgrades", "Data_Car"})
        if (!has_table(db, t)) {
            out.notes.push_back(std::string("wheel spacers: left out, because the database has no ") + t + " table");
            return out;
        }
    // Another mod's parts in the same slots, told apart from the slots' real parts the same way: fh2wheels' are.
    if (has_table(db, "Fh2wheels") ||
        number(db, "SELECT count(*) FROM UpgradeTypes WHERE IsException = 1 AND PartEnum IN (" + std::to_string(kSpacerFrontSlot) + ", " +
                       std::to_string(kSpacerRearSlot) + ")") > 0) {
        out.notes.push_back("wheel spacers: car packs' are left out, because another mod's parts are in the part slots they'd use "
                            "(fh2wheels gives every car wheel offsets of its own)");
        return out;
    }
    if (!run(db, "SAVEPOINT spacers")) return out;
    bool ok = run(db, "DROP TABLE IF EXISTS Platform_WheelSpacers") &&
              run(db, "CREATE TABLE Platform_WheelSpacers (PartId INTEGER PRIMARY KEY, Ordinal INT, PartEnum INT, IsStock INT, "
                      "Level INT, Price INT, Metres REAL)");
    for (const Axle& a : kAxles) {
        if (!ok || !has_table(db, a.table)) continue;
        const std::string slot = std::to_string(a.slot), first = std::to_string(a.first), max_id = std::to_string(kSpacerMaxRowId);
        const std::string mine = "FROM Platform_WheelSpacers WHERE PartEnum = " + slot;
        // a pack's rows whose body is a car's, for bodies with an option
        const std::string rows = std::string("FROM ") + a.table + " AS s JOIN List_UpgradeCarBody AS b ON b.CarBodyID = s.CarBodyId "
                                 "WHERE EXISTS (SELECT 1 FROM " + a.table + " AS o WHERE o.CarBodyId = s.CarBodyId AND ifnull(o.IsStock, 0) = 0)";
        // cars whose slot is taken by its own kind of part
        sqlite3_stmt* q = nullptr;
        if (sqlite3_prepare_v2(db, ("SELECT DISTINCT b.Ordinal, (SELECT MediaName FROM Data_Car WHERE Id = b.Ordinal) " + rows + " AND " +
                                    a.taken + " ORDER BY b.Ordinal").c_str(), -1, &q, nullptr) == SQLITE_OK)
            while (sqlite3_step(q) == SQLITE_ROW) {
                const auto* name = reinterpret_cast<const char*>(sqlite3_column_text(q, 1));
                out.notes.push_back("wheel spacers: " + (name ? std::string(name) : "car " + std::to_string(sqlite3_column_int64(q, 0))) +
                                    " gets none at the " + a.end + ": " + a.why);
            }
        sqlite3_finalize(q);
        const std::string free = rows + " AND NOT " + a.taken;
        const int64_t given = number(db, "SELECT count(*) " + free);
        ok = ok && run(db, "INSERT OR IGNORE INTO Platform_WheelSpacers (PartId, Ordinal, PartEnum, IsStock, Level, Price, Metres) "
                           "SELECT " + first + " + s.Id, b.Ordinal, " + slot + ", ifnull(s.IsStock, 0) <> 0, "
                           "CASE WHEN ifnull(s.IsStock, 0) <> 0 THEN 0 ELSE s.Level END, "
                           "CASE WHEN ifnull(s.IsStock, 0) <> 0 THEN 0 ELSE max(ifnull(s.Price, 0), 0) END, s.Spacing " + free +
                           " AND s.Id > 0 AND s.Id < " + max_id + " AND b.Ordinal > 0 AND b.Ordinal < " + max_id +
                           " AND abs(s.Spacing) <= " + std::to_string(kSpacerMaxMetres) +
                           " AND (ifnull(s.IsStock, 0) <> 0 OR s.Level BETWEEN 1 AND 99)");
        // one row a car and Level; no car with only its own body's row; and every car with a row for its own body
        ok = ok && run(db, "DELETE " + mine + " AND PartId NOT IN (SELECT min(PartId) " + mine + " GROUP BY Ordinal, Level)");
        ok = ok && run(db, "DELETE " + mine + " AND Ordinal NOT IN (SELECT Ordinal " + mine + " AND IsStock = 0)");
        if (const int64_t kept = number(db, "SELECT count(*) " + mine); ok && kept < given)
            out.notes.push_back("wheel spacers: " + std::to_string(given - kept) + " row(s) of " + a.table +
                                " are left out: a row needs an Id from 1 to " + std::to_string(kSpacerMaxRowId - 1) +
                                ", a Spacing of at most half a metre and, for an option, a Level from 1 up that no other row of the car has");
        ok = ok && run(db, "INSERT OR IGNORE INTO Platform_WheelSpacers (PartId, Ordinal, PartEnum, IsStock, Level, Price, Metres) "
                           "SELECT " + first + " + " + max_id + " + c.Ordinal, c.Ordinal, " + slot + ", 1, 0, 0, 0.0 FROM (SELECT DISTINCT Ordinal " +
                           mine + ") AS c WHERE NOT EXISTS (SELECT 1 FROM Platform_WheelSpacers AS o WHERE o.Ordinal = c.Ordinal AND "
                           "o.PartEnum = " + slot + " AND o.IsStock = 1)");
        const int cars = static_cast<int>(number(db, "SELECT count(DISTINCT Ordinal) " + mine));
        if (!ok || !cars) continue;
        // the category, next to the game's rim size category at this end, and after every category there
        const std::string rim = "FROM UpgradeTypes WHERE PartEnum = " + std::to_string(a.rim) + " AND IsException = 0 ORDER BY id LIMIT 1";
        const int64_t rim_type = number(db, "SELECT id " + rim, -1);
        if (rim_type < 0) {
            out.notes.push_back(std::string("wheel spacers: none at the ") + a.end + ", because the database has no rim size category to put them next to");
            ok = ok && run(db, "DELETE " + mine);
            continue;
        }
        const int64_t type = number(db, "SELECT max(id) FROM UpgradeTypes") + 1;
        ok = ok && sqlite3_prepare_v2(db, ("INSERT INTO UpgradeTypes (id, PartEnum, AreaId, IsException, DisplayOrder, "
                                          "EverymanUpgradeDisplayOrder, Name, Description, IconPath, ImagePath) SELECT ?1, " + slot +
                                          ", t.AreaId, 1, (SELECT max(DisplayOrder) FROM UpgradeTypes WHERE AreaId = t.AreaId) + 1, -1, ?2, ?3, "
                                          "t.IconPath, t.ImagePath FROM UpgradeTypes AS t WHERE t.id = ?4").c_str(), -1, &q, nullptr) == SQLITE_OK;
        if (ok) {
            sqlite3_bind_int64(q, 1, type);
            sqlite3_bind_text(q, 2, a.name, -1, SQLITE_STATIC);
            sqlite3_bind_text(q, 3, a.about, -1, SQLITE_STATIC);
            sqlite3_bind_int64(q, 4, rim_type);
            ok = sqlite3_step(q) == SQLITE_DONE;
        }
        sqlite3_finalize(q);
        q = nullptr;
        // an option name for each Level some car has, with the rim size's picture of that Level (or the one below)
        std::vector<int> levels;
        if (ok && sqlite3_prepare_v2(db, ("SELECT DISTINCT Level " + mine + " ORDER BY Level").c_str(), -1, &q, nullptr) == SQLITE_OK)
            while (sqlite3_step(q) == SQLITE_ROW) levels.push_back(sqlite3_column_int(q, 0));
        sqlite3_finalize(q);
        q = nullptr;
        for (const int level : levels) {
            if (!ok) break;
            const std::string name = level_name(level), about = level_about(level, a.end), type_text = std::to_string(type);
            ok = sqlite3_prepare_v2(db, "INSERT INTO Upgrades (id, TypeId, IsException, Name, Level, Description, IconPath, ImagePath) "
                                        "VALUES ((SELECT max(id) FROM Upgrades) + 1, ?1, 1, ?2, ?3, ?4, "
                                        "ifnull((SELECT IconPath FROM Upgrades WHERE CAST(TypeId AS INTEGER) = ?5 AND IsException = 0 AND "
                                        "Level <= ?3 ORDER BY Level DESC LIMIT 1), ''), "
                                        "ifnull((SELECT ImagePath FROM Upgrades WHERE CAST(TypeId AS INTEGER) = ?5 AND IsException = 0 AND "
                                        "Level <= ?3 ORDER BY Level DESC LIMIT 1), ''))", -1, &q, nullptr) == SQLITE_OK;
            if (ok) {
                sqlite3_bind_text(q, 1, type_text.c_str(), -1, SQLITE_TRANSIENT);
                sqlite3_bind_text(q, 2, name.c_str(), -1, SQLITE_TRANSIENT);
                sqlite3_bind_int(q, 3, level);
                sqlite3_bind_text(q, 4, about.c_str(), -1, SQLITE_TRANSIENT);
                sqlite3_bind_int64(q, 5, rim_type);
                ok = sqlite3_step(q) == SQLITE_DONE;
            }
            sqlite3_finalize(q);
            q = nullptr;
        }
        ok = ok && run(db, a.carrier);
        (a.slot == kSpacerFrontSlot ? out.front : out.rear) = cars;
    }
    if (ok) {
        out.cars = static_cast<int>(number(db, "SELECT count(DISTINCT Ordinal) FROM Platform_WheelSpacers"));
        if (!out.cars) ok = run(db, "DROP TABLE Platform_WheelSpacers");
    }
    if (ok && run(db, "RELEASE spacers")) return out;
    const std::string why = sqlite3_errmsg(db);
    run(db, "ROLLBACK TO spacers");
    run(db, "RELEASE spacers");
    out.cars = out.front = out.rear = 0;
    out.notes.push_back("wheel spacers: left out, because their rows couldn't be made (" + why + ")");
    return out;
}

// ---- the fitted option --------------------------------------------------------------------------------------------

std::vector<SpacerPart> spacer_parts(sqlite3* db) {
    std::vector<SpacerPart> parts;
    if (!has_table(db, "Platform_WheelSpacers")) return parts;
    sqlite3_stmt* q = nullptr;
    if (sqlite3_prepare_v2(db, "SELECT PartId, Ordinal, PartEnum, Metres FROM Platform_WheelSpacers ORDER BY PartId", -1, &q, nullptr) == SQLITE_OK)
        while (sqlite3_step(q) == SQLITE_ROW) {
            SpacerPart p;
            p.part   = sqlite3_column_int(q, 0);
            p.car    = sqlite3_column_int(q, 1);
            p.slot   = sqlite3_column_int(q, 2);
            p.metres = static_cast<float>(sqlite3_column_double(q, 3));
            if ((p.slot == kSpacerFrontSlot || p.slot == kSpacerRearSlot) && p.part > 0 && std::fabs(p.metres) <= kSpacerMaxMetres)
                parts.push_back(p);
        }
    sqlite3_finalize(q);
    return parts;
}

const SpacerPart* spacer_find(const std::vector<SpacerPart>& parts, int32_t part) {
    const auto at = std::lower_bound(parts.begin(), parts.end(), part, [](const SpacerPart& p, int32_t id) { return p.part < id; });
    return at != parts.end() && at->part == part ? &*at : nullptr;
}

// ---- the shop's list ------------------------------------------------------------------------------------------------

// The game's statement: "CREATE VIEW <profile>View_UpgradeParts AS SELECT 0 AS PartEnum, Id AS PartId, Ordinal, IsStock,
// Level, ManufacturerID, Price, 0 AS IsException FROM List_UpgradeEngine WHERE Ordinal = <car> UNION SELECT ...", a
// SELECT for each part table. The car's rows of Platform_WheelSpacers join them, as parts with IsException 1.
bool spacer_parts_view(std::string_view sql, std::string* out) {
    constexpr std::string_view create = "CREATE VIEW ", view = "View_UpgradeParts AS SELECT", car = "WHERE Ordinal = ";
    while (!sql.empty() && (sql.back() == '\0' || sql.back() == ' ' || sql.back() == '\t' || sql.back() == '\r' || sql.back() == '\n'))
        sql.remove_suffix(1);
    if (sql.size() < 64 || sql.substr(0, create.size()) != create) return false;
    const auto v = sql.find(view);
    if (v == std::string_view::npos || sql.find(';') != std::string_view::npos ||
        sql.find("Platform_WheelSpacers") != std::string_view::npos)
        return false;
    auto c = sql.find(car, v);
    if (c == std::string_view::npos) return false;
    c += car.size();
    std::size_t digits = 0;
    while (c + digits < sql.size() && sql[c + digits] >= '0' && sql[c + digits] <= '9') ++digits;
    if (!digits || digits > 9) return false;
    out->assign(sql);
    out->append(" UNION SELECT PartEnum, PartId, Ordinal, IsStock, Level, 0, Price, 1 FROM Platform_WheelSpacers WHERE Ordinal = ");
    out->append(sql.substr(c, digits));
    return true;
}

// ---- the car build ----------------------------------------------------------------------------------------------------

int spacer_empty_slots(int32_t* copy, const std::vector<SpacerPart>& parts) {
    int emptied = 0;
    for (const int slot : {kSpacerFrontSlot, kSpacerRearSlot})
        if (const SpacerPart* p = spacer_find(parts, copy[slot]); p && p->slot == slot) {
            copy[slot] = -1;
            ++emptied;
        }
    return emptied;
}

SpacerTrack spacer_track(const uint8_t* args, const std::vector<SpacerPart>& parts) {
    SpacerTrack t;
    std::memcpy(&t.car, args + kArgsCar, 4);
    if (args[kArgsStock]) return t;   // the car's stock parts, whatever the argument holds
    int32_t fitted[kPartSlots];
    std::memcpy(fitted, args + kArgsParts, sizeof fitted);
    if (const SpacerPart* p = spacer_find(parts, fitted[kSpacerFrontSlot]); p && p->slot == kSpacerFrontSlot && p->car == t.car)
        t.front = p->metres;
    if (const SpacerPart* p = spacer_find(parts, fitted[kSpacerRearSlot]); p && p->slot == kSpacerRearSlot && p->car == t.car)
        t.rear = p->metres;
    return t;
}

// ---- the code relied on ---------------------------------------------------------------------------------------------

// From the exe on disk (forza_durango_release_final.exe of 24 Nov 2015). Each range is whole instructions.
// clang-format off
const SpacerCodeCheck kSpacerCodeChecks[] = {
    // sqlite3Prepare: its arguments to their home slots, and its frame
    {0x3CDC0, "44 89 4C 24 20 44 89 44 24 18 48 89 54 24 10 48 89 4C 24 08 48 81 EC 88 00 00 00", "the game's SQLite: sqlite3Prepare"},
    // the car build's start: the parts argument (r8) to its home slot, and rbp = the entry rsp - 0xDA8
    {0x1056210, "48 8B C4 4C 89 40 18 48 89 50 10 48 89 48 08 55 56 57 41 54 41 55 41 56 41 57 48 8D A8 58 F2 FF FF 48 81 "
                "EC 70 0E 00 00",
     "the car build: its frame"},
    // the copy of the parts at rbp+0x920, 43 slots from +0x928, all empty; then whether the argument says to use the
    // car's stock parts ([arg+0x168]), which game+0x104D5F0 fills in
    {0x10566EC, "89 9D 20 09 00 00 89 9D 24 09 00 00 41 8B CD 48 8D 95 28 09 00 00 0F 1F 40 00 66 66 0F 1F 84 00 00 00 00 "
                "00 89 1A FF C1 48 8D 52 04 48 63 C1 48 83 F8 2B 72 EF 41 80 BC 24 68 01 00 00 00 74 31 4C 89 6D 38 49 8B "
                "3E 48 85 FF 74 09 48 8B 07 48 8B CF FF 50 10 48 89 7D 38 45 8B C7 48 8D 55 38 48 8D 8D 20 09 00 00 E8 98 "
                "6E FF FF E9 96 00 00 00",
     "the car build: the empty copy of the parts and the stock parts"},
    // or the argument's parts, from arg+4, copied; both ways go on at game+0x10567F3, and the first hook is the
    // instruction after it (game+0x10567FB, 8 bytes)
    {0x105675D, "49 8D 44 24 04 48 8D 8D 20 09 00 00 BA 01 00 00 00 66 90 C5 F8 10 00 C5 F8 11 01 C5 F8 10 48 10 C5 F8 11 "
                "49 10 C5 F8 10 40 20 C5 F8 11 41 20 C5 F8 10 48 30 C5 F8 11 49 30 C5 F8 10 40 40 C5 F8 11 41 40 C5 F8 10 "
                "48 50 C5 F8 11 49 50 C5 F8 10 40 60 C5 F8 11 41 60 48 8D 89 80 00 00 00 C5 F8 10 48 70 C5 F8 11 49 F0 48 "
                "8D 80 80 00 00 00 48 FF CA 75 9F C5 F8 10 00 C5 F8 11 01 C5 F8 10 48 10 C5 F8 11 49 10 C5 F8 10 40 20 C5 "
                "F8 11 41 20 8B 40 30 89 41 30 C5 F9 6F 05 15 23 DC 00 C5 FA 7F 85 28 04 00 00",
     "the car build: the copy of the parts"},
    // what the build does with the copy next: one forced induction part at most, by slot ([rbp+4*slot+0x928])
    {0x1056803, "C7 85 38 04 00 00 1C 00 00 00 C7 85 3C 04 00 00 15 00 00 00 45 32 C0 41 8B D5 48 8D 8D 28 04 00 00 0F 1F "
                "40 00 0F 1F 84 00 00 00 00 00 48 63 01 83 BC 85 28 09 00 00 00 7C 0F 45 84 C0 74 07 89 9C 85 28 09 00 00 "
                "41 B0 01 FF C2 48 83 C1 04 48 63 C2 48 83 F8 06 72 D5",
     "the car build: the parts by slot"},
    // ModelFrontTrackOuter stored at [rdi+0xF4], ModelRearTrackOuter read and stored at [rdi+0xF8]; the second hook is
    // the instruction after that (game+0x1058645, 7 bytes)
    {0x10585F7, "C5 FA 11 87 F4 00 00 00 48 8D 8D 70 08 00 00 E8 85 39 80 00 48 8D 15 A6 4A E9 00 48 8D 8D F0 07 00 00 E8 "
                "02 D6 1B FF 90 48 8D 4C 24 50 E8 B7 3A AA FF 4C 8B 00 48 8D 95 F0 07 00 00 48 8B C8 41 FF 90 30 01 00 00 "
                "C5 FA 11 87 F8 00 00 00 48 8D 8D F0 07 00 00 E8 3F 39 80 00",
     "the car build: the track widths"},
    // the column that second value is read by
    {0x1EED0B8, "4D 6F 64 65 6C 52 65 61 72 54 72 61 63 6B 4F 75 74 65 72 00", "the car build: ModelRearTrackOuter"},
};
// clang-format on
const std::size_t kSpacerCodeCheckCount = sizeof kSpacerCodeChecks / sizeof kSpacerCodeChecks[0];

std::size_t spacer_parse_hex(const char* s, uint8_t* out, std::size_t cap) {
    std::size_t n = 0;
    while (*s && n < cap) {
        while (*s == ' ') ++s;
        if (!s[0] || !s[1]) break;
        const char b[3] = {s[0], s[1], 0};
        out[n++]        = static_cast<uint8_t>(std::strtoul(b, nullptr, 16));
        s += 2;
    }
    return n;
}

} // namespace fh2platform
