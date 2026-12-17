// The hook test's "ff" phase (platform 2.10.0): in Fast & Furious, a mod's DLL that never asked which game runs was
// made for FH2, so its hooks in the game are refused; one that asked gets through. Built twice: AskMod (FF_ASKS=1)
// asks with api->game() from its fh2mod_init, OldMod doesn't. Once the game's code is ready, each hooks a function of
// it (a different one each) and says whether the hook went in.
#include "fh2mod.h"

#include <windows.h>

#include <string>

#ifndef FF_ASKS
#define FF_ASKS 0
#endif

static const FH2ModApi* g_api;
static FH2Mod* g_mod;

static void detour() {}

FH2MOD_EXPORT int fh2mod_init(const FH2ModApi* api) {
    g_api = api;
    FH2ModInfo info{sizeof info, FF_ASKS ? "AskMod" : "OldMod", "1.0.0", nullptr, FH2MOD_PLATFORM_VERSION, 0};
    g_mod = api->register_mod(&info);
    if (!g_mod) return 1;
#if FF_ASKS
    api->log(g_mod, ("game " + std::to_string(api->game())).c_str());
#endif
    CreateThread(nullptr, 0, [](LPVOID) -> DWORD {
        char* game = static_cast<char*>(g_api->wait_for_code(60000));
        if (!game) {
            g_api->log(g_mod, "no game code");
            return 0;
        }
        void* original = nullptr;
        // FH2's ForzaCar update (AskMod) and destructor (OldMod): FH2's code, as the test maps it
        FH2Hook* h = g_api->hook_function(g_mod, "ff test", game + (FF_ASKS ? 0x2A9400 : 0x289320),
                                          reinterpret_cast<void*>(&detour), &original);
        g_api->log(g_mod, h && g_api->enable_hooks(g_mod, h) == 1 ? "hook went in" : "hook refused");
        return 0;
    }, nullptr, 0, nullptr);
    return 0;
}
