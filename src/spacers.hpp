// Wheel spacers for car packs' cars (platform 2.9.4): a wider track at the front or the rear, as an upgrade part.
//
// Forza Horizon 2 has no such part: a car's track is two columns of Data_CarBody (ModelFrontTrackOuter and
// ModelRearTrackOuter), and no upgrade table changes them. Later Forza games have two tables for it,
// List_UpgradeCarBodyTrackSpacingFront and ...Rear, a row per car body and option, and a pack gives its car's
// options in tables of the same names here. The platform makes the rest:
//
//  - Somewhere to keep the fitted option. A save has one part per part slot (PartEnum 0-42, a Career_Garage column
//    each), and the game has no slot to spare, so the options borrow two that almost no car uses: the restrictor
//    plate's (22) for the front and the motor parts' (42) for the rear. A car whose engine has restrictor plates
//    gets no front options, and an electric car with motor parts no rear ones (spacer_rows says so in the log).
//  - The rows the game needs (spacer_rows, when the database is built): the options as the game's own kind of row
//    in those two slots' tables, for no engine and no motor, so the game finds one when it is bought or fitted; two
//    categories under Tires & Rims and their options' names (UpgradeTypes and Upgrades, IsException 1, which keeps
//    them apart from the slots' real parts); and Platform_WheelSpacers, the options by car.
//  - The options in the shop (spacers.cpp): the game lists a car's parts from a view it creates when the car is
//    loaded, "CREATE VIEW <profile>View_UpgradeParts AS SELECT ...", one SELECT per part table. The platform adds
//    the car's rows of Platform_WheelSpacers to that statement (spacer_parts_view) as the game's SQLite prepares
//    it (game+0x3CDC0).
//  - The track itself (spacers.cpp): the car build (game+0x1056210) works on a copy of the car's parts. Right
//    after it has the copy (game+0x10567FB) the borrowed slots are emptied in it, so the game doesn't load a
//    spacer as a restrictor plate; and right after it has stored the body's two track widths in the car's model
//    data (game+0x1058645), the fitted options' spacing is added to them: a row's Spacing is how much wider the
//    track is with it, as the columns are whole track widths (each wheel moves out by half of it).
//
// Nothing is hooked unless the database the game reads has such rows, and only when every byte relied on is as
// the exe on disk has it. The method, the slots and the sites are those of conner-mcvay's fh2wheels (MIT), which
// gives every car offsets of its own; with fh2wheels' rows in the database the platform leaves its own out.
//
// The rules have no game in them, so tests/spacers_test.cpp runs them on their own.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

struct sqlite3;
struct FH2ModApi;

