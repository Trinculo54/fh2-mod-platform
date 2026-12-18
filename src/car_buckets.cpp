// The Modded bucket's filter (car_buckets.hpp), the platform's side: a thread that waits for the game's code, then
// hooks the four sites that format the bucket filter, the filter entries' check and the filter's test of a car, or says
// why not.
//
// The hook only goes in when the database the game reads has PlatformCarBuckets, since the filter it gives asks it.
// With Extra Options, the packs can still be lost after that (car_packs_lost): the game then reads the database
// without them, and the hook leaves the game's own filter.
#include "game.hpp"
#include "car_buckets.hpp"

#include "platform.hpp"

#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <iterator>
#include <mutex>
#include <string>
#include <thread>

namespace fh2platform {
namespace {

FH2Mod make_owner() {
    FH2Mod m;
    m.name          = "Modded cars";
    m.wname         = L"Modded cars";
    m.check_updates = false;
    return m;
}
FH2Mod g_owner = make_owner();   // owns the hooks; never registered
const FH2ModApi* g_api = nullptr;
// The game's "CarBucket", its has-column function and the row type its check skips, in the running game (game_at)
const char* g_bucket_column = nullptr;
bool (*g_has_column)(void*, const char*) = nullptr;
const void* g_row_skip = nullptr;

// On the game's UI thread, before "lea rcx, [rsp+0x30]": rdx holds the filter's text.
void on_filter(FH2Context* ctx, void*) {
    if (!eo_packs_lost()) ctx->rdx = reinterpret_cast<uint64_t>(kBucketFilter);
}

// Before the filter's check of one entry against the page's list (kBucketShownSite), once the entry is marked hidden: for
// Modded, shown when a car of its is in the list, read as the game's check reads them (car_buckets.hpp). The game's
// check then finds no car with Modded as its CarBucket, and leaves it as it is.
void on_shown(FH2Context* ctx, void*) {
    if (eo_packs_lost()) return;
    auto* entry = reinterpret_cast<uint8_t*>(ctx->rsi);   // the entry + 0x10: its column's name, then its value
    if (*reinterpret_cast<const char* const*>(entry) != g_bucket_column) return;
    const auto all = modded_cars();
    const auto it  = std::find_if(all.begin(), all.end(), [&](const ModdedCars& b) { return b.bucket == *reinterpret_cast<const int32_t*>(entry + 8); });
    if (it == all.end()) return;
    const ModdedCars& m = *it;
    auto* page = *reinterpret_cast<uint8_t**>(ctx->r15);
    auto* list = page ? *reinterpret_cast<uint8_t**>(page + 0x428) : nullptr;
    if (!list) return;
    const auto has_column = g_has_column;
    const char* column    = has_column(list, "CarId") ? "CarId" : has_column(list, "Id") ? "Id" : nullptr;
    if (!column) return;
    auto* counter = list + 0x30;
    const int n   = reinterpret_cast<int (*)(void*)>((*reinterpret_cast<void***>(counter))[0x48 / 8])(counter);
    const void* skip = g_row_skip;
    for (int i = 0; i < n; ++i) {
        // as the game's check, read again for each row
        auto* rows = *reinterpret_cast<void***>(*reinterpret_cast<uint8_t**>(*reinterpret_cast<uint8_t**>(list + 0x50) + 0x28) + 0x28);
        void* row  = rows[i];
        if (!row) continue;
        void** vt = *reinterpret_cast<void***>(row);
        if (reinterpret_cast<bool (*)(void*, const void*)>(vt[0x30 / 8])(row, skip)) continue;
        const int car = reinterpret_cast<int (*)(void*, const char*)>(vt[0x38 / 8])(row, column);
        if (std::binary_search(m.cars.begin(), m.cars.end(), car)) {
            entry[-4] = 0;                                              // shown
            **reinterpret_cast<uint8_t**>(ctx->r15 + 8) = 1;            // the filter has an entry to show
            return;
        }
    }
}

// In the filter's test of a car (kBucketMatchSite), once it has read the car's value in a picked column: when that column
// is CarBucket, a category of the platform's is picked (Modded, a game's) and the car is one of its, the value becomes that
// category's Id, which the search then finds.
void on_match(FH2Context* ctx, void*) {
    if (eo_packs_lost()) return;
    const auto* node = reinterpret_cast<const uint8_t*>(ctx->rbx);
    if (*reinterpret_cast<const char* const*>(node + 0x20) != g_bucket_column) return;
    const auto* first = *reinterpret_cast<const int32_t* const*>(node + 0x28);
    const auto* last  = *reinterpret_cast<const int32_t* const*>(node + 0x30);
    if (first == last) return;
    const auto all = modded_cars();
    int car        = kRowNoValue;   // read once a picked category is the platform's
    for (const ModdedCars& m : all) {
        if (std::find(first, last, m.bucket) == last) continue;
        if (car == kRowNoValue) {
            void* row      = reinterpret_cast<void*>(ctx->rsi);
            const auto get = reinterpret_cast<int (*)(void*, const char*)>((*reinterpret_cast<void***>(row))[0x38 / 8]);
            car            = get(row, "CarId");   // a garage's row, else a Data_Car row (the Autoshow's): its Id
            if (car == kRowNoValue) car = get(row, "Id");
        }
        if (std::binary_search(m.cars.begin(), m.cars.end(), car)) {
            ctx->rax = static_cast<uint32_t>(m.bucket);
            return;
        }
    }
}

void start_thread() {
    void* base = g_api->wait_for_code(0xFFFFFFFFu);
    if (!base) return;   // another game, or no game: the platform has said so
    if (!modded_bucket()) return;   // no pack car this session: nothing to say
    if (!disk_image_readable()) {
        log_line(g_owner.name, "off: the game exe couldn't be read from the game folder, so the bucket filter's code can't be "
                               "checked; the packs' cars are in their own categories only");
        return;
    }
    const auto at = reinterpret_cast<uintptr_t>(base);
    // In Fast & Furious, at its own offsets for FH2's (game.hpp), when it has them all.
    {
        bool mapped = game_rvas({kRvaCarBucketColumn, kRvaHasColumn, kRvaRowSkipType, kBucketShownSite, kBucketMatchSite});
        for (const uint32_t s : kBucketFilterSites) mapped = mapped && game_rvas({s + kBucketFilterHookOffset});
        for (std::size_t i = 0; i < kBucketCodeCheckCount; ++i) mapped = mapped && game_rvas({kBucketCodeChecks[i].rva});
        if (!mapped) {
            log_line(g_owner.name, std::string("off: the bucket filter's code has no counterpart in ") + game().name +
                                       "; the packs' cars are in their own categories only");
            return;
        }
    }
    g_bucket_column = reinterpret_cast<const char*>(game_at(at, kRvaCarBucketColumn));
    g_has_column    = reinterpret_cast<bool (*)(void*, const char*)>(game_at(at, kRvaHasColumn));
    g_row_skip      = reinterpret_cast<const void*>(game_at(at, kRvaRowSkipType));
    for (std::size_t i = 0; i < kBucketCodeCheckCount; ++i) {
        const GuardCodeCheck& c = kBucketCodeChecks[i];
        uint8_t want[256];
        const std::size_t n = guard_parse_hex(c.hex, want, sizeof want);
        if (!n || !disk_bytes_equal(reinterpret_cast<const void*>(game_at(at, c.rva)), want, n)) {
            char b[256];
            std::snprintf(b, sizeof b, "off: game+0x%X (%s) doesn't match the exe on disk; the packs' cars are in their own "
                                       "categories only", static_cast<unsigned>(c.rva), c.what);
            log_line(g_owner.name, b);
            return;
        }
    }
    FH2Hook* h[std::size(kBucketFilterSites) + 2] = {};
    bool all = true;
    for (std::size_t i = 0; i < std::size(kBucketFilterSites) && all; ++i) {
        h[i] = g_api->hook_instruction(&g_owner, "the Autoshow's and garages' bucket filter (Modded)",
                                       reinterpret_cast<void*>(game_at(at, kBucketFilterSites[i] + kBucketFilterHookOffset)), &on_filter, nullptr);
        all  = h[i] && g_api->enable_hooks(&g_owner, h[i]);
    }
    if (all) {
        FH2Hook*& shown = h[std::size(kBucketFilterSites)];
        shown = g_api->hook_instruction(&g_owner, "the category filter's entries (Modded shown)",
                                        reinterpret_cast<void*>(game_at(at, kBucketShownSite)), &on_shown, nullptr);
        all   = shown && g_api->enable_hooks(&g_owner, shown);
    }
    if (all) {
        FH2Hook*& match = h[std::size(kBucketFilterSites) + 1];
        match = g_api->hook_instruction(&g_owner, "the category filter's test of a car (Modded matches)",
                                        reinterpret_cast<void*>(game_at(at, kBucketMatchSite)), &on_match, nullptr);
        all   = match && g_api->enable_hooks(&g_owner, match);
    }
    if (!all) {
        for (FH2Hook* x : h)
            if (x) g_api->disable_hooks(&g_owner, x);
        log_line(g_owner.name, "off: the bucket filter couldn't be hooked (see the lines above); the packs' cars are in their own "
                               "categories only");
        return;
    }
    log_line(g_owner.name, "on: the Autoshow's and garages' category filter has Modded, with every car pack car in it" +
                               std::string(modded_cars().size() > 1 ? ", and each car's game" : ""));
}

} // namespace

void car_buckets_start(const FH2ModApi* api) {
    static std::once_flag once;
    if (!api) return;
    std::call_once(once, [api] {
        g_api = api;
        std::thread(start_thread).detach();
    });
}

} // namespace fh2platform
