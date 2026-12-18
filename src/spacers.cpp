// Wheel spacers (spacers.hpp), the platform's side: a thread that waits for the game's code, reads the options from
// the database the game reads, and when there are any puts the three hooks in, or says why not.
//
//  - The game's SQLite prepares every statement through sqlite3Prepare (game+0x3CDC0: db, zSql, nBytes, saveSqlFlag,
//    ppStmt, pzTail). Six arguments, not the seven of later SQLite, which has pReprepare before ppStmt: its caller
//    (game+0x3CCB0) puts ppStmt at [rsp+0x20] and pzTail at [rsp+0x28] and nothing after, and the function reads
//    them at [rsp+0xB0] and [rsp+0xB8] under its frame of 0x88. Taken as seven, the tail was whatever the caller's
//    frame had lying next, and writing through it stopped the game (the crash of 2026-12-08).
//    The detour hands the statement that creates a car's parts view on with the car's spacers added
//    (spacer_parts_view), as text of its own that lasts for the call: SQLite keeps a copy of what it needs, and the
//    caller's tail is set to the end of its own statement, never into that text. Should that statement fail, the
//    game's own is prepared instead, so the worst is a shop without spacers.
//  - The car build (game+0x1056210) runs on the game's loading threads, several at once. Both hooks work on the
//    build's own frame and on the model data it is filling, and on g_parts, which is set before the hooks go in and
//    never changed after. They make no game calls.
#include "game.hpp"
#include "spacers.hpp"

#include "platform.hpp"

#include <windows.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

