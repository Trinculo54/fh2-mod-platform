// Which game the platform runs for, and the offsets of its sites there (game.hpp).
#include "game.hpp"

#include "platform.hpp"

#include "hde/hde64.h"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <cwchar>

namespace fh2platform {

namespace fs = std::filesystem;

const GameInfo kFH2{GameId::fh2, "Forza Horizon 2", "the 24 Nov 2015 exe", L"1a96545b", L"1A96545B", L"fh2-mods",
                    L"fh2-cars", 0x565501EDu, 0x03A18000u};
const GameInfo kFF{GameId::ff, "Forza Horizon 2 Presents Fast & Furious", "the 27 Jul 2015 exe", L"5a9771a4", L"5A9771A4",
                   L"fh2ff-mods", L"fh2ff-cars", 0x55B62FDEu, 0x03A89000u};

namespace {

std::atomic<const GameInfo*> g_game{&kFH2};

struct Offset {
    uint32_t fh2, ff;
    uint32_t kind;   // 1 code, 2 data
};
constexpr Offset kOffsets[] = {
#include "ff_offsets.inc"
};

constexpr bool sorted_offsets() {
    for (std::size_t i = 1; i < std::size(kOffsets); ++i)
        if (kOffsets[i - 1].fh2 >= kOffsets[i].fh2) return false;
    return true;
}
static_assert(sorted_offsets(), "ff_offsets.inc has to be in order, one line per FH2 offset");

// How far into a run of data (a vtable's slots, a struct) an offset may be and still be found from its start.
constexpr uint32_t kDataReach = 0x400;

} // namespace

const GameInfo& game() { return *g_game.load(std::memory_order_acquire); }

void set_game(const GameInfo& g) { g_game.store(&g, std::memory_order_release); }

const GameInfo* game_by_header(uint32_t stamp, uint32_t size) {
    for (const GameInfo* g : {&kFH2, &kFF})
        if (g->stamp == stamp && g->size == size) return g;
    return nullptr;
}

const GameInfo* game_by_title(const wchar_t* id) {
    for (const GameInfo* g : {&kFH2, &kFF})
        if (id && !_wcsicmp(id, g->title)) return g;
    return nullptr;
}

fs::path mods_dir() { return azimuth_dir() / game().mods; }

fs::path cars_dir() { return azimuth_dir() / game().cars; }

fs::path title_dir() { return azimuth_dir() / L"data" / L"titles" / game().title_dir; }

uintptr_t game_rva(uintptr_t fh2) {
    if (!game_is_ff()) return fh2;
    if (fh2 >= kFH2.size) return 0;
    const auto* end = std::end(kOffsets);
    const auto* it  = std::upper_bound(std::begin(kOffsets), end, static_cast<uint32_t>(fh2),
                                       [](uint32_t v, const Offset& o) { return v < o.fh2; });
    if (it == std::begin(kOffsets)) return 0;
    --it;
    if (it->fh2 == fh2) return it->ff;
    // Into a run of data found from its start: a vtable's slot, a field of a global (not a string's neighbour).
    if (it->kind == 2 && fh2 - it->fh2 < kDataReach) return it->ff + (fh2 - it->fh2);
    return 0;
}

uint64_t game_pointer(uint64_t fh2_absolute) {
    constexpr uint64_t kBase = 0x140000000ull;
    if (fh2_absolute < kBase || fh2_absolute >= kBase + kFH2.size) return fh2_absolute;
    const uintptr_t r = game_rva(static_cast<uintptr_t>(fh2_absolute - kBase));
    return r ? kBase + r : 0;
}

bool game_rvas(std::initializer_list<uintptr_t> fh2) {
    return std::all_of(fh2.begin(), fh2.end(), [](uintptr_t r) { return game_rva(r) != 0; });
}

bool game_code_like(const void* actual, const void* fh2_expect, std::size_t n) {
    if (!actual || !fh2_expect || !n) return false;
    if (!game_is_ff()) return std::memcmp(actual, fh2_expect, n) == 0;
    // Instruction by instruction, each decoded from a copy with room for its longest form after the n bytes.
    uint8_t e[256 + 16]{}, a[256 + 16]{};
    if (n > 256) return false;
    std::memcpy(e, fh2_expect, n);
    std::memcpy(a, actual, n);
    for (std::size_t i = 0; i < n;) {
        hde64s he{}, ha{};
        const unsigned le = hde64_disasm(e + i, &he), la = hde64_disasm(a + i, &ha);
        if (!le || le != la || (he.flags & F_ERROR) || (ha.flags & F_ERROR)) return std::memcmp(e + i, a + i, n - i) == 0;
        const unsigned imm = (he.flags & F_IMM64) ? 8 : (he.flags & F_IMM32) ? 4 : (he.flags & F_IMM16) ? 2 : (he.flags & F_IMM8) ? 1 : 0;
        unsigned mask_at = 0, mask_n = 0;   // the one field that may differ: an address, where the code is the same
        if ((he.flags & F_MODRM) && he.modrm_mod == 0 && he.modrm_rm == 5) {   // [rip+disp32]
            mask_at = le - imm - 4;
            mask_n  = 4;
        } else if (he.flags & F_RELATIVE) {   // call, jmp, jcc: rel8 or rel32
            mask_at = le - imm;
            mask_n  = imm;
        } else if (imm == 8) {   // mov r64, imm64: an absolute address, if anything
            mask_at = le - 8;
            mask_n  = 8;
        }
        for (unsigned k = 0; k < le && i + k < n; ++k)
            if ((k < mask_at || k >= mask_at + mask_n) && e[i + k] != a[i + k]) return false;
        i += le;
    }
    return true;
}

std::string game_text(std::string s) {
    if (!game_is_ff()) return s;
    // fh2-mods (not fh2-mods-dotnet, a mod's own folder), and the title's folder.
    for (std::size_t at = 0; (at = s.find("fh2-mods", at)) != std::string::npos;) {
        if (at + 8 < s.size() && s[at + 8] == '-') {
            at += 8;
            continue;
        }
        s.replace(at, 8, "fh2ff-mods");
        at += 10;
    }
    for (std::size_t at = 0; (at = s.find("fh2-cars", at)) != std::string::npos; at += 10) s.replace(at, 8, "fh2ff-cars");
    for (std::size_t at = 0; (at = s.find("1A96545B", at)) != std::string::npos; at += 8) s.replace(at, 8, "5A9771A4");
    return s;
}

} // namespace fh2platform
