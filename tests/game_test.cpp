// Which game, and FH2's offsets in it (src/game.cpp), with no game: run game_test.exe.
#include "game.hpp"

#include <cstdio>
#include <cstring>
#include <filesystem>

namespace fh2platform {
std::filesystem::path azimuth_dir() { return L"C:\\Azimuth"; }   // platform.cpp's
} // namespace fh2platform

using namespace fh2platform;

static int g_failed = 0;
#define CHECK(x)                                                     \
    do {                                                             \
        if (!(x)) {                                                  \
            std::printf("FAILED line %d: %s\n", __LINE__, #x);       \
            ++g_failed;                                              \
        }                                                            \
    } while (0)

int main() {
    // FH2 until told: offsets as they are, folders as before
    CHECK(!game_is_ff());
    CHECK(game_rva(0x22814A) == 0x22814A);
    CHECK(mods_dir() == std::filesystem::path(L"C:\\Azimuth\\fh2-mods"));
    CHECK(game_text("fh2-mods\\platform.log") == "fh2-mods\\platform.log");
    CHECK(game_by_header(0x565501EDu, 0x03A18000u) == &kFH2);
    CHECK(game_by_header(0x55B62FDEu, 0x03A89000u) == &kFF);
    CHECK(game_by_header(0x565501EDu, 0x03A89000u) == nullptr);
    CHECK(game_by_title(L"5A9771A4") == &kFF && game_by_title(L"1a96545b") == &kFH2 && !game_by_title(L"64f9397e"));
    const uint8_t same[] = {0x48, 0x8B, 0x05, 1, 2, 3, 4};
    const uint8_t moved[] = {0x48, 0x8B, 0x05, 9, 9, 9, 9};
    CHECK(game_code_like(same, same, sizeof same));
    CHECK(!game_code_like(moved, same, sizeof same));   // FH2: byte for byte

    set_game(kFF);
    CHECK(game_is_ff());
    CHECK(mods_dir() == std::filesystem::path(L"C:\\Azimuth\\fh2ff-mods"));
    CHECK(title_dir() == std::filesystem::path(L"C:\\Azimuth\\data\\titles\\5A9771A4"));
    CHECK(cars_dir() == std::filesystem::path(L"C:\\Azimuth\\fh2ff-cars"));
    CHECK(game_text("packs go in fh2-cars") == "packs go in fh2ff-cars");
    CHECK(game_text("in fh2-mods\\platform-logs, not fh2-mods-dotnet; data\\titles\\1A96545B") ==
          "in fh2ff-mods\\platform-logs, not fh2-mods-dotnet; data\\titles\\5A9771A4");
    // code: found exactly; data: a vtable's slot from its start; nothing for what isn't in the table
    CHECK(game_rva(0x2E6EF28) == 0x2EB7208);          // CFileSys's +0x210 (rtti slot)
    CHECK(game_rva(0x2EAB910 + 8) == 0x2EF3C30 + 8);  // into a vtable found from its start
    CHECK(game_rva(0x11F49B0) == 0x121A7A0);          // a function
    CHECK(game_rva(0x11F49B0 + 1) == 0);              // not an instruction the table has
    CHECK(game_rva(0x1E0A350 + 4) == 0);              // not into a string
    CHECK(game_rva(0x5000000) == 0);                  // outside FH2's image
    CHECK(game_at(0x140000000, 0x11F49B0) == 0x140000000 + 0x121A7A0);
    CHECK(game_at(0x140000000, 0x11F49B0 + 1) == 0 && game_at(0, 0x11F49B0) == 0);
    CHECK(game_pointer(0x140000000ull + 0x11F49B0) == 0x140000000ull + 0x121A7A0);
    CHECK(game_pointer(0x7FF000001000ull) == 0x7FF000001000ull);   // not in the image: as it is
    // code alike: a RIP-relative displacement, a call's offset may differ; registers, struct offsets, constants may not
    CHECK(game_code_like(moved, same, sizeof same));                                   // mov rax, [rip+d]
    const uint8_t call_a[] = {0xE8, 1, 2, 3, 4, 0x48, 0x8B, 0x41, 0x30};
    const uint8_t call_b[] = {0xE8, 7, 7, 7, 7, 0x48, 0x8B, 0x41, 0x30};
    CHECK(game_code_like(call_b, call_a, sizeof call_a));
    const uint8_t field_a[] = {0xC6, 0x81, 0xA8, 0x00, 0x00, 0x00, 0x01};   // mov byte [rcx+0xA8], 1
    const uint8_t field_b[] = {0xC6, 0x81, 0xB0, 0x00, 0x00, 0x00, 0x01};   // another field
    CHECK(!game_code_like(field_b, field_a, sizeof field_a));
    const uint8_t cmp_a[] = {0x83, 0xF8, 0x53};   // cmp eax, 0x53
    const uint8_t cmp_b[] = {0x83, 0xF8, 0x56};
    CHECK(!game_code_like(cmp_b, cmp_a, sizeof cmp_a));
    const uint8_t reg_b[] = {0x48, 0x8B, 0x0D, 1, 2, 3, 4};   // mov rcx, [rip+d]: another register
    CHECK(!game_code_like(reg_b, same, sizeof same));
    const uint8_t part_a[] = {0x48, 0x8D, 0x15, 1, 2};   // a check that ends inside an instruction
    const uint8_t part_b[] = {0x48, 0x8D, 0x15, 5, 6};
    CHECK(game_code_like(part_b, part_a, sizeof part_a));

    std::printf(g_failed ? "%d FAILED\n" : "ALL PASSED\n", g_failed);
    return g_failed ? 1 : 0;
}