namespace fh2platform {
namespace {

FH2Mod make_owner() {
    FH2Mod m;
    m.name          = "Wheel spacers";
    m.wname         = L"Wheel spacers";
    m.check_updates = false;
    return m;
}
FH2Mod g_owner = make_owner();   // owns the hooks; never registered
const FH2ModApi* g_api = nullptr;
uintptr_t g_base       = 0;
std::vector<SpacerPart> g_parts;   // the options, in PartId order: set before the hooks go in
std::atomic<uint32_t> g_views{0};  // parts views made with spacers this session
std::atomic<uint32_t> g_builds{0}; // car builds a spacer was applied in
constexpr uint32_t kBuildsLogged = 12;

using PrepareFn = int (*)(void* db, const char* sql, int bytes, int save, void** statement, const char** tail);
PrepareFn o_prepare = nullptr;

int d_prepare(void* db, const char* sql, int bytes, int save, void** statement, const char** tail) {
    if (sql && (bytes < 0 || bytes >= 12) && std::strncmp(sql, "CREATE VIEW ", 12) == 0) {
        const std::size_t len = bytes < 0 ? std::strlen(sql) : strnlen(sql, static_cast<std::size_t>(bytes));
        std::string with;
        if (spacer_parts_view(std::string_view{sql, len}, &with)) {
            const char* rest = nullptr;
            const int rc     = o_prepare(db, with.c_str(), -1, save, statement, &rest);
            if (rc == 0) {
                if (tail) *tail = sql + len;   // the whole statement was read
                if (g_views.fetch_add(1) == 0) log_line(g_owner.name, "a car's parts list was made with the spacers' rows for the first time this session");
                return rc;
            }
            static std::atomic<bool> said{false};
            if (!said.exchange(true))
                log_line(g_owner.name, "the game's SQLite refused a car's parts list with the spacers' rows (error " + std::to_string(rc) +
                                           "), so the game's own list is used: no spacers in the shop");
        }
    }
    return o_prepare(db, sql, bytes, save, statement, tail);
}

// With the build's copy of the parts made: a spacer isn't a restrictor plate or a motor part, so the game mustn't
// load it as one.
void on_slots(FH2Context* ctx, void*) { spacer_empty_slots(reinterpret_cast<int32_t*>(ctx->rbp + kBuildCopy), g_parts); }

// With both track widths stored in the model data (rdi).
void on_track(FH2Context* ctx, void*) {
    const void* args = *reinterpret_cast<void**>(ctx->rbp + kBuildArgs);
    uint8_t a[kArgsSize];
    if (!args || !safe_copy(a, args, sizeof a)) return;
    const SpacerTrack t = spacer_track(a, g_parts);
    if (t.front == 0 && t.rear == 0) return;
    auto* const front = reinterpret_cast<float*>(ctx->rdi + kModelFrontTrack);
    auto* const rear  = reinterpret_cast<float*>(ctx->rdi + kModelRearTrack);
    const float f0 = *front, r0 = *rear;
    *front += t.front;
    *rear += t.rear;
    if (g_builds.fetch_add(1) < kBuildsLogged) {
        char b[200];
        std::snprintf(b, sizeof b, "car %ld: front track %.3f m -> %.3f m, rear track %.3f m -> %.3f m", static_cast<long>(t.car),
                      static_cast<double>(f0), static_cast<double>(*front), static_cast<double>(r0), static_cast<double>(*rear));
        log_line(g_owner.name, b);
    }
}

// Every check as the exe on disk has it; the first that doesn't match is logged.
bool code_as_expected() {
    for (std::size_t i = 0; i < kSpacerCodeCheckCount; ++i) {
        const SpacerCodeCheck& c = kSpacerCodeChecks[i];
        uint8_t want[256];
        const std::size_t n = spacer_parse_hex(c.hex, want, sizeof want);
        if (!n || !disk_bytes_equal(reinterpret_cast<const void*>(game_at(g_base, c.rva)), want, n)) {
            char b[256];
            std::snprintf(b, sizeof b, "off: game+0x%X (%s) doesn't match the exe on disk", static_cast<unsigned>(c.rva), c.what);
            log_line(g_owner.name, b);
            return false;
        }
    }
    return true;
}

void start_thread() {
    void* base = g_api->wait_for_code(0xFFFFFFFFu);
    if (!base) return;   // another game, or no game: the platform has said so
    g_base  = reinterpret_cast<uintptr_t>(base);
    g_parts = spacer_parts_read();
    if (g_parts.empty()) return;   // no car has any: nothing is hooked, and nothing said
    std::set<int32_t> cars;
    for (const SpacerPart& p : g_parts) cars.insert(p.car);
    if (!disk_image_readable()) {
        log_line(g_owner.name, "off: the game exe couldn't be read from the game folder, so the code the spacers need can't be checked");
        return;
    }
    // In Fast & Furious, at its own offsets for FH2's (game.hpp), when it has them all.
    if (!game_rvas({kRvaPrepare, kRvaBuildSlots, kRvaBuildTrack})) {
        log_line(g_owner.name, std::string("off: the code the spacers need has no counterpart in ") + game().name);
        return;
    }
    if (!code_as_expected()) return;
    FH2Hook* h[3] = {
        g_api->hook_function(&g_owner, "sqlite3Prepare (wheel spacers in a car's parts list)", reinterpret_cast<void*>(game_at(g_base, kRvaPrepare)),
                             reinterpret_cast<void*>(&d_prepare), reinterpret_cast<void**>(&o_prepare)),
        g_api->hook_instruction(&g_owner, "the car build: its copy of the parts (wheel spacers)",
                                reinterpret_cast<void*>(game_at(g_base, kRvaBuildSlots)), &on_slots, nullptr),
        g_api->hook_instruction(&g_owner, "the car build: the track widths (wheel spacers)",
                                reinterpret_cast<void*>(game_at(g_base, kRvaBuildTrack)), &on_track, nullptr),
    };
    // The build's two first: a spacer fitted from the shop needs them, so the shop's list comes last.
    bool all = h[0] && h[1] && h[2] && o_prepare;
    for (const int i : {1, 2, 0})
        if (all) all = g_api->enable_hooks(&g_owner, h[i]) != 0;
    if (!all) {
        for (const int i : {0, 2, 1})
            if (h[i]) g_api->disable_hooks(&g_owner, h[i]);
        log_line(g_owner.name, "off: the code the spacers need couldn't be hooked (see the lines above)");
        return;
    }
    log_line(g_owner.name, "on: " + std::to_string(cars.size()) + " car(s) have wheel spacers as parts under Tires & Rims (Front Track "
                               "Width, Rear Track Width), from car packs");
}

} // namespace

void spacers_start(const FH2ModApi* api) {
    static std::once_flag once;
    if (!api) return;
    std::call_once(once, [api] {
        g_api = api;
        std::thread(start_thread).detach();
    });
}

} // namespace fh2platform
