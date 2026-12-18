// Which game the platform runs for (platform 2.10.0).
//
// Azimuth runs Forza Horizon 2 (title 1A96545B, the 24 Nov 2015 exe) and the standalone Forza Horizon 2 Presents
// Fast & Furious (title 5A9771A4, the 27 Jul 2015 exe), and the platform serves both. Each has its own mods folder
// (fh2-mods, fh2ff-mods), with its own platform files, logs and crash reports, so a mod made for one never loads
// in the other.
//
// The game is decided once, before any mod loads: from Azimuth's command line, from the only one of the two set up
// in data\azimuth.ini, or from the launcher's pick (the title gate, titles.cpp). Until then game() is FH2.
//
// The platform's own sites in the game are written as FH2's offsets (the 24 Nov 2015 exe's, as in fh2game.h).
// game_rva() gives the running game's offset for one: FH2's as it is, and in Fast & Furious its counterpart from
// ff_offsets.inc (made by tools/port/match_exes.py and make_offsets.py, which pair the two exes' code), or 0 when
// there's none. Every feature checks its sites before it hooks or calls them, so one the other exe doesn't have is
// left off with a log line rather than run.
#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <initializer_list>
#include <string>

namespace fh2platform {

enum class GameId { fh2, ff };

struct GameInfo {
    GameId id;
    const char* name;        // "Forza Horizon 2"
    const char* exe;         // "the 24 Nov 2015 exe"
    const wchar_t* title;    // its [title-<id>] in data\azimuth.ini, lower case
    const wchar_t* title_dir; // data\titles\<this>
    const wchar_t* mods;     // the mods folder next to azimuth.exe
    const wchar_t* cars;     // the car packs' folder next to it
    uint32_t stamp, size;    // its exe's TimeDateStamp and SizeOfImage
};

// Where FH2's .text ends: an offset past it is data (a vtable, a string, a global).
inline constexpr uintptr_t kFH2CodeEnd = 0x1DB5000;

extern const GameInfo kFH2;
extern const GameInfo kFF;

// The game the platform runs for: FH2 until set_game says otherwise.
const GameInfo& game();
inline bool game_is_ff() { return game().id == GameId::ff; }
// Once, before any mod loads (the loader).
void set_game(const GameInfo& g);
// The game whose exe this is, or nullptr for another one (Forza Motorsport, an FH2 exe the mods aren't made for).
const GameInfo* game_by_header(uint32_t stamp, uint32_t size);
// The game set up as [title-<id>] in data\azimuth.ini, or nullptr.
const GameInfo* game_by_title(const wchar_t* id);

// <Azimuth>\fh2-mods, or fh2ff-mods in Fast & Furious.
std::filesystem::path mods_dir();
// <Azimuth>\fh2-cars, or fh2ff-cars in Fast & Furious: the car packs (car_packs.cpp).
std::filesystem::path cars_dir();
// <Azimuth>\data\titles\<the game's title>
std::filesystem::path title_dir();

// The running game's offset for FH2's `fh2` (an offset from the game's base, as in fh2game.h): `fh2` itself in FH2,
// its counterpart in Fast & Furious, or 0 when it has none.
uintptr_t game_rva(uintptr_t fh2);
// The running game's address for FH2's offset `fh2`, at the game's `base`: 0 when it has none (or no base), so a
// check of it fails and nothing reads, calls or hooks it.
inline uintptr_t game_at(uintptr_t base, uintptr_t fh2) {
    const uintptr_t r = game_rva(fh2);
    return base && r ? base + r : 0;
}
// Every one of them has a counterpart (all of them, in FH2).
bool game_rvas(std::initializer_list<uintptr_t> fh2);
// The game's code at `actual` is FH2's `fh2_expect` (n bytes, n <= 256, as the platform's checks give it): the same
// bytes in FH2; in Fast & Furious the same instructions, where only the addresses they reach may differ (a
// RIP-relative displacement, a call's or jump's offset, a 64-bit immediate). Struct offsets, registers and constants
// have to be the same. For code only: data (strings, vtable slots) is compared as it is.
bool game_code_like(const void* actual, const void* fh2_expect, std::size_t n);
// FH2's absolute address (0x140000000 + offset) in the running game, as a vtable slot or a pointer holds it; 0 for
// none. Anything outside FH2's image is given back as it is.
uint64_t game_pointer(uint64_t fh2_absolute);
// Text for the player or the log, with FH2's folder names (fh2-mods, fh2-cars, data\titles\1A96545B) the running game's.
std::string game_text(std::string s);

} // namespace fh2platform
