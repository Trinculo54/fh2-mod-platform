// The title gate test's mod (tests/title_gate_test.cpp): leaves a file when its DLL is loaded and another when its
// fh2mod_init is done, which takes 300 ms so the test can tell a game that was held from one that wasn't
// (GATEMOD_INIT_MS another time: the hook test's eo-packs-slow phase makes the platform's first write late with it).
// Loaded from fh2ff-mods (Fast & Furious's mods), its files are named ff-gate-*.txt instead.
#include "fh2mod.h"

//
// GATEMOD_UPDATE=1 (the test's "update" case): it also registers GateUpdate, a mod whose update check finds a newer
// release in its cache while this fh2mod_init is still running, and it holds every look into the game's StringTables
// folder from a thread other than the loader's for 3 seconds, as a mod's file hook can until the game's code is
// ready. A table written from the update check's thread would be held there, and the start with it.
#include <windows.h>
#include <winternl.h>

#include <cstdlib>
#include <cstring>
#include <string_view>

static DWORD g_loader = 0;
using OpenFn = NTSTATUS(NTAPI*)(HANDLE*, ACCESS_MASK, OBJECT_ATTRIBUTES*, IO_STATUS_BLOCK*, ULONG, ULONG);
static OpenFn o_open = nullptr;
static NTSTATUS NTAPI d_open(HANDLE* h, ACCESS_MASK access, OBJECT_ATTRIBUTES* oa, IO_STATUS_BLOCK* io, ULONG share, ULONG options) {
    if (GetCurrentThreadId() != g_loader && oa && oa->ObjectName && oa->ObjectName->Buffer &&
        std::wstring_view(oa->ObjectName->Buffer, oa->ObjectName->Length / sizeof(wchar_t)).find(L"\\media\\Stripped\\StringTables") !=
            std::wstring_view::npos)
        Sleep(3000);
    return o_open(h, access, oa, io, share, options);
}
static const char* g_prefix = "";

static void marker(const char* name) {
    char file[64];
    lstrcpyA(file, g_prefix);
    lstrcatA(file, name);
    HANDLE f = CreateFileA(file, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    DWORD n = 0;
    WriteFile(f, "ran", 3, &n, nullptr);
    CloseHandle(f);
}

BOOL WINAPI DllMain(HINSTANCE self, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        char path[MAX_PATH] = "";
        GetModuleFileNameA(self, path, MAX_PATH);
        CharLowerA(path);
        if (strstr(path, "\\fh2ff-mods\\")) g_prefix = "ff-";
        marker("gate-dllmain.txt");
    }
    return TRUE;
}

FH2MOD_EXPORT int fh2mod_init(const FH2ModApi* api) {
    FH2ModInfo info{};
    info.size    = sizeof info;
    info.name    = "GateMod";
    info.version = "1.0.0";
    FH2Mod* mod  = api->register_mod(&info);
    char update[4];
    if (mod && GetEnvironmentVariableA("GATEMOD_UPDATE", update, sizeof update)) {
        g_loader = GetCurrentThreadId();
        void* open = reinterpret_cast<void*>(GetProcAddress(GetModuleHandleA("ntdll.dll"), "NtOpenFile"));
        if (!api->hook_function(mod, "NtOpenFile (the update case's hold)", open, reinterpret_cast<void*>(&d_open),
                                reinterpret_cast<void**>(&o_open)) ||
            !api->enable_hooks(mod, nullptr))
            api->log(mod, "the update case's hold couldn't be hooked");
        FH2ModInfo late{};   // registered once the hold is in, as its update check starts with it
        late.size          = sizeof late;
        late.name          = "GateUpdate";
        late.version       = "1.0.0";
        late.github_repo   = "example/gate-update";
        late.check_updates = 1;
        api->register_mod(&late);
    }
    char ms[16] = "300";
    GetEnvironmentVariableA("GATEMOD_INIT_MS", ms, sizeof ms);
    Sleep(static_cast<DWORD>(atoi(ms)));
    marker("gate-init.txt");
    if (mod) api->log(mod, "started");
    return 0;
}
