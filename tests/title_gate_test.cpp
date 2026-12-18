// The title gate (src/titles.cpp), run by tests/run_title_gate_test.sh as azimuth.exe in a folder with
// d3dcompiler_47.dll and fh2-mods\GateMod.dll. It plays Azimuth: sets up data\azimuth.ini, loads the platform,
// then maps a game's header at 0x140000000 and makes it executable through its own VirtualProtect import, as
// Azimuth does with a game's code.
//   title_gate_test other   FH2 and FH3 set up, FH3 picked: the mod's DLL is never loaded
//   title_gate_test fh2     FH2 and FH3 set up, FH2 picked: the mod loads then, and VirtualProtect returns only once
//                           its fh2mod_init has
//   title_gate_test update  as fh2, with a mod that has a newer release in its update check's cache and looks into
//                           the game's string tables held off the loader's thread (GATEMOD_UPDATE): the notice is
//                           written, and Azimuth isn't held for those looks
//   title_gate_test alone   only FH2 set up: the mod loads as Azimuth starts, with no game mapped
//   title_gate_test told --skip-launcher   FH2 and FH3 set up, Azimuth told to start FH2: as alone
//   title_gate_test ff      FH2 and Fast & Furious set up, Fast & Furious picked: the copy of the mod in fh2ff-mods
//                           loads (held as in fh2), the one in fh2-mods never does, and the log moves to fh2ff-mods
// The mod is in both fh2-mods and fh2ff-mods; the second copy's files are ff-gate-*.txt. Until the pick, the log is
// fh2-mods\platform.log, as it was before games had mods folders of their own.
#include <windows.h>

#include <cstdio>
#include <cstring>
#include <ctime>
#include <fstream>
#include <iterator>
#include <string>

namespace {

constexpr DWORD kFh2Stamp = 0x565501ED, kFh2Size = 0x3A18000;
constexpr DWORD kFh3Stamp = 0x5B16ECCA, kFh3Size = 0x5495000;
constexpr DWORD kFfStamp = 0x55B62FDE, kFfSize = 0x3A89000;

bool exists(const char* name) { return GetFileAttributesA(name) != INVALID_FILE_ATTRIBUTES; }

std::string platform_log(const char* folder = "fh2-mods") {
    std::ifstream f(std::string(folder) + "\\platform.log", std::ios::binary);
    return {std::istreambuf_iterator<char>(f), {}};
}

bool wait_for(bool (*done)(), unsigned ms = 5000) {
    for (unsigned i = 0; i < ms / 10; ++i) {
        if (done()) return true;
        Sleep(10);
    }
    return done();
}

void game_header(unsigned char* page, DWORD stamp, DWORD size) {
    auto* dos     = reinterpret_cast<IMAGE_DOS_HEADER*>(page);
    dos->e_magic  = IMAGE_DOS_SIGNATURE;
    dos->e_lfanew = 0x80;
    auto* nt      = reinterpret_cast<IMAGE_NT_HEADERS64*>(page + 0x80);
    nt->Signature = IMAGE_NT_SIGNATURE;
    nt->FileHeader.Machine         = IMAGE_FILE_MACHINE_AMD64;
    nt->FileHeader.TimeDateStamp   = stamp;
    nt->OptionalHeader.Magic       = IMAGE_NT_OPTIONAL_HDR64_MAGIC;
    nt->OptionalHeader.SizeOfImage = size;
}

void write_exe(const char* folder, DWORD stamp, DWORD size) {
    CreateDirectoryA(folder, nullptr);
    const std::string mount = std::string(folder) + "\\Mount";
    CreateDirectoryA(mount.c_str(), nullptr);
    unsigned char page[0x1000]{};
    game_header(page, stamp, size);
    std::ofstream(mount + "\\forza_durango_release_final.exe", std::ios::binary)
        .write(reinterpret_cast<const char*>(page), sizeof page);
}

[[noreturn]] void finish(const char* which, int failed_at, const char* what) {
    if (failed_at) std::printf("FAIL %s: step %d\n---- platform.log\n%s----\n", which, failed_at, platform_log().c_str());
    else std::printf("ok %s: %s\n", which, what);
    std::fflush(stdout);
    TerminateProcess(GetCurrentProcess(), failed_at);
    for (;;) Sleep(1000);
}

} // namespace

