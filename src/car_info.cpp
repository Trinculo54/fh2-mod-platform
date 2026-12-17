// car_info and player_car_id (API 13), the platform's side: the table of every car the game's database has, kept by
// apply_database (database.cpp) from the database the game reads; and the player's car, noted by an instruction hook
// in ForzaCar's per-frame update.
//
// The hook (game+0x2A9436, in ForzaCar's vtable slot 0x80, game+0x2A9400, which only ForzaCar's vtable names): rbx is
// the car being updated, every car every frame. The local player's car is the one whose kind is 0 (car+0x4D08, as the
// game's own accessor game+0xF62280 reads it); its Id is its CarInit's model, car+0x118 (the car's CarInit at +0x110,
// its model at +8), which the game hands its car loading as the car's model (game+0xF687AD). The Dummy mod read the
// same field in game on 13 Dec 2026 ("your car is model 3045", a pack car). The hook only reads.
#include "game.hpp"
#include "car_info.hpp"

#include "platform.hpp"

#include <windows.h>

#include <atomic>
#include <cstdio>
#include <memory>
#include <mutex>
#include <shared_mutex>
#include <string>
#include <thread>
#include <unordered_map>

namespace fh2platform {
namespace {

FH2Mod make_owner() {
    FH2Mod m;
    m.name          = "Car info";
    m.wname         = L"Car info";
    m.check_updates = false;
    return m;
}
FH2Mod g_owner = make_owner();   // owns the hook; never registered
const FH2ModApi* g_api = nullptr;

using Table = std::unordered_map<int32_t, CarInfoRow>;
std::shared_mutex g_mu;
std::shared_ptr<const Table> g_table;   // null until the database the game reads has been read

constexpr uintptr_t kRvaUpdateAt     = 0x2A9436;   // cmp qword [rbx+0x4F80], 0: rbx = the car
constexpr uintptr_t kRvaVtable       = 0x2C5CB80;  // ForzaCar's vtable
constexpr uintptr_t kRvaVtableUpdate = 0x2C5CC00;  // its slot 0x80: game+0x2A9400
constexpr uintptr_t kRvaKind         = 0xF62280;   // int ForzaCar::kind(): mov eax, [rcx+0x4D08]; ret
constexpr uintptr_t kRvaModelUse     = 0xF687AD;   // mov r8d, [rsi+0x118]: the car's model to its loading
constexpr std::size_t kKind          = 0x4D08;
constexpr std::size_t kModel         = 0x118;

uintptr_t g_vtable = 0;                 // game + kRvaVtable, once the code checks passed
std::atomic<int32_t> g_player{0};

// Every car's update, on the game's simulation thread: note the local player's car's Id.
void on_update(FH2Context* ctx, void*) {
    const auto* car = reinterpret_cast<const uint8_t*>(ctx->rbx);
    if (!car || *reinterpret_cast<const uintptr_t*>(car) != g_vtable) return;
    if (*reinterpret_cast<const int32_t*>(car + kKind) != 0) return;
    const int32_t id = *reinterpret_cast<const int32_t*>(car + kModel);
    if (id > 0 && g_player.load(std::memory_order_relaxed) != id) g_player.store(id, std::memory_order_relaxed);
}

void start_thread() {
    void* base = g_api->wait_for_code(0xFFFFFFFFu);
    if (!base) return;   // another game, or no game: the platform has said so
    const char* const off = "player_car_id answers 0 this session";
    if (!disk_image_readable()) {
        log_line(g_owner.name, std::string("the game exe couldn't be read from the game folder, so the player's car's code can't be "
                                           "checked; ") + off);
        return;
    }
    const auto at = reinterpret_cast<uintptr_t>(base);
    // In Fast & Furious, at its own offsets for FH2's (game.hpp), when it has them all.
    if (!game_rvas({kRvaUpdateAt, kRvaVtable, kRvaVtableUpdate, kRvaKind, kRvaModelUse})) {
        log_line(g_owner.name, std::string("the player's car's code has no counterpart in ") + game().name + "; " + off);
        return;
    }
    const uint64_t update_fn = game_pointer(0x140000000ull + 0x2A9400);   // the slot's value, as the running game has it
    struct Check {
        uintptr_t rva;
        const char* what;
        const void* bytes;
        std::size_t n;
        bool data;   // a vtable slot: compared as it is (disk_data_equal), not as code
    };
    static const uint8_t site[]  = {0x48, 0x83, 0xBB, 0x80, 0x4F, 0x00, 0x00, 0x00};
    static const uint8_t kind[]  = {0x8B, 0x81, 0x08, 0x4D, 0x00, 0x00, 0xC3};
    static const uint8_t model[] = {0x44, 0x8B, 0x86, 0x18, 0x01, 0x00, 0x00};
    const Check checks[] = {
        {kRvaUpdateAt, "ForzaCar's update, where rbx is the car", site, sizeof site, false},
        {kRvaVtableUpdate, "ForzaCar's vtable slot 0x80", &update_fn, sizeof update_fn, true},
        {kRvaKind, "ForzaCar's kind (car+0x4D08)", kind, sizeof kind, false},
        {kRvaModelUse, "the car's model handed to its loading (car+0x118)", model, sizeof model, false},
    };
    for (const Check& c : checks)
        if (!(c.data ? disk_data_equal : disk_bytes_equal)(reinterpret_cast<const void*>(game_at(at, c.rva)), c.bytes, c.n)) {
            char b[256];
            std::snprintf(b, sizeof b, "game+0x%X (%s) doesn't match the exe on disk; ", static_cast<unsigned>(c.rva), c.what);
            log_line(g_owner.name, b + std::string(off));
            return;
        }
    g_vtable = game_at(at, kRvaVtable);
    FH2Hook* h = g_api->hook_instruction(&g_owner, "ForzaCar's update (the player's car, for player_car_id)",
                                         reinterpret_cast<void*>(game_at(at, kRvaUpdateAt)), &on_update, nullptr);
    if (!h || !g_api->enable_hooks(&g_owner, h)) {
        if (h) g_api->disable_hooks(&g_owner, h);
        log_line(g_owner.name, std::string("the player's car's hook couldn't go in (see the line above); ") + off);
        return;
    }
    log_line(g_owner.name, "on: player_car_id follows the car the player drives");
}

std::shared_ptr<const Table> table() {
    std::shared_lock lk{g_mu};
    return g_table;
}

int api_car_info(int32_t car_id, FH2CarInfo* info) { return car_info(car_id, info); }
int32_t api_player_car_id() { return player_car_id(); }

} // namespace

void set_car_info_rows(std::vector<CarInfoRow> rows) {
    auto t = std::make_shared<Table>();
    t->reserve(rows.size());
    for (auto& r : rows) {
        const int32_t id = r.id;
        (*t)[id]         = std::move(r);
    }
    std::unique_lock lk{g_mu};
    g_table = std::move(t);
}

int car_info(int32_t car_id, FH2CarInfo* info) {
    const auto t = table();
    const CarInfoRow* row = nullptr;
    if (t)
        if (const auto it = t->find(car_id); it != t->end()) row = &it->second;
    return fill_car_info(row, t != nullptr, car_id, info);
}

int32_t player_car_id() { return g_player.load(std::memory_order_relaxed); }

void car_info_start(const FH2ModApi* api) {
    static std::once_flag once;
    if (!api) return;
    std::call_once(once, [api] {
        g_api = api;
        std::thread(start_thread).detach();
    });
}

void fill_car_info_api(FH2ModApi& api) {
    api.car_info      = api_car_info;
    api.player_car_id = api_player_car_id;
}

} // namespace fh2platform
