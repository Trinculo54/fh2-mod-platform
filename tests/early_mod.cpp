// A mod for the platform test's "full" phase (API 14): started first (FH2MOD_START_FIRST), though its name sorts
// after every other mod's, and its at_code_ready call crashes, which the platform has to survive with the other
// mods' calls (TestMod's) still made after it.
#include "fh2mod.h"

FH2MOD_START_FIRST

static const FH2ModApi* g_api;
static FH2Mod* g_mod;

FH2MOD_EXPORT int fh2mod_init(const FH2ModApi* api) {
    g_api = api;
    FH2ModInfo info{sizeof info, "ZzEarlyMod", "1.0.0", nullptr, FH2MOD_PLATFORM_VERSION, 0};
    g_mod = api->register_mod(&info);
    if (!g_mod) return 1;
    api->log(g_mod, "started");
    api->at_code_ready(g_mod, [](void*, void*) {
        volatile int* nowhere = nullptr;
        *nowhere = 1;
    }, nullptr);
    return 0;
}
