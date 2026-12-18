// The wheel spacers' rules (src/spacer_rules.cpp), with no game: the rows made from a pack's when the database is
// built, on a copy of the game's own database in memory; the options as the hooks look them up; the parts view's
// statement, and the shop's own kind of query on the view it makes; the car build's slots and track, on a frame made
// here. Given the game's exe (forza_durango_release_final.exe), it also checks every byte the hooks rely on against it.
//   spacers_test.exe <gamedbRC.slt> [forza_durango_release_final.exe]
// Exits 0 when every check passes.
//   spacers_test.exe --parts-db <file>
// makes a database with nothing but the options' table, for the hook test (tests/run_hook_test.sh, "spacers").
//   spacers_test.exe --rows <database>
// says what the platform would make of a database's spacing rows (on a copy in memory): for trying a pack's SQL.
#include "spacers.hpp"

#include <windows.h>

#include "sqlite3.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

using namespace fh2platform;

namespace {

int g_failed = 0;

void check(bool ok, const char* what) {
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++g_failed;
}
bool has(const std::string& s, const char* x) { return s.find(x) != std::string::npos; }

bool run(sqlite3* db, const std::string& sql) {
    char* err     = nullptr;
    const bool ok = sqlite3_exec(db, sql.c_str(), nullptr, nullptr, &err) == SQLITE_OK;
    if (!ok) std::printf("     SQL failed: %s\n     %s\n", err ? err : "?", sql.c_str());
    sqlite3_free(err);
    return ok;
}
// Every row, columns joined by '|', rows by ' / '.
std::string q(sqlite3* db, const std::string& sql) {
    std::string out;
    sqlite3_stmt* st = nullptr;
    if (sqlite3_prepare_v2(db, sql.c_str(), -1, &st, nullptr) != SQLITE_OK) return std::string("error: ") + sqlite3_errmsg(db);
    while (sqlite3_step(st) == SQLITE_ROW) {
        if (!out.empty()) out += " / ";
        for (int c = 0; c < sqlite3_column_count(st); ++c) {
            const auto* t = reinterpret_cast<const char*>(sqlite3_column_text(st, c));
            out += (c ? "|" : "") + std::string(t ? t : "null");
        }
    }
    sqlite3_finalize(st);
    return out;
}

// The game's database, in memory.
sqlite3* copy_of(const char* file) {
    sqlite3 *from = nullptr, *db = nullptr;
    bool ok = sqlite3_open_v2(file, &from, SQLITE_OPEN_READONLY, nullptr) == SQLITE_OK &&
              sqlite3_open_v2(":memory:", &db, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, nullptr) == SQLITE_OK;
    if (ok) {
        sqlite3_backup* b = sqlite3_backup_init(db, "main", from, "main");
        ok                = b && sqlite3_backup_step(b, -1) == SQLITE_DONE;
        ok                = b && sqlite3_backup_finish(b) == SQLITE_OK && ok;
    }
    sqlite3_close(from);
    if (!ok) {
        sqlite3_close(db);
        return nullptr;
    }
    return db;
}

// A pack's car: the game's car 441 again, with a body and an engine row of its own, as a pack's SQL makes them.
std::string pack_car(int id, const char* name) {
    const std::string i = std::to_string(id);
    return "CREATE TEMP TABLE pc AS SELECT * FROM Data_Car WHERE Id = 441; UPDATE pc SET Id = " + i + ", MediaName = '" + name +
           "'; INSERT INTO Data_Car SELECT * FROM pc; DROP TABLE pc;"
           "INSERT INTO List_UpgradeCarBody (Id, Ordinal, Level, CarBodyID, IsStock, ManufacturerID, MassDiff, Price, RequiresGraphics) "
           "VALUES (" + i + "000, " + i + ", 0, " + i + "000, 1, 0, 0.0, 0, 1);"
           "INSERT INTO List_UpgradeEngine (Id, Ordinal, Level, EngineID, IsStock, ManufacturerID, Price, MassDiff, WeightDistDiff, "
           "DragScale, WindInstabilityScale) VALUES (" + i + "000, " + i + ", 0, 1, 1, 0, 0, 0.0, 0.0, 1.0, 1.0);";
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
    if (argc == 3 && std::string(argv[1]) == "--parts-db") {
        // for the hook test: a database with the options as the platform makes them, and nothing else
        sqlite3* made = nullptr;
        const bool ok = sqlite3_open_v2(argv[2], &made, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, nullptr) == SQLITE_OK &&
                        run(made, "CREATE TABLE Platform_WheelSpacers (PartId INTEGER PRIMARY KEY, Ordinal INT, PartEnum INT, IsStock INT, "
                                  "Level INT, Price INT, Metres REAL);"
                                  "INSERT INTO Platform_WheelSpacers VALUES (1503000000, 3000, 22, 1, 0, 0, 0.0), "
                                  "(1503000501, 3000, 22, 0, 1, 100, 0.02), (1650003000, 3000, 42, 1, 0, 0, 0.0), "
                                  "(1603000501, 3000, 42, 0, 1, 100, 0.035);");
        sqlite3_close(made);
        return ok ? 0 : 1;
    }
    if (argc == 3 && std::string(argv[1]) == "--rows") {
        sqlite3* db = copy_of(argv[2]);
        if (!db) return 1;
        run(db, kSpacerTablesSql);
        const SpacerRows rows = spacer_rows(db);
        for (const auto& n : rows.notes) std::printf("%s\n", n.c_str());
        std::printf("%d car(s): %d at the front, %d at the rear\n", rows.cars, rows.front, rows.rear);
        if (rows.cars) {
            std::printf("options by end and Level: %s\n",
                        q(db, "SELECT PartEnum, Level, count(*), min(Metres), max(Metres) FROM Platform_WheelSpacers GROUP BY PartEnum, Level").c_str());
            std::printf("categories: %s\n",
                        q(db, "SELECT id, PartEnum, AreaId, DisplayOrder, Name FROM UpgradeTypes WHERE IsException = 1 AND PartEnum IN (22, 42)").c_str());
            std::printf("option names: %s\n", q(db, "SELECT TypeId, Level, Name FROM Upgrades WHERE IsException = 1 ORDER BY id").c_str());
            // each car's shop list, as the game's statement with the platform's rows joins it to the names
            std::printf("cars whose options all have a name in the shop: %s of %s\n",
                        q(db, "SELECT count(*) FROM (SELECT s.Ordinal FROM Platform_WheelSpacers AS s GROUP BY s.Ordinal HAVING count(*) = "
                              "(SELECT count(*) FROM Platform_WheelSpacers AS p JOIN UpgradeTypes AS t ON t.PartEnum = p.PartEnum AND t.IsException = 1 "
                              "JOIN Upgrades AS u ON CAST(u.TypeId AS INTEGER) = t.id AND u.Level = p.Level AND u.IsException = 1 "
                              "WHERE p.Ordinal = s.Ordinal))").c_str(),
                        q(db, "SELECT count(DISTINCT Ordinal) FROM Platform_WheelSpacers").c_str());
        }
        sqlite3_close(db);
        return 0;
    }
    if (argc < 2) {
        std::printf("usage: spacers_test.exe <gamedbRC.slt> [forza_durango_release_final.exe]\n"
                    "       spacers_test.exe --parts-db <file to make>\n"
                    "       spacers_test.exe --rows <database with spacing rows>\n");
        return 2;
    }

    // ---- the rows
    sqlite3* db = copy_of(argv[1]);
    check(db != nullptr, "a copy of the game's database, in memory");
    if (!db) return 1;
    check(run(db, kSpacerTablesSql) && run(db, kSpacerTablesSql), "the packs' two tables are made, and making them again is no error");
    check(q(db, "SELECT group_concat(Name, ', ') FROM (SELECT Name FROM Platform_Features ORDER BY Name)") == "maker names as text, upgrade names as text, wheel spacers",
          "and the table that tells a pack's SQL what this platform does with the database");
    {
        const SpacerRows none = spacer_rows(db);
        check(none.cars == 0 && none.notes.empty() && q(db, "SELECT count(*) FROM sqlite_master WHERE name = 'Platform_WheelSpacers'") == "0",
              "no pack's rows: nothing made, nothing said");
    }
    const std::string types_before = q(db, "SELECT count(*), max(id) FROM UpgradeTypes"), upgrades_before = q(db, "SELECT count(*), max(id) FROM Upgrades");
    const std::string plates_before = q(db, "SELECT count(*) FROM List_UpgradeEngineRestrictorPlate");
    // A car with a restrictor plate of its own, and the electric car with its motor parts.
    const std::string plated = q(db, "SELECT e.Ordinal FROM List_UpgradeEngine AS e JOIN List_UpgradeEngineRestrictorPlate AS r ON "
                                     "r.EngineID = e.EngineID ORDER BY e.Ordinal LIMIT 1");
    const std::string electric = q(db, "SELECT m.Ordinal FROM List_UpgradeMotor AS m JOIN List_UpgradeMotorParts AS p ON p.MotorID = m.MotorID "
                                       "ORDER BY m.Ordinal LIMIT 1");
    std::printf("     a car with restrictor plates: %s; the electric car: %s\n", plated.c_str(), electric.c_str());
    check(!plated.empty() && !electric.empty() && plated != electric, "the game has a car with restrictor plates and one with motor parts");
    const std::string plated_name = q(db, "SELECT MediaName FROM Data_Car WHERE Id = " + plated);
    const std::string electric_name = q(db, "SELECT MediaName FROM Data_Car WHERE Id = " + electric);
    check(run(db, pack_car(3000, "PACK_Spacers") + pack_car(3001, "PACK_RearOnly") + pack_car(3002, "PACK_StockOnly") +
                      // 3000: its own body's row and three options at the front; two options and no body row at the rear
                      "INSERT INTO List_UpgradeCarBodyTrackSpacingFront (Id, CarBodyId, Spacing, IsStock, Level, Price) VALUES "
                      "(3000000, 3000000, 0.0, 1, 0, 0), (3000501, 3000000, 0.02, 0, 1, 100), (3000502, 3000000, 0.03, 0, 2, 200), "
                      "(3000503, 3000000, 0.04, 0, 3, 300),"
                      // rows that can't be: too far out, an option at Level 0, an Id too large, a second Level 1
                      "(3000504, 3000000, 0.9, 0, 4, 400), (3000505, 3000000, 0.05, 0, 0, 500), (60000000, 3000000, 0.05, 0, 5, 500), "
                      "(3000506, 3000000, 0.06, 0, 1, 600),"
                      // 3002 has only its own body's row: no options, so no parts
                      "(3002000, 3002000, 0.0, 1, 0, 0),"
                      // a body no car has
                      "(7777001, 7777000, 0.02, 0, 1, 100);"
                      "INSERT INTO List_UpgradeCarBodyTrackSpacingRear (Id, CarBodyId, Spacing, IsStock, Level, Price) VALUES "
                      "(3000501, 3000000, 0.035, 0, 1, 100), (3000502, 3000000, 0.045, 0, 2, 200), (3001501, 3001000, 0.01, 0, 1, NULL);"
                      // the game's own cars: front and rear options for the one with restrictor plates and for the electric one
                      "INSERT INTO List_UpgradeCarBodyTrackSpacingFront (Id, CarBodyId, Spacing, IsStock, Level, Price) VALUES "
                      "(" + plated + "501, " + plated + "000, 0.02, 0, 1, 100), (" + electric + "501, " + electric + "000, 0.02, 0, 1, 100);"
                      "INSERT INTO List_UpgradeCarBodyTrackSpacingRear (Id, CarBodyId, Spacing, IsStock, Level, Price) VALUES "
                      "(" + plated + "501, " + plated + "000, 0.03, 0, 1, 100), (" + electric + "501, " + electric + "000, 0.03, 0, 1, 100);"),
          "three pack cars and their rows, and rows for two of the game's own cars");
    const SpacerRows made = spacer_rows(db);
    for (const auto& n : made.notes) std::printf("     %s\n", n.c_str());
    std::printf("     %d car(s), %d front, %d rear\n", made.cars, made.front, made.rear);
    check(made.cars == 4 && made.front == 2 && made.rear == 3, "4 cars get parts: 2 at the front, 3 at the rear");
    bool said_plate = false, said_motor = false, said_rows = false;
    for (const auto& n : made.notes) {
        said_plate = said_plate || n == "wheel spacers: " + plated_name + " gets none at the front: an engine of its has restrictor plates, "
                                                                           "which are kept in the same part slot";
        said_motor = said_motor || n == "wheel spacers: " + electric_name + " gets none at the rear: its electric motor has parts, which are "
                                                                            "kept in the same part slot";
        said_rows  = said_rows || has(n, "wheel spacers: 4 row(s) of List_UpgradeCarBodyTrackSpacingFront are left out");
    }
    check(said_plate, "the log says the car with restrictor plates gets none at the front");
    check(said_motor, "the log says the electric car gets none at the rear");
    check(said_rows, "the log counts the rows that can't be (too far out, an option at Level 0, an Id too large, a second Level 1)");
    check(made.notes.size() == 3, "and says nothing else");
    // Platform_WheelSpacers: the options by car, PartIds from the rows' Ids, and a row for a body that had none
    check(q(db, "SELECT PartId, PartEnum, IsStock, Level, Price, Metres FROM Platform_WheelSpacers WHERE Ordinal = 3000 ORDER BY PartEnum, Level") ==
              "1503000000|22|1|0|0|0.0 / 1503000501|22|0|1|100|0.02 / 1503000502|22|0|2|200|0.03 / 1503000503|22|0|3|300|0.04 / "
              "1650003000|42|1|0|0|0.0 / 1603000501|42|0|1|100|0.035 / 1603000502|42|0|2|200|0.045",
          "car 3000's options: its rows at the front; at the rear a row for its own body is made");
    check(q(db, "SELECT PartId, PartEnum, Level, Price FROM Platform_WheelSpacers WHERE Ordinal = 3001 ORDER BY PartId") ==
              "1603001501|42|1|0 / 1650003001|42|0|0",
          "car 3001: the rear only, and a price that wasn't given is 0");
    check(q(db, "SELECT count(*) FROM Platform_WheelSpacers WHERE Ordinal IN (3002, 7777)") == "0", "no parts for a car without options, or a body no car has");
    check(q(db, "SELECT group_concat(DISTINCT PartEnum) FROM Platform_WheelSpacers WHERE Ordinal = " + plated) == "42" &&
              q(db, "SELECT group_concat(DISTINCT PartEnum) FROM Platform_WheelSpacers WHERE Ordinal = " + electric) == "22",
          "the car with restrictor plates has the rear ones only, the electric car the front ones only");
    // the slots' own kind of row, for no engine and no motor
    check(q(db, "SELECT count(*), min(EngineID), max(EngineID), min(TorqueScale), max(TorqueScale), max(MassDiff) FROM "
                "List_UpgradeEngineRestrictorPlate WHERE Id >= 1500000000") == "6|-1|-1|1.0|1.0|0.0" &&
              q(db, "SELECT count(*) FROM List_UpgradeEngineRestrictorPlate WHERE Id < 1500000000") == plates_before,
          "6 rows in the restrictor plates' table for no engine, changing nothing; the game's own are as they were");
    check(q(db, "SELECT count(*), min(MotorID), max(MotorID), max(TorqueScale), max(WeightDistDiff) FROM List_UpgradeMotorParts WHERE Id >= 1600000000") ==
              "7|-1|-1|1.0|0.0",
          "7 rows in the motor parts' table for no motor");
    check(q(db, "SELECT c.Level, c.IsStock, c.Price FROM List_UpgradeEngineRestrictorPlate AS c WHERE c.Id = 1503000502") == "2|0|200",
          "a part's row has its Level and price, for the game to read when it is bought");
    // the two categories, after the game's own under Tires & Rims, and an option name per Level
    check(q(db, "SELECT PartEnum, AreaId, IsException, DisplayOrder, EverymanUpgradeDisplayOrder, Name, IconPath = (SELECT IconPath FROM "
                "UpgradeTypes WHERE PartEnum = 10 AND IsException = 0) FROM UpgradeTypes WHERE IsException = 1 AND PartEnum IN (22, 42) ORDER BY PartEnum") ==
              "22|4|1|7|-1|Front Track Width|1 / 42|4|1|8|-1|Rear Track Width|1",
          "two categories under Tires & Rims, after the game's six, with the rim size's pictures");
    const std::string front_type = q(db, "SELECT id FROM UpgradeTypes WHERE PartEnum = 22 AND IsException = 1");
    const std::string rear_type  = q(db, "SELECT id FROM UpgradeTypes WHERE PartEnum = 42 AND IsException = 1");
    check(q(db, "SELECT Level, Name, IsException, IconPath <> '' FROM Upgrades WHERE TypeId = '" + front_type + "' ORDER BY Level") ==
              "0|Stock Track Width|1|1 / 1|Street Wheel Spacers|1|1 / 2|Sport Wheel Spacers|1|1 / 3|Race Wheel Spacers|1|1",
          "the front options' names: stock and three, each with a picture");
    check(q(db, "SELECT Level, Description FROM Upgrades WHERE TypeId = '" + rear_type + "' ORDER BY Level") ==
              "0|The rear wheels where the factory put them. / 1|Thin spacers behind the rear wheels: each wheel moves out a little, for a "
              "slightly wider track. / 2|Thicker spacers behind the rear wheels: each wheel moves out further, for a wider track.",
          "the rear options' descriptions: stock and two (no car has a third)");
    check(std::atol(q(db, "SELECT min(id) FROM Upgrades WHERE TypeId IN ('" + front_type + "', '" + rear_type + "')").c_str()) >
              std::atol(upgrades_before.substr(upgrades_before.find('|') + 1).c_str()) &&
              std::atol(front_type.c_str()) > std::atol(types_before.substr(types_before.find('|') + 1).c_str()),
          "the categories and the option names have ids after the game's own");
    std::printf("     UpgradeTypes before: %s, now: %s; Upgrades before: %s, now: %s\n", types_before.c_str(),
                q(db, "SELECT count(*), max(id) FROM UpgradeTypes").c_str(), upgrades_before.c_str(), q(db, "SELECT count(*), max(id) FROM Upgrades").c_str());

    // ---- the options as the hooks look them up
    const std::vector<SpacerPart> parts = spacer_parts(db);
    check(parts.size() == 13, "13 options in all");
    bool ordered = true;
    for (std::size_t i = 1; i < parts.size(); ++i) ordered = ordered && parts[i - 1].part < parts[i].part;
    check(ordered, "in PartId order");
    {
        const SpacerPart* p = spacer_find(parts, 1503000502);
        check(p && p->car == 3000 && p->slot == kSpacerFrontSlot && std::fabs(p->metres - 0.03f) < 1e-6f, "an option by its PartId: the car, the slot, the metres");
        check(!spacer_find(parts, 795001) && !spacer_find(parts, -1) && !spacer_find(parts, 0) && !spacer_find(parts, 1503000504),
              "a restrictor plate of the game's, an empty slot and a row left out are no options");
        check(spacer_find({}, 1503000502) == nullptr, "no options: nothing found");
    }

    // ---- the shop's list
    {
        const std::string game = "CREATE VIEW Profile0View_UpgradeParts AS SELECT 0 AS PartEnum, Id AS PartId, Ordinal, IsStock, Level, "
                                 "ManufacturerID, Price, 0 AS IsException FROM List_UpgradeEngine WHERE Ordinal = 3000 UNION SELECT 22 AS PartEnum, "
                                 "Id AS PartId, EngineId, IsStock, Level, ManufacturerID, Price, 0 AS IsException FROM "
                                 "List_UpgradeEngineRestrictorPlate WHERE EngineId = 1 UNION SELECT 10 AS PartEnum, Id AS PartId, Ordinal, IsStock, "
                                 "Level, 0, Price, 0 AS IsException FROM List_UpgradeRimSizeFront WHERE Ordinal = 441";
        std::string with;
        check(spacer_parts_view(game, &with) && with == game + " UNION SELECT PartEnum, PartId, Ordinal, IsStock, Level, 0, Price, 1 FROM "
                                                               "Platform_WheelSpacers WHERE Ordinal = 3000",
              "the statement that creates a car's parts view gets the car's rows of Platform_WheelSpacers");
        std::string again;
        check(!spacer_parts_view(with, &again), "a statement that has them is left alone");
        std::string padded;
        check(spacer_parts_view(std::string_view{(game + " \r\n").c_str(), game.size() + 4}, &padded) && padded == with,
              "spaces, line ends and the ending 0 after the statement don't count");
        std::string other;
        check(!spacer_parts_view("SELECT * FROM Upgrades WHERE TypeId = '22' AND IsException = 0 AND Level = 3 ORDER BY id", &other) &&
                  !spacer_parts_view("CREATE VIEW Profile0View_UpgradeTypes AS SELECT UpgradeTypes.* FROM UpgradeTypes JOIN "
                                     "Profile0View_UpgradeParts AS PartTable ON PartTable.PartEnum = UpgradeTypes.PartEnum", &other) &&
                  !spacer_parts_view(game + "; DROP TABLE Upgrades", &other) && !spacer_parts_view("", &other) && other.empty(),
              "other statements are left alone: a query, the categories' view, two statements in one, nothing");
        std::string no_car = game;
        no_car.replace(no_car.find("WHERE Ordinal = 3000"), 20, "WHERE Ordinal = ?1  ");
        check(!spacer_parts_view(no_car, &other), "a parts view without the car's number is left alone");
        // the view, and the shop's own kind of query on it: the categories with something to offer, and a category's parts
        check(run(db, with), "the game's SQLite's kind of statement runs with the rows added");
        const std::string categories =
            q(db, "SELECT UpgradeTypes.Name FROM UpgradeTypes JOIN Profile0View_UpgradeParts AS PartTable ON PartTable.PartEnum = "
                  "UpgradeTypes.PartEnum AND (PartTable.IsException = UpgradeTypes.IsException) GROUP BY id, UpgradeTypes.PartEnum, AreaId, "
                  "UpgradeTypes.IsException, Name, Description, IconPath, ImagePath, DisplayOrder HAVING COUNT(*) > 1 OR (COUNT(*) = 1 AND "
                  "PartTable.IsStock = 0) ORDER BY UpgradeTypes.AreaId, UpgradeTypes.DisplayOrder");
        std::printf("     categories: %s\n", categories.c_str());
        check(has(categories, "Front Track Width / Rear Track Width"), "the categories' query, as the game has it, lists both for car 3000");
        const std::string list = "SELECT Upgrades.Name, PartTable.PartId, PartTable.IsStock, PartTable.Price FROM UpgradeTypes JOIN Upgrades ON "
                                 "Upgrades.TypeId = UpgradeTypes.id JOIN Profile0View_UpgradeParts AS PartTable ON UpgradeTypes.PartEnum = "
                                 "PartTable.PartEnum AND Upgrades.Level = PartTable.Level AND Upgrades.IsException = PartTable.IsException WHERE "
                                 "UpgradeTypes.id = ";
        check(q(db, list + front_type + " ORDER BY PartTable.Level") ==
                  "Stock Track Width|1503000000|1|0 / Street Wheel Spacers|1503000501|0|100 / Sport Wheel Spacers|1503000502|0|200 / "
                  "Race Wheel Spacers|1503000503|0|300",
              "the parts' query, joined as the game joins it, lists the front options with their names and prices");
        check(q(db, list + rear_type + " ORDER BY PartTable.Level") ==
                  "Stock Track Width|1650003000|1|0 / Street Wheel Spacers|1603000501|0|100 / Sport Wheel Spacers|1603000502|0|200",
              "and the rear ones");
        const std::string plate_type = q(db, "SELECT id FROM UpgradeTypes WHERE PartEnum = 22 AND IsException = 0");
        check(!plate_type.empty() && q(db, list + plate_type) == "", "the restrictor plates' own category lists none of them");
    }

    // ---- the car build
    {
        int32_t copy[kPartSlots];
        for (auto& s : copy) s = 100;
        copy[kSpacerFrontSlot] = 1503000502;
        copy[kSpacerRearSlot]  = 1603000501;
        check(spacer_empty_slots(copy, parts) == 2 && copy[kSpacerFrontSlot] == -1 && copy[kSpacerRearSlot] == -1 && copy[0] == 100 &&
                  copy[21] == 100 && copy[23] == 100 && copy[41] == 100,
              "the build's copy: both borrowed slots emptied, the rest as they were");
        copy[kSpacerFrontSlot] = 795001;       // a restrictor plate of the game's
        copy[kSpacerRearSlot]  = 1503000502;   // a front option in the rear slot
        check(spacer_empty_slots(copy, parts) == 0 && copy[kSpacerFrontSlot] == 795001 && copy[kSpacerRearSlot] == 1503000502,
              "a real restrictor plate stays, and so does a PartId that isn't that slot's");
        copy[26] = 1503000502;
        check(spacer_empty_slots(copy, parts) == 0 && copy[26] == 1503000502, "only the two slots are looked at");

        uint8_t args[kArgsSize] = {};
        const auto set = [&](std::size_t at, int32_t v) { std::memcpy(args + at, &v, 4); };
        set(kArgsCar, 3000);
        for (std::size_t i = 0; i < kPartSlots; ++i) set(kArgsParts + 4 * i, -1);
        SpacerTrack t = spacer_track(args, parts);
        check(t.car == 3000 && t.front == 0 && t.rear == 0, "no spacer fitted: nothing added");
        set(kArgsParts + 4 * kSpacerFrontSlot, 1503000503);
        set(kArgsParts + 4 * kSpacerRearSlot, 1603000501);
        t = spacer_track(args, parts);
        check(std::fabs(t.front - 0.04f) < 1e-6f && std::fabs(t.rear - 0.035f) < 1e-6f,
              "the thickest at the front and the thinnest at the rear: the track 40 mm and 35 mm wider (each wheel 20 and 17.5)");
        set(kArgsParts + 4 * kSpacerFrontSlot, 1503000000);
        t = spacer_track(args, parts);
        check(t.front == 0 && std::fabs(t.rear - 0.035f) < 1e-6f, "the body's own row at the front adds nothing");
        args[kArgsStock] = 1;
        t = spacer_track(args, parts);
        check(t.front == 0 && t.rear == 0, "a build told to use the car's stock parts gets none");
        args[kArgsStock] = 0;
        set(kArgsCar, 3001);
        t = spacer_track(args, parts);
        check(t.front == 0 && t.rear == 0, "another car's parts add nothing");
        set(kArgsCar, 3000);
        set(kArgsParts + 4 * kSpacerRearSlot, 1503000503);
        t = spacer_track(args, parts);
        check(t.rear == 0, "a front option in the rear slot adds nothing");
    }
    sqlite3_close(db);

    // ---- another mod in the same slots
    {
        sqlite3* other = copy_of(argv[1]);
        run(other, kSpacerTablesSql);
        run(other, pack_car(3000, "PACK_Spacers") + "INSERT INTO List_UpgradeCarBodyTrackSpacingFront VALUES (3000501, 3000000, 0.02, 0, 1, 100);"
                                                   "CREATE TABLE Fh2wheels (Applied INT);");
        const std::string before = q(other, "SELECT count(*) FROM UpgradeTypes") + q(other, "SELECT count(*) FROM Upgrades") +
                                   q(other, "SELECT count(*) FROM List_UpgradeEngineRestrictorPlate");
        const SpacerRows left = spacer_rows(other);
        check(left.cars == 0 && left.notes.size() == 1 && has(left.notes[0], "another mod's parts are in the part slots they'd use"),
              "with fh2wheels' rows in the database, the packs' spacers are left out, and the log says so");
        check(before == q(other, "SELECT count(*) FROM UpgradeTypes") + q(other, "SELECT count(*) FROM Upgrades") +
                            q(other, "SELECT count(*) FROM List_UpgradeEngineRestrictorPlate") &&
                  q(other, "SELECT count(*) FROM sqlite_master WHERE name = 'Platform_WheelSpacers'") == "0" && spacer_parts(other).empty(),
              "and nothing is changed");
        sqlite3_close(other);
    }

    // ---- the code the hooks rely on
    check(kSpacerCodeCheckCount >= 6, "the code checks are listed");
    {
        uint8_t b[8];
        check(spacer_parse_hex("48 8B C4", b, sizeof b) == 3 && b[0] == 0x48 && b[1] == 0x8B && b[2] == 0xC4, "the checks' bytes are read");
        // each hook's bytes are inside a check, so a changed site is seen
        const struct {
            uint32_t rva, len;
        } sites[] = {{kRvaPrepare, 5}, {kRvaBuildSlots, 8}, {kRvaBuildTrack, 7}};
        bool covered = true;
        for (const auto& s : sites) {
            bool in = false;
            for (std::size_t i = 0; i < kSpacerCodeCheckCount; ++i) {
                uint8_t want[256];
                const std::size_t n = spacer_parse_hex(kSpacerCodeChecks[i].hex, want, sizeof want);
                in = in || (s.rva >= kSpacerCodeChecks[i].rva && s.rva + s.len <= kSpacerCodeChecks[i].rva + n);
            }
            covered = covered && in;
        }
        check(covered, "every hooked site is inside a code check");
    }
    if (argc > 2) {
        std::ifstream in{argv[2], std::ios::binary};
        g_exe.assign(std::istreambuf_iterator<char>(in), {});
        check(g_exe.size() > 0x1000, "the game's exe is read");
        for (std::size_t i = 0; i < kSpacerCodeCheckCount; ++i) {
            const SpacerCodeCheck& c = kSpacerCodeChecks[i];
            uint8_t want[256];
            const std::size_t n = spacer_parse_hex(c.hex, want, sizeof want);
            const char* at      = exe_at(c.rva, n);
            char what[160];
            std::snprintf(what, sizeof what, "game+0x%X is as the check has it: %s (%u bytes)", static_cast<unsigned>(c.rva), c.what,
                          static_cast<unsigned>(n));
            check(n > 0 && at && std::memcmp(at, want, n) == 0, what);
        }
        // the hooked instructions themselves
        const char* slots = exe_at(kRvaBuildSlots, 8);
        const char* track = exe_at(kRvaBuildTrack, 7);
        check(slots && std::memcmp(slots, "\xC5\xFA\x7F\x85\x28\x04\x00\x00", 8) == 0, "game+0x10567FB is vmovdqu [rbp+0x428], xmm0 (8 bytes)");
        check(track && std::memcmp(track, "\x48\x8D\x8D\xF0\x07\x00\x00", 7) == 0, "game+0x1058645 is lea rcx, [rbp+0x7F0] (7 bytes)");
    } else {
        std::printf("     (no exe given: the code checks aren't compared with it)\n");
    }

    std::printf(g_failed ? "\n%d FAILED\n" : "\nALL PASSED\n", g_failed);
    return g_failed ? 1 : 0;
}