int main(int argc, char** argv) {
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    const std::string which = argc > 1 ? argv[1] : "";
    const bool shared = which != "alone", ff = which == "ff";
    CreateDirectoryA("data", nullptr);
    write_exe("FH2", kFh2Stamp, kFh2Size);
    write_exe("FH3", kFh3Stamp, kFh3Size);
    write_exe("FF", kFfStamp, kFfSize);
    std::ofstream("data\\azimuth.ini")
        << "[launcher]\ngame=1a96545b\n[title-1a96545b]\nfolder=FH2\nname=Forza Horizon 2\n"
        << (ff       ? "[title-5a9771a4]\nfolder=FF\nname=Forza Horizon 2 Presents Fast & Furious\n"
            : shared ? "[title-4ce1dfab]\nfolder=FH3\nname=Forza Horizon 3\n"
                     : "");
    const bool update = which == "update";
    if (update) {
        // a game folder with string tables to write (none here: Main.str is written for no language, which is enough),
        // and the update check's answer from "earlier", so it asks nobody
        for (const char* d : {"FH2\\Mount\\media", "FH2\\Mount\\media\\Stripped", "FH2\\Mount\\media\\Stripped\\StringTables",
                              "fh2-mods\\notices"})
            CreateDirectoryA(d, nullptr);
        std::ofstream("fh2-mods\\notices\\GateUpdate.check")
            << "checked=" << static_cast<long long>(std::time(nullptr)) << "\nlatest=v9.9.9\nversion=1.0.0\n";
        SetEnvironmentVariableA("GATEMOD_UPDATE", "1");
    }
    if (!LoadLibraryA(".\\d3dcompiler_47.dll")) finish(which.c_str(), 1, "");

    if (which == "alone" || which == "told") {
        // no game is ever mapped: the mod has to start all the same
        if (!wait_for([] { return exists("gate-init.txt"); })) finish(which.c_str(), 2, "");
        if (platform_log().find("title gate:") != std::string::npos) finish(which.c_str(), 3, "");
        finish(which.c_str(), 0, "the mod started as Azimuth did, and the gate stayed out of it");
    }

    const bool fh2 = which == "fh2" || update;
    if (!wait_for([] { return platform_log().find("so no mod is loaded until a game is picked") != std::string::npos; }))
        finish(which.c_str(), 4, "");
    Sleep(300); // long enough for a mod to have loaded, if the gate let one
    if (exists("gate-dllmain.txt") || exists("ff-gate-dllmain.txt")) finish(which.c_str(), 5, "");

    const DWORD size = fh2 ? kFh2Size : ff ? kFfSize : kFh3Size;
    auto* image      = static_cast<unsigned char*>(
        VirtualAlloc(reinterpret_cast<void*>(0x140000000ull), size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
    if (!image) finish(which.c_str(), 6, "");
    game_header(image, fh2 ? kFh2Stamp : ff ? kFfStamp : kFh3Stamp, size);
    DWORD old = 0;
    const ULONGLONG t0 = GetTickCount64();
    if (!VirtualProtect(image + 0x1000, 0x1000, PAGE_EXECUTE_READ, &old)) finish(which.c_str(), 7, "");

    if (fh2) {
        // the mod takes 300 ms to start, so it can only be done already if the call above waited for it
        if (!exists("gate-init.txt")) finish(which.c_str(), 8, "");
        const std::string log = platform_log();
        if (log.find("title gate: Azimuth is held at the game's start") == std::string::npos ||
            log.find("ms later; the game starts") == std::string::npos ||
            log.find("title gate: Forza Horizon 2 was picked; loading the mods") == std::string::npos)
            finish(which.c_str(), 9, "");
        if (exists("ff-gate-dllmain.txt")) finish(which.c_str(), 18, "");
        if (update) {
            const ULONGLONG held    = GetTickCount64() - t0;
            const std::size_t found = log.find("[GateUpdate] update available: v9.9.9");
            std::ifstream n("fh2-mods\\notices\\GateUpdate.txt", std::ios::binary);
            const std::string notice{std::istreambuf_iterator<char>(n), {}};
            if (found == std::string::npos || notice.find("GateUpdate 9.9.9 is out") == std::string::npos) finish(which.c_str(), 13, "");
            // Main.str written with the notice before the game went on
            if (log.find("title notices", found) == std::string::npos) finish(which.c_str(), 14, "");
            // the mod takes 300 ms and each held look 3 s: Azimuth was held for the mod alone
            std::printf("update: Azimuth was held %llu ms\n", held);
            if (held >= 2500) finish(which.c_str(), 15, "");
            finish(which.c_str(), 0, "the update notice was written, and the start didn't wait for a table written off the loader's thread");
        }
        finish(which.c_str(), 0, "the mod loaded once FH2 was picked, and Azimuth was held until it had started");
    }
    if (ff) {
        if (!exists("ff-gate-init.txt")) finish(which.c_str(), 19, "");
        if (exists("gate-dllmain.txt")) finish(which.c_str(), 20, "");
        if (platform_log("fh2ff-mods").find("title gate: Forza Horizon 2 Presents Fast & Furious was picked; loading the "
                                            "mods from fh2ff-mods") == std::string::npos ||
            platform_log("fh2ff-mods").find("so no mod is loaded until a game is picked") == std::string::npos)
            finish(which.c_str(), 21, "");
        if (platform_log().find("Fast & Furious was picked: this session's log is") == std::string::npos)
            finish(which.c_str(), 22, "");
        finish(which.c_str(), 0, "the mod in fh2ff-mods loaded once Fast & Furious was picked, and not the one in fh2-mods");
    }
    if (!wait_for([] { return platform_log().find("not a game the platform serves: no mods are loaded") != std::string::npos; }))
        finish(which.c_str(), 10, "");
    Sleep(300);
    if (exists("gate-dllmain.txt") || exists("gate-init.txt") || exists("ff-gate-dllmain.txt") || GetModuleHandleA("GateMod.dll"))
        finish(which.c_str(), 11, "");
    if (platform_log().find("Forza Horizon 3 (title 4ce1dfab)") == std::string::npos) finish(which.c_str(), 12, "");
    finish(which.c_str(), 0, "another game was picked, and the mod's DLL was never loaded");
}