namespace fh2platform {

// ---- the rows -------------------------------------------------------------------------------------------------

// The tables a pack's rows go in, named as later Forza games name theirs and meaning what theirs mean: Spacing is
// how much wider the axle's track is with the part fitted, in metres (each wheel moves out by half of it: Forza
// Horizon 6's Forza Edition cars' bodywork is wider than their plain cars' by about their stock rows' Spacing, not
// twice it); the body's own row has IsStock 1 and Level 0, an option IsStock 0 and Level 1 up. Made before any
// pack's or mod's SQL runs, so a pack can INSERT without more ado.
//
// With them, Platform_Features: a row for each thing the platform does with the database that a pack's SQL may
// want to know of before it relies on it. A pack that makes the same (empty) table itself, IF NOT EXISTS, can ask
// on any platform: on one from before the table there is no row, and no error either.
inline constexpr const char* kSpacerTablesSql =
    "CREATE TABLE IF NOT EXISTS List_UpgradeCarBodyTrackSpacingFront (Id INTEGER PRIMARY KEY, CarBodyId INT, Spacing REAL, "
    "IsStock INT, Level INT, Price INT);"
    "CREATE TABLE IF NOT EXISTS List_UpgradeCarBodyTrackSpacingRear (Id INTEGER PRIMARY KEY, CarBodyId INT, Spacing REAL, "
    "IsStock INT, Level INT, Price INT);"
    "CREATE TABLE IF NOT EXISTS Platform_Features (Name TEXT PRIMARY KEY);"
    "INSERT OR IGNORE INTO Platform_Features (Name) VALUES ('upgrade names as text'), ('wheel spacers'), ('maker names as text');";

inline constexpr int kSpacerFrontSlot = 22;   // PartEnum: List_UpgradeEngineRestrictorPlate's
inline constexpr int kSpacerRearSlot  = 42;   // List_UpgradeMotorParts'
// A fitted option's PartId, which the save keeps: these plus the pack row's Id (under kSpacerMaxRowId), so it stays
// the same from launch to launch as long as the car keeps its Id. A car with options but no row for its own body
// gets one at ... + kSpacerMaxRowId + <the car's Id>.
inline constexpr int32_t kSpacerFrontParts = 1500000000;
inline constexpr int32_t kSpacerRearParts  = 1600000000;
inline constexpr int32_t kSpacerMaxRowId   = 50000000;
inline constexpr double kSpacerMaxMetres   = 0.5;   // a row further out or in than this is left out

struct SpacerRows {
    int cars = 0, front = 0, rear = 0;   // cars with options, and how many have them at each end
    std::vector<std::string> notes;      // for platform.log, each a sentence
};
// Makes the game's rows from the packs' (see above), in a database copy being built. Call it after every pack's and
// mod's SQL has run, and before the names given as text become string-table keys.
SpacerRows spacer_rows(sqlite3* db);

// ---- the fitted option --------------------------------------------------------------------------------------------

struct SpacerPart {
    int32_t part  = 0;   // the PartId
    int32_t car   = 0;   // Data_Car.Id
    int32_t slot  = 0;   // kSpacerFrontSlot or kSpacerRearSlot
    float metres  = 0;   // the track's gain: each wheel moves out by half of it
};
// Platform_WheelSpacers as a database has it (none when it has no such table), in PartId order.
std::vector<SpacerPart> spacer_parts(sqlite3* db);
// The part with that PartId, or nullptr. `parts` is in PartId order.
const SpacerPart* spacer_find(const std::vector<SpacerPart>& parts, int32_t part);

// ---- the shop's list ------------------------------------------------------------------------------------------------

// For the statement that creates a car's parts view, the same statement with the car's spacers added; false for
// any other statement, and for one that has them already (SQLite prepares a statement again when the schema changes).
bool spacer_parts_view(std::string_view sql, std::string* out);

// ---- the car build ----------------------------------------------------------------------------------------------------

// The build's frame (rbp = its entry rsp - 0xDA8) and its parts argument (r8, kept in its home slot):
inline constexpr uintptr_t kBuildArgs   = 0xDC0;   // [rbp + ...]: the parts argument
inline constexpr uintptr_t kBuildCopy   = 0x928;   // rbp + ...: the working copy's PartId of PartEnum 0, 43 ints
inline constexpr std::size_t kPartSlots = 43;
// The argument: the car's Id, two more ints, a PartId per PartEnum, and whether the build is to use the car's stock
// parts instead of them (then the copy is filled by game+0x104D5F0, not from the argument).
inline constexpr std::size_t kArgsCar = 0, kArgsParts = 0xC, kArgsStock = 0x168, kArgsSize = 0x16C;
// The car's model data (rdi in the build): the two track widths, in metres.
inline constexpr std::size_t kModelFrontTrack = 0xF4, kModelRearTrack = 0xF8;

// Empties (-1) the borrowed slots of the working copy that hold one of `parts`. -> how many.
int spacer_empty_slots(int32_t* copy, const std::vector<SpacerPart>& parts);
// What the fitted options add to the car's track widths (both wheels together), from the parts argument's bytes.
struct SpacerTrack {
    float front = 0, rear = 0;
    int32_t car = 0;
};
SpacerTrack spacer_track(const uint8_t* args, const std::vector<SpacerPart>& parts);

// ---- the code relied on ---------------------------------------------------------------------------------------------

inline constexpr uint32_t kRvaPrepare    = 0x3CDC0;     // the game's SQLite: sqlite3Prepare(db, zSql, nBytes, ...)
inline constexpr uint32_t kRvaBuildSlots = 0x10567FB;   // the car build, with its copy of the parts made
inline constexpr uint32_t kRvaBuildTrack = 0x1058645;   // the car build, with both track widths stored

struct SpacerCodeCheck {
    uint32_t rva;
    const char* hex;   // the bytes the exe has there, as "48 8B ..."
    const char* what;
};
extern const SpacerCodeCheck kSpacerCodeChecks[];
extern const std::size_t kSpacerCodeCheckCount;
// "48 8B C4" -> bytes; returns how many (at most `cap`).
std::size_t spacer_parse_hex(const char* s, uint8_t* out, std::size_t cap);

// ---- the platform's side (spacers.cpp) --------------------------------------------------------------------------------

// Starts the spacers' thread: once the game's code is ready, it reads the options from the database the game reads,
// and when there are any, checks the code and puts the hooks in, or says why not. Call once, after the database is
// built.
void spacers_start(const FH2ModApi* api);
// The options in the database the game reads this session (database.cpp), in PartId order: none when it isn't one
// the platform built with a pack's spacers.
std::vector<SpacerPart> spacer_parts_read();

} // namespace fh2platform
