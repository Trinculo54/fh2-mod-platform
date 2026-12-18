// Offline test of the game database next to other mods' databases, run under
// Wine by tests/run_platform_test.sh in the folder it sets up, which has
// d3dcompiler_47.dll, DbMod.dll (tests/db_mod.cpp) and the original
// FH2\Mount\media\Stripped\gamedbRC.slt in it.
//
// Each case gets an Azimuth folder of its own in db-test, with a copy of this
// exe as azimuth.exe: "azimuth.exe launch" loads the platform as Azimuth does
// and exits once the platform has done the database. Between launches the
// cases do what players, other mods and FH2MP do to
// mediaoverride\Stripped\gamedbRC.slt, and check what the game would read.
#include <windows.h>

#include "../include/fh2mod.h"
#include "../src/garage_cameras.hpp"
#include "sqlite3.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <string>

namespace fs = std::filesystem;
static int fails = 0;
#define CHECK(x) do { bool ok_ = (x); std::printf("%s %s\n", ok_ ? "ok  " : "FAIL", #x); if (!ok_) ++fails; } while (0)

static std::string slurp(const fs::path& f) {
    std::ifstream in{f, std::ios::binary};
    return {std::istreambuf_iterator<char>(in), {}};
}
static bool has(const std::string& s, const char* what) { return s.find(what) != std::string::npos; }
static bool present(const fs::path& f) {
    std::error_code ec;
    return fs::exists(f, ec);
}

// Size and date, as the platform sees them.
struct Stamp {
    uint64_t size = 0, time = 0;
    bool operator==(const Stamp&) const = default;
};
static Stamp stamp(const fs::path& f) {
    WIN32_FILE_ATTRIBUTE_DATA a{};
    if (!GetFileAttributesExW(f.c_str(), GetFileExInfoStandard, &a)) return {};
    return {uint64_t{a.nFileSizeHigh} << 32 | a.nFileSizeLow,
            uint64_t{a.ftLastWriteTime.dwHighDateTime} << 32 | a.ftLastWriteTime.dwLowDateTime};
}
static bool same_bytes(const fs::path& a, const fs::path& b) { return present(a) && present(b) && slurp(a) == slurp(b); }
// The very file: the same bytes and the same date.
static bool same_file(const fs::path& a, const fs::path& b) { return same_bytes(a, b) && stamp(a) == stamp(b); }

static std::string line1(const fs::path& f) {
    const auto s = slurp(f);
    return s.substr(0, s.find_first_of("\r\n"));
}
// A platform-db-fh2mp.txt, and the line in it for a file's size and date.
static std::string listed(const fs::path& list) {
    std::string s = slurp(list);
    std::erase(s, '\r');
    return s;
}
static std::string entry(const fs::path& f) { return std::to_string(stamp(f).size) + " " + std::to_string(stamp(f).time) + "\n"; }

// Dates as Windows keeps them, in 100 ns ticks.
static constexpr uint64_t kSecond = 10000000;
static uint64_t ticks(long long unix_time) { return (unix_time + 11644473600ll) * kSecond; }
static uint64_t now() {
    FILETIME ft;
    GetSystemTimeAsFileTime(&ft);
    return uint64_t{ft.dwHighDateTime} << 32 | ft.dwLowDateTime;
}
static void set_time(const fs::path& f, uint64_t t) {
    const FILETIME ft{static_cast<DWORD>(t), static_cast<DWORD>(t >> 32)};
    HANDLE h = CreateFileW(f.c_str(), FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                           OPEN_EXISTING, 0, nullptr);
    SetFileTime(h, nullptr, nullptr, &ft);
    CloseHandle(h);
}
// A file's date, as a mod's zip keeps it (Unix time).
static void set_date(const fs::path& f, long long unix_time) { set_time(f, ticks(unix_time)); }

// The first column of the first row, or "".
static std::string q(const fs::path& db, const char* sql) {
    std::string out;
    sqlite3* d       = nullptr;
    sqlite3_stmt* st = nullptr;
    if (sqlite3_open_v2(db.string().c_str(), &d, SQLITE_OPEN_READONLY, nullptr) == SQLITE_OK &&
        sqlite3_prepare_v2(d, sql, -1, &st, nullptr) == SQLITE_OK && sqlite3_step(st) == SQLITE_ROW)
        if (const auto* t = sqlite3_column_text(st, 0)) out = reinterpret_cast<const char*>(t);
    if (st) sqlite3_finalize(st);
    sqlite3_close(d);
    return out;
}

static void edit(const fs::path& db, const std::string& sql) {
    sqlite3* d = nullptr;
    char* err  = nullptr;
    if (sqlite3_open_v2(db.string().c_str(), &d, SQLITE_OPEN_READWRITE, nullptr) != SQLITE_OK ||
        sqlite3_exec(d, sql.c_str(), nullptr, nullptr, &err) != SQLITE_OK) {
        std::printf("FAIL couldn't edit %s: %s\n", db.string().c_str(), err ? err : sqlite3_errmsg(d));
        ++fails;
    }
    sqlite3_free(err);
    sqlite3_close(d);
}

// Which database it is: the name in its Tag table, "" for the game's own, or "missing".
static std::string what(const fs::path& db) { return present(db) ? q(db, "SELECT v FROM Tag") : "missing"; }
// NitroTest's change: every car can backfire.
static bool backfire(const fs::path& db) {
    return q(db, "SELECT count(*) FROM BackfireLevels") == "16" &&
           q(db, "SELECT count(*) FROM BackfireLevels WHERE BackfireLevel <> 3") == "0";
}
// CountTest's change adds 1 to this (46000 in the game's own).
static int xp(const fs::path& db) { return std::atoi(q(db, "SELECT XP FROM AIPlayers WHERE Id = 1").c_str()); }
static int traffic_cars(const fs::path& db) {
    return std::atoi(q(db, "SELECT count(*) FROM TrafficCars WHERE CarId > 900000").c_str());
}
// application_id "FH2D": built by the platform.
static bool marked(const fs::path& db) {
    std::ifstream in{db, std::ios::binary};
    char h[72];
    return in.read(h, sizeof h) && std::string(h + 68, 4) == "FH2D";
}

// The game holds the database open while it runs.
static HANDLE hold(const fs::path& f) {
    return CreateFileW(f.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
}

static fs::path g_self;
static const fs::path kFiles = "db-test\\files";
static fs::path g_stock, g_traffic, g_traffic2, g_server, g_server2, g_server3, g_server_cars, g_carpack, g_other, g_fh2ml;

// Another mod's database: the game's own with a table naming it, and `sql`, dated like a file from a zip.
static fs::path make(const char* file, const char* name, const std::string& sql, long long date) {
    const fs::path f = kFiles / file;
    CopyFileW(g_stock.c_str(), f.c_str(), FALSE);
    edit(f, std::string("CREATE TABLE Tag (v TEXT); INSERT INTO Tag VALUES ('") + name + "');" + sql);
    set_date(f, date);
    return f;
}

struct Case {
    fs::path dir, T, M, S, B, P, H, F;
    std::string log; // platform.log of the last launch
    const int fails_before = fails;

    // Kept only when one of its checks failed: each holds several copies of the 6 MB database.
    ~Case() {
        std::error_code ec;
        if (fails == fails_before) fs::remove_all(dir, ec);
    }

    explicit Case(const char* name) : dir{fs::path{"db-test"} / name} {
        std::printf("\n---- %s\n", name);
        const fs::path mount = dir / "FH2" / "Mount";
        fs::create_directories(dir / "fh2-mods");
        fs::create_directories(mount / "media" / "Stripped" / "StringTables");
        fs::create_directories(mount / "mediaoverride" / "Stripped");
        CopyFileW(g_self.c_str(), (dir / "azimuth.exe").c_str(), FALSE);
        CopyFileW(L"d3dcompiler_47.dll", (dir / "d3dcompiler_47.dll").c_str(), FALSE);
        CopyFileW(g_stock.c_str(), (mount / "media" / "Stripped" / "gamedbRC.slt").c_str(), FALSE);
        T = mount / "mediaoverride" / "Stripped" / "gamedbRC.slt";
        M = mount / "mediapc" / "Stripped" / "gamedbRC.slt";
        S = dir / "fh2-mods" / "platform-db.txt";
        B = dir / "fh2-mods" / "platform-db-base.slt";
        P = dir / "fh2-mods" / "platform-db-base.previous.slt";
        H = dir / "fh2-mods" / "platform-db-fh2mp.txt";
        F = dir / "fh2mp" / "gamedbRC.slt";
    }

    // The mods in fh2-mods: DbMod.dll under their names.
    void mods(std::initializer_list<const char*> names) {
        std::error_code ec;
        for (const auto& e : fs::directory_iterator(dir / "fh2-mods", ec))
            if (e.path().extension() == ".dll") fs::remove(e.path(), ec);
        for (const char* n : names) CopyFileW(L"DbMod.dll", (dir / "fh2-mods" / (std::string(n) + ".dll")).c_str(), FALSE);
    }

    // Puts a file in place as unzipping does: the same bytes and date.
    static void put(const fs::path& from, const fs::path& to) {
        std::error_code ec;
        fs::create_directories(to.parent_path(), ec);
        SetFileAttributesW(to.c_str(), FILE_ATTRIBUTE_NORMAL);
        CopyFileW(from.c_str(), to.c_str(), FALSE);
    }

    // Starts the game, and shows what the platform logged about the database. `how`: "eo" with Extra Options
    // loaded (the hook test's stand-in, as fake-eo.dll), "snapshot" also waiting for the platform's save snapshot.
    void launch(const wchar_t* how = L"") {
        STARTUPINFOW si{sizeof si};
        PROCESS_INFORMATION pi{};
        std::wstring cmd = std::wstring(L"azimuth.exe launch ") + how;
        const auto exe = fs::absolute(dir / "azimuth.exe"), cwd = fs::absolute(dir);
        DWORD code = 1;
        if (CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, cwd.c_str(), &si, &pi)) {
            if (WaitForSingleObject(pi.hProcess, 60000) != WAIT_OBJECT_0) TerminateProcess(pi.hProcess, 1);
            GetExitCodeProcess(pi.hProcess, &code);
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
        }
        log = slurp(dir / "fh2-mods" / "platform.log");
        std::printf("  launch%s\n", code ? " FAILED" : "");
        if (code) ++fails;
        for (std::size_t at = 0; at < log.size();) {
            std::size_t end = log.find('\n', at);
            if (end == std::string::npos) end = log.size();
            std::string line = log.substr(at, end - at);
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (has(line, "database:") || has(line, "database override") || has(line, "files:") || has(line, "string tables:") ||
                has(line, "car packs:") || has(line, "car packs with Extra Options:") || has(line, "save snapshot:"))
                std::printf("    %s\n", line.c_str());
            at = end + 1;
        }
    }

    // Online with FH2MP: once the mods have started, it copies the server's
    // database over mediaoverride's (when they differ) and deletes
    // platform-db.txt.
    void online() {
        launch();
        std::printf("  FH2MP puts the server's database in place\n");
        if (!same_bytes(F, T)) put(F, T);
        DeleteFileW(S.c_str());
    }
};

// The report in issue #14: a traffic mod's database in mediaoverride, a mod
// that makes every car backfire, then that mod removed.
static void player() {
    Case c{"player"};
    Case::put(g_traffic, c.T);
    c.mods({"NitroTest"});
    c.launch();
    CHECK(what(c.T) == "traffic" && traffic_cars(c.T) == 7 && backfire(c.T) && marked(c.T));
    CHECK(same_file(c.B, g_traffic));
    CHECK(has(c.log, "database: mediaoverride\\Stripped\\gamedbRC.slt is another mod's; building on it"));
    const Stamp built = stamp(c.T), state = stamp(c.S);
    c.launch();
    CHECK(has(c.log, "database: same changes as last launch, reusing the copy"));
    CHECK(stamp(c.T) == built && stamp(c.S) == state && same_file(c.B, g_traffic));
    c.mods({});
    c.launch();
    CHECK(same_file(c.T, g_traffic) && !present(c.S));
    CHECK(has(c.log, "database: put back the gamedbRC.slt another mod had in mediaoverride (no mod changes the database any more)"));
    c.launch();
    CHECK(same_file(c.T, g_traffic) && !present(c.B) && !present(c.P));
    CHECK(has(c.log, "database: mediaoverride's gamedbRC.slt is the one the platform put back, so its copy"));
}

// Uninstalled as some mods' readmes say: the mod removed and
// mediaoverride\Stripped\gamedbRC.slt deleted.
static void uninstall() {
    {
        Case c{"uninstall"};
        Case::put(g_traffic, c.T);
        c.mods({"NitroTest"});
        c.launch();
        c.mods({});
        DeleteFileW(c.T.c_str());
        c.launch();
        CHECK(same_file(c.T, g_traffic) && !present(c.S));
        CHECK(has(c.log, "database: put back the gamedbRC.slt another mod had in mediaoverride"));
    }
    {
        // After playing online, when FH2MP has deleted platform-db.txt.
        Case c{"uninstall-after-online"};
        Case::put(g_server, c.F);
        Case::put(g_traffic, c.T);
        c.mods({"NitroTest"});
        c.launch();
        c.online();
        c.mods({});
        DeleteFileW(c.T.c_str());
        c.launch();
        CHECK(same_file(c.T, g_traffic) && same_file(c.B, g_traffic) && !present(c.P));
        CHECK(has(c.log, "database: put back the gamedbRC.slt another mod had in mediaoverride"));
    }
    {
        // With another mod whose changes all fail: as if no mod changed the database.
        Case c{"uninstall-with-failing-mod"};
        Case::put(g_traffic, c.T);
        c.mods({"NitroTest", "BadSqlTest"});
        c.launch();
        c.mods({"BadSqlTest"});
        DeleteFileW(c.T.c_str());
        c.launch();
        CHECK(same_file(c.T, g_traffic) && !present(c.S) && !present(c.P));
    }
    {
        // The whole mediaoverride\Stripped folder deleted.
        Case c{"uninstall-folder"};
        Case::put(g_traffic, c.T);
        c.mods({"NitroTest"});
        c.launch();
        c.mods({});
        std::error_code ec;
        fs::remove_all(c.T.parent_path(), ec);
        c.launch();
        CHECK(same_file(c.T, g_traffic) && !present(c.S));
    }
}

// A newer database from the other mod put over the platform's copy, then the
// last mod with SQL removed: the newer one stays, the older one is kept aside.
static void replaced() {
    Case c{"replaced"};
    Case::put(g_traffic, c.T);
    c.mods({"NitroTest"});
    c.launch();
    c.mods({});
    Case::put(g_traffic2, c.T);
    c.launch();
    CHECK(same_file(c.T, g_traffic2) && same_file(c.P, g_traffic) && !present(c.B) && !present(c.S));
    CHECK(has(c.log, "database: left mediaoverride\\Stripped\\gamedbRC.slt alone: it isn't the platform's"));
}

// The copy deleted while a mod still changes the database: built from the
// game's own, and the other mod's database it was built on kept aside.
static void deleted_with_sql() {
    Case c{"deleted-with-sql"};
    Case::put(g_traffic, c.T);
    c.mods({"NitroTest"});
    c.launch();
    DeleteFileW(c.T.c_str());
    c.launch();
    CHECK(what(c.T) == "" && backfire(c.T) && same_file(c.P, g_traffic) && !present(c.B));
    CHECK(has(c.log, "gamedbRC.slt was removed while a mod still changes the database, so the one another mod had there isn't built on"));
    c.mods({});
    c.launch();
    CHECK(!present(c.T) && !present(c.S));
}

// A plain copy of the game's database put over the platform's copy (the
// other mod uninstalled that way), or a car pack's: what the other mod had
// there isn't built on or put back any more.
static void game_copy() {
    {
        Case c{"game-copy"};
        Case::put(g_traffic, c.T);
        c.mods({"NitroTest"});
        c.launch();
        Case::put(g_stock, c.T);
        c.launch();
        CHECK(what(c.T) == "" && backfire(c.T) && !present(c.B) && same_file(c.P, g_traffic));
        CHECK(has(c.log, "database: a plain copy of the game's gamedbRC.slt is in mediaoverride now, so the one another mod"));
        c.mods({});
        c.launch();
        CHECK(!present(c.T) && !present(c.S));
    }
    {
        Case c{"car-pack-copy"};
        Case::put(g_traffic, c.T);
        c.mods({"NitroTest"});
        c.launch();
        c.mods({});
        Case::put(g_carpack, c.M);
        Case::put(g_carpack, c.T);
        c.launch();
        CHECK(same_file(c.T, g_carpack) && !present(c.B) && same_file(c.P, g_traffic) && !present(c.S));
    }
    {
        // A copy kept for FH2MP, with no mod changing the database.
        Case c{"game-copy-fh2mp"};
        Case::put(g_server, c.F);
        Case::put(g_traffic, c.T);
        c.launch();
        Case::put(g_stock, c.T);
        c.launch();
        CHECK(same_file(c.T, g_stock) && !present(c.B) && same_file(c.P, g_traffic));
    }
    {
        // Put over the platform's copy with nothing kept from another mod, then the
        // last mod removed: left alone (only 2.7.1's plain copy is removed).
        Case c{"game-copy-nothing-kept"};
        c.mods({"NitroTest"});
        c.launch();
        Case::put(g_stock, c.T);
        c.mods({});
        c.launch();
        CHECK(same_file(c.T, g_stock) && !present(c.S));
        CHECK(has(c.log, "database: left mediaoverride\\Stripped\\gamedbRC.slt alone: it isn't the platform's"));
    }
}

// Every mod's SQL fails: another mod's database is left as it is, and when
// the platform's copy is there, the database it was built on comes back.
static void all_fail() {
    Case c{"all-fail"};
    Case::put(g_traffic, c.T);
    c.mods({"BadSqlTest"});
    c.launch();
    CHECK(same_file(c.T, g_traffic) && !present(c.B) && !present(c.S));
    c.mods({"BadSqlTest", "NitroTest"});
    c.launch();
    CHECK(what(c.T) == "traffic" && backfire(c.T));
    c.mods({"BadSqlTest"});
    c.launch();
    CHECK(same_file(c.T, g_traffic));
    CHECK(has(c.log, "database: put back the gamedbRC.slt another mod had in mediaoverride (no mod's changes could be applied)"));
}

// A copy from 2.7.1, which kept no date for it: built again from the game's
// own, not on itself. Also one where SQLite wrote nothing, so it kept the
// date of the game's own.
static void from_2_7_1() {
    {
        Case c{"from-2.7.1"};
        c.mods({"NitroTest", "CountTest"});
        Case::put(g_stock, c.T);
        edit(c.T, "UPDATE BackfireLevels SET BackfireLevel = 3; UPDATE AIPlayers SET XP = XP + 1 WHERE Id = 1;");
        std::ofstream{c.S} << "0123456789abcdef\nNitroTest\t16 row(s) changed\nCountTest\t1 row(s) changed\n";
        c.launch();
        CHECK(has(c.log, "database: mediaoverride's gamedbRC.slt is from an older platform; building it again"));
        CHECK(backfire(c.T) && xp(c.T) == xp(g_stock) + 1 && marked(c.T) && !present(c.B) && !present(c.P));
        const auto l = line1(c.S);
        CHECK(std::count(l.begin(), l.end(), ' ') == 2);
    }
    {
        Case c{"from-2.7.1-no-rows"};
        c.mods({"NitroTest"});
        Case::put(g_stock, c.T);
        std::ofstream{c.S} << "0123456789abcdef\nNitroTest\t0 row(s) changed\n";
        c.launch();
        CHECK(has(c.log, "database: mediaoverride's gamedbRC.slt is a plain copy of the game's; building over it"));
        CHECK(backfire(c.T) && marked(c.T) && !present(c.B) && !present(c.P));
        c.mods({});
        c.launch();
        CHECK(!present(c.T) && !present(c.S));
    }
    {
        // The same with no mod changing the database at the first launch: removed
        // (the game's own has all of it), so a car pack's database in mediapc shows.
        Case c{"from-2.7.1-no-rows-removed"};
        Case::put(g_carpack, c.M);
        Case::put(g_stock, c.T);
        std::ofstream{c.S} << "0123456789abcdef\nNitroTest\t0 row(s) changed\n";
        c.launch();
        CHECK(!present(c.T) && !present(c.S) && same_file(c.M, g_carpack));
        CHECK(has(c.log, "database: removed mediaoverride's gamedbRC.slt, a plain copy of the game's from an older platform"));
    }
    {
        // Another mod's database put there after 2.7.1 last ran: dated long
        // before its platform-db.txt, so it isn't 2.7.1's copy.
        Case c{"from-2.7.1-then-traffic"};
        c.mods({"NitroTest"});
        std::ofstream{c.S} << "0123456789abcdef\nNitroTest\t16 row(s) changed\n";
        Case::put(g_traffic, c.T);
        c.launch();
        CHECK(has(c.log, "database: mediaoverride\\Stripped\\gamedbRC.slt is another mod's; building on it"));
        CHECK(what(c.T) == "traffic" && backfire(c.T) && same_file(c.B, g_traffic));
    }
}

// FH2MP's copy of the server's database, which it leaves in mediaoverride
// after playing online: built over offline, and never kept, also once the
// server's database has changed.
static void fh2mp_copy() {
    Case c{"fh2mp-copy"};
    c.mods({"NitroTest"});
    Case::put(g_server, c.F);
    Case::put(c.F, c.T);
    c.launch();
    CHECK(has(c.log, "database: mediaoverride's gamedbRC.slt is FH2MP's online copy; building over it"));
    CHECK(what(c.T) == "" && backfire(c.T) && !present(c.B) && !present(c.P));
    CHECK(has(slurp(c.H), (std::to_string(stamp(c.F).size) + " " + std::to_string(stamp(c.F).time)).c_str()));
    c.online();
    CHECK(same_file(c.T, g_server));
    Case::put(g_server2, c.F);
    c.launch();
    CHECK(has(c.log, "database: mediaoverride's gamedbRC.slt is FH2MP's online copy; building over it"));
    CHECK(what(c.T) == "" && backfire(c.T) && !present(c.B) && !present(c.P));
    // The last 4 are listed, in fh2-mods and next to the copy. The first one
    // was found in mediaoverride after the second was listed, so the second
    // goes first.
    const auto line = [](const fs::path& f) { return std::to_string(stamp(f).size) + " " + std::to_string(stamp(f).time) + "\n"; };
    for (long long d : {1756684800ll, 1759276800ll, 1761955200ll}) {
        set_date(c.F, d);
        c.launch();
    }
    for (const auto& list : {c.H, c.T.parent_path() / "platform-db-fh2mp.txt"}) {
        std::string h = slurp(list);
        std::erase(h, '\r');
        CHECK(std::count(h.begin(), h.end(), '\n') == 4 && h.starts_with(line(g_server)) && !has(h, line(g_server2).c_str()) &&
              h.ends_with(line(c.F)));
    }
}

// FH2MP in a second Azimuth folder that plays on the same game folder, with
// no mod that changes the database: its copy of the server's database isn't
// taken for another mod's by the first folder's platform, which lists it in
// its own platform-db-fh2mp.txt too.
static void fh2mp_other_folder() {
    Case a{"fh2mp-other-folder"};
    Case a2{"fh2mp-other-folder-2"};
    std::error_code ec;
    fs::remove_all(a2.dir / "FH2", ec);
    fs::create_directories(a2.dir / "data", ec);
    std::ofstream{a2.dir / "data" / "azimuth.ini"} << "[title-1a96545b]\nfolder=" << fs::absolute(a.dir / "FH2").string() << "\n";
    a2.T = a.T;
    a2.mods({});
    Case::put(g_traffic, a.T);
    a.mods({"NitroTest"});
    a.launch();
    Case::put(g_server, a2.F);
    a2.online();
    a.launch();
    CHECK(what(a.T) == "traffic" && backfire(a.T) && same_file(a.B, g_traffic) && !present(a.P));
    CHECK(listed(a.H) == entry(g_server));
    Case::put(g_server2, a2.F);
    a2.online();
    a.launch();
    CHECK(what(a.T) == "traffic" && backfire(a.T) && same_file(a.B, g_traffic) && !present(a.P));
    a.mods({});
    a.launch();
    CHECK(same_file(a.T, g_traffic));
}

// A game folder on a drive that keeps dates to 2 s (FAT32) or 10 ms (exFAT),
// with the server's database on one that keeps them finely: FH2MP's copy is
// dated a little off the one listed. It's still FH2MP's, over two updates of
// the server's database.
static void fh2mp_coarse_dates() {
    for (const bool fat32 : {true, false}) {
        Case c{fat32 ? "fh2mp-coarse-dates" : "fh2mp-coarse-dates-exfat"};
        Case::put(g_traffic, c.T);
        c.mods({"NitroTest"});
        long long day = 1756684800;
        const auto download = [&](const fs::path& server) { // by FH2MP's launcher, dated to 100 ns
            Case::put(server, c.F);
            set_time(c.F, ticks(day += 86400) + 1234567);
        };
        const auto online = [&] { // FAT32 rounds the copy's date up to 2 s, exFAT down to 10 ms
            c.online();
            const uint64_t t = stamp(c.T).time;
            set_time(c.T, fat32 ? t - t % (2 * kSecond) + 2 * kSecond : t - t % (kSecond / 100));
        };
        download(g_server);
        c.launch();
        online();
        download(g_server2);
        c.launch();
        CHECK(has(c.log, "database: mediaoverride's gamedbRC.slt is FH2MP's online copy; building over it"));
        CHECK(what(c.T) == "traffic" && backfire(c.T) && same_file(c.B, g_traffic) && !present(c.P));
        online();
        download(g_server3);
        c.launch();
        CHECK(has(c.log, "database: mediaoverride's gamedbRC.slt is FH2MP's online copy; building over it"));
        CHECK(what(c.T) == "traffic" && backfire(c.T) && same_file(c.B, g_traffic) && !present(c.P));
    }
}

// Another mod's database the same size as the server's, put in mediaoverride
// 1.5 s before or after the server database's date on a drive that keeps
// dates to 100 ns (NTFS). That date isn't a whole 10 ms, as a FAT32 or exFAT
// drive's would be, so it isn't FH2MP's copy: it's built on, and put back.
static void fh2mp_near_date() {
    for (const long long ms : {1500ll, -1500ll}) {
        Case c{ms > 0 ? "fh2mp-near-date" : "fh2mp-near-date-before"};
        Case::put(g_traffic, c.T);
        set_time(c.T, now() / kSecond * kSecond + 1234567); // copied in without its date
        const Stamp traffic = stamp(c.T);
        Case::put(g_server_cars, c.F);
        set_time(c.F, static_cast<uint64_t>(static_cast<long long>(traffic.time) + ms * 10000));
        CHECK(stamp(c.F).size == traffic.size);
        c.mods({"NitroTest"});
        c.launch();
        CHECK(has(c.log, "database: mediaoverride\\Stripped\\gamedbRC.slt is another mod's; building on it"));
        CHECK(what(c.T) == "traffic" && backfire(c.T) && same_bytes(c.B, g_traffic) && stamp(c.B) == traffic);
        c.mods({});
        c.launch();
        CHECK(same_bytes(c.T, g_traffic) && stamp(c.T) == traffic);
    }
}

// FH2MP's copy in one list only (here mediaoverride's list was removed, with
// the game folder's mods, say): it's listed in the other again, by its own
// size and date. fh2mp_other_folder has it in mediaoverride's only.
static void fh2mp_one_list() {
    Case c{"fh2mp-one-list"};
    c.mods({"NitroTest"});
    Case::put(g_server, c.F);
    Case::put(g_traffic, c.T);
    c.launch();
    c.online();
    const fs::path all = c.T.parent_path() / "platform-db-fh2mp.txt";
    DeleteFileW(all.c_str());
    Case::put(g_server2, c.F);
    c.launch();
    CHECK(has(c.log, "database: mediaoverride's gamedbRC.slt is FH2MP's online copy; building over it"));
    CHECK(what(c.T) == "traffic" && backfire(c.T) && same_file(c.B, g_traffic) && !present(c.P));
    CHECK(listed(all) == entry(g_server2) + entry(g_server) && listed(c.H) == entry(g_server2) + entry(g_server));
}

// FH2MP's copy with a date further off (a copy that didn't keep it), in a
// second Azimuth folder: found to be the same as the server's database there,
// so its own size and date are listed, and the first folder knows it too.
static void fh2mp_copy_dated_now() {
    Case a{"fh2mp-copy-dated-now"};
    Case a2{"fh2mp-copy-dated-now-2"};
    std::error_code ec;
    fs::remove_all(a2.dir / "FH2", ec);
    fs::create_directories(a2.dir / "data", ec);
    std::ofstream{a2.dir / "data" / "azimuth.ini"} << "[title-1a96545b]\nfolder=" << fs::absolute(a.dir / "FH2").string() << "\n";
    a2.T = a.T;
    a2.mods({});
    Case::put(g_traffic, a.T);
    a.mods({"NitroTest"});
    a.launch();
    Case::put(g_server, a2.F);
    a2.online();
    set_time(a.T, now());
    const Stamp copy = stamp(a.T);
    a2.launch();
    const auto lists = [&](const fs::path& f) {
        std::string h = slurp(f);
        std::erase(h, '\r');
        return has(h, (std::to_string(copy.size) + " " + std::to_string(copy.time) + "\n").c_str());
    };
    CHECK(lists(a2.H) && lists(a.T.parent_path() / "platform-db-fh2mp.txt"));
    a.launch();
    CHECK(what(a.T) == "traffic" && backfire(a.T) && same_file(a.B, g_traffic) && !present(a.P));
}

// Another mod's database installed after playing online.
static void fh2mp_new_database() {
    Case c{"fh2mp-then-traffic-2"};
    c.mods({"NitroTest"});
    Case::put(g_server, c.F);
    Case::put(g_traffic, c.T);
    c.launch();
    c.online();
    Case::put(g_traffic2, c.T);
    c.launch();
    CHECK(what(c.T) == "traffic 2" && backfire(c.T) && same_file(c.B, g_traffic2) && same_file(c.P, g_traffic));
}

// The last mod with SQL removed, then online: the other mod's database is put
// back, FH2MP replaces it, and it's put back again offline.
static void fh2mp_after_release() {
    Case c{"fh2mp-after-release"};
    c.mods({"NitroTest"});
    Case::put(g_server, c.F);
    Case::put(g_traffic, c.T);
    c.launch();
    c.mods({});
    c.online();
    CHECK(same_file(c.T, g_server) && same_file(c.B, g_traffic));
    c.launch();
    CHECK(same_file(c.T, g_traffic));
    CHECK(has(c.log, "database: put back the gamedbRC.slt another mod had in mediaoverride"));
    c.launch();
    CHECK(same_file(c.T, g_traffic) && same_file(c.B, g_traffic));
}

// No mod with SQL, and FH2MP installed: a copy of another mod's database is
// kept, to put back after playing online. Removed by the player after that,
// it stays removed.
static void fh2mp_keep() {
    Case c{"fh2mp-keep"};
    Case::put(g_server, c.F);
    Case::put(g_traffic, c.T);
    c.launch();
    CHECK(same_file(c.T, g_traffic) && same_file(c.B, g_traffic) && !present(c.S));
    CHECK(has(c.log, "database: kept a copy of mediaoverride's gamedbRC.slt in case FH2MP replaces it online"));
    c.online();
    c.launch();
    CHECK(same_file(c.T, g_traffic) && same_file(c.B, g_traffic));
    DeleteFileW(c.T.c_str());
    c.launch();
    CHECK(!present(c.T) && !present(c.B) && same_file(c.P, g_traffic));
    c.launch();
    CHECK(!present(c.T));
}

// The same, and then a newer database from the other mod: the copy of the
// older one is kept aside, and one of the newer one kept.
static void fh2mp_keep_newer() {
    Case c{"fh2mp-keep-newer"};
    Case::put(g_server, c.F);
    Case::put(g_traffic, c.T);
    c.launch();
    Case::put(g_traffic2, c.T);
    c.launch();
    CHECK(same_file(c.T, g_traffic2) && same_file(c.B, g_traffic2) && same_file(c.P, g_traffic));
}

// FH2MP copying the server's database in while the platform looks (a mod
// calling apply_database from its own thread): it can't be read yet, so
// nothing is done with it until FH2MP is done.
static void fh2mp_copying() {
    Case c{"fh2mp-copying"};
    Case::put(g_server, c.F);
    Case::put(g_traffic, c.T);
    c.mods({"NitroTest"});
    c.launch();
    c.mods({});
    const std::string state = slurp(c.S), server = slurp(c.F);
    // As CopyFileW does: the file open with no sharing, half written, dated now.
    HANDLE h = CreateFileW(c.T.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    DWORD n  = 0;
    WriteFile(h, server.data(), static_cast<DWORD>(server.size() / 2), &n, nullptr);
    c.launch();
    CloseHandle(h);
    CHECK(has(c.log, "database: mediaoverride\\Stripped\\gamedbRC.slt is in use (error "));
    CHECK(slurp(c.S) == state && same_file(c.B, g_traffic) && !present(c.P));
    std::printf("  FH2MP is done\n");
    Case::put(c.F, c.T);
    DeleteFileW(c.S.c_str());
    c.launch();
    CHECK(same_file(c.T, g_traffic) && same_file(c.B, g_traffic));
}

// A car pack's database in mediapc, which the game reads before media's.
static void car_pack() {
    {
        Case c{"car-pack"};
        c.mods({"NitroTest"});
        Case::put(g_carpack, c.M);
        c.launch();
        CHECK(what(c.T) == "car pack" && backfire(c.T) && !present(c.B));
        CHECK(has(c.log, "database: building on mediapc\\Stripped\\gamedbRC.slt (a car pack's)"));
        c.mods({});
        c.launch();
        CHECK(!present(c.T) && same_file(c.M, g_carpack));
    }
    {
        // Installed after the copy was built: built again on it.
        Case c{"car-pack-added"};
        c.mods({"NitroTest"});
        c.launch();
        Case::put(g_carpack, c.M);
        c.launch();
        CHECK(what(c.T) == "car pack" && backfire(c.T));
    }
    {
        // One that ships a copy the platform built: built on, with a warning.
        Case c{"car-pack-marked"};
        c.mods({"CountTest"});
        Case::put(g_other, c.M);
        c.launch();
        CHECK(what(c.T) == "other install" && xp(c.T) == xp(g_stock) + 2);
        CHECK(has(c.log, "database: mediapc\\Stripped\\gamedbRC.slt has the platform's mark"));
    }
}

// Car packs' cars' Ids, next to cars a mod and a pack add with Ids of their own (src/car_ids.cpp). Packs
// are read in an Azimuth folder with its own layer (data\titles, with the game's tmp\Turn10Temp.scratch),
// where the database is built on the game's temp drive.
static void car_ids() {
    Case c{"car-ids"};
    fs::create_directories(c.dir / "data" / "titles" / "1A96545B" / "tmp" / "Turn10Temp.scratch");
    const fs::path layer  = c.dir / "data" / "titles" / "1A96545B" / "tmp" / "fh2-platform" / "media" / "Stripped" / "gamedbRC.slt";
    const fs::path record = c.dir / "fh2-mods" / "platform-car-ids.txt";
    // A pack as make_car_pack.py makes them: its car's Id where its SQL says {car:...}.
    const fs::path pack = c.dir / "fh2-cars" / "test-pack";
    fs::create_directories(pack / "media");
    std::ofstream{pack / "pack.ini"} << "[pack]\nname = Test pack\nversion = 1\n\n[car TEST_Pack01]\nname = Test car\n";
    std::ofstream{pack / "TEST_Pack01.sql"} << "CREATE TEMP TABLE pc AS SELECT * FROM Data_Car WHERE Id = 441;\n"
                                               "UPDATE pc SET Id = {car:TEST_Pack01}, MediaName = 'TEST_Pack01', DisplayName = 'Test car';\n"
                                               "INSERT INTO Data_Car SELECT * FROM pc; DROP TABLE pc;\n"
                                               "CREATE TEMP TABLE pe AS SELECT * FROM Data_Engine ORDER BY EngineID LIMIT 1;\n"
                                               "UPDATE pe SET EngineID = {car:TEST_Pack01};\n"
                                               "INSERT INTO Data_Engine SELECT * FROM pe; DROP TABLE pe;\n";
    // One whose pack.ini asks for an Id: its car gets it.
    const fs::path wish = c.dir / "fh2-cars" / "wish-pack";
    fs::create_directories(wish / "media");
    // (its name has a letter beyond ASCII: pack.ini is UTF-8)
    // (and says where its car came from, for car_info: built on CarIdTest's HAND_Test01, car 3000)
    std::ofstream{wish / "pack.ini"} << "[pack]\nname = Wish p\xC3\xA1" "ck\n\n[car WISH_Pack01]\nname = Wish car\nid = 3500\n"
                                        "base = HAND_Test01\nfh6 = WISH_Source_21\nsource = fh5\nsource_id = 1234\n";
    std::ofstream{wish / "WISH_Pack01.sql"} << "CREATE TEMP TABLE wc AS SELECT * FROM Data_Car WHERE Id = 441;\n"
                                               "UPDATE wc SET Id = {car:WISH_Pack01}, MediaName = 'WISH_Pack01';\n"
                                               "INSERT INTO Data_Car SELECT * FROM wc; DROP TABLE wc;\n";
    // One that lists its car but writes an Id itself.
    const fs::path lit = c.dir / "fh2-cars" / "literal-pack";
    fs::create_directories(lit / "media");
    std::ofstream{lit / "pack.ini"} << "[pack]\nname = Literal pack\n\n[car LIT_Pack01]\nname = Literal car\n";
    std::ofstream{lit / "LIT_Pack01.sql"} << "CREATE TEMP TABLE lc AS SELECT * FROM Data_Car WHERE Id = 441;\n"
                                             "UPDATE lc SET Id = 3001, MediaName = 'LIT_Pack01';\n"
                                             "INSERT INTO Data_Car SELECT * FROM lc; DROP TABLE lc;\n";
    const auto car = [&](int id) { return q(layer, ("SELECT MediaName FROM Data_Car WHERE Id = " + std::to_string(id)).c_str()); };
    const std::string ids = "LIT_Pack01\t3002\nTEST_Pack01\t3003\nWISH_Pack01\t3500\n";

    // CarIdTest adds car 3000 itself and the literal pack 3001: the packs' new cars get 3002 and 3003, and
    // wish-pack's the 3500 its pack.ini asks for.
    c.mods({"CarIdTest"});
    c.launch();
    CHECK(listed(record) == ids);
    CHECK(car(3000) == "HAND_Test01" && car(3001) == "LIT_Pack01" && car(3003) == "TEST_Pack01" && car(3500) == "WISH_Pack01");
    CHECK(has(c.log, "[car pack wish-pack] database: WISH_Pack01 is car 3500 from now on"));
    CHECK(has(c.log, "car packs: wish-pack: Wish p\xC3\xA1" "ck, adds WISH_Pack01"));   // not "Wish pÃ¡ck"
    CHECK(q(layer, "SELECT count(*) FROM Data_Engine WHERE EngineID = 3003") == "1");
    CHECK(has(c.log, "[car pack test-pack] database: TEST_Pack01 is car 3003 from now on"));
    CHECK(has(c.log, "[CarIdTest] database: warning: Its SQL adds rows by Ids that car packs' cars are given (Data_Car 3000); "
                     "a car added by hand should have an Id from 9000 up."));
    CHECK(has(c.log, "[car pack literal-pack] database: warning: Its SQL never says {car:LIT_Pack01} where LIT_Pack01's Id goes"));
    CHECK(has(c.log, "[car pack literal-pack] database: warning: Its SQL adds rows by Ids that car packs' cars are given (Data_Car 3001)"));
    CHECK(!has(c.log, "FAILED"));

    // The same again: the database on the temp drive is reused, and nothing more is recorded.
    const Stamp built = stamp(layer);
    c.launch();
    CHECK(has(c.log, "database: same changes as last launch, reusing this folder's database on the temp drive"));
    CHECK(stamp(layer) == built && listed(record) == ids);

    // car_info (API 13), through the platform DLL's export as a DLL that isn't a mod asks: what each car is.
    c.launch(L"carinfo");
    const std::string info = slurp(c.dir / "fh2-mods" / "car-info-test.txt");
    std::printf("%s", info.c_str());
    CHECK(has(c.log, "database: car_info knows ") && has(c.log, " car(s), 3 of them from car packs"));
    CHECK(has(info, "3500 1 pack 1 source_id 1234 base 3000 key fh5:wish_source_21 game fh5 source fh5 source_media WISH_Source_21 "
                    "base HAND_Test01 pack wish-pack name Wish car\n"));
    CHECK(has(info, "3003 1 pack 1 source_id 0 base 0 key pack:test_pack01 game  source  source_media  base  pack test-pack name Test car\n"));
    CHECK(has(info, "3000 0 pack 0 source_id 0 base 0 key fh2:hand_test01 game fh2 "));   // a mod's car, added by its SQL: not a pack's
    CHECK(has(info, "441 0 pack 0 source_id 0 base 0 key fh2:"));
    CHECK(has(info, "77777 -1 ") && has(info, "player 0\n"));

    // A mod that adds engine 3003, test-pack's car's: the pack is left out, and its car keeps its Id. A save may have
    // that car, so the saves are copied first (the first session only), and the title screen says so, with the pack and
    // why, every session it's missing.
    const fs::path saves = c.dir / "data" / "titles" / "1A96545B" / "saves", missing = c.dir / "fh2-mods" / "platform-cars-missing.txt";
    const fs::path title = c.dir / "fh2-mods" / "platform-title.txt";
    fs::create_directories(saves);
    std::ofstream{saves / "test.sav", std::ios::binary} << "a save";
    // The pack has a problem of another kind too, noted first (a zip the game can't read): the reason given for its cars
    // is still why the database left it out.
    const fs::path broken = pack / "media" / "cars" / "test_broken.zip";
    fs::create_directories(broken.parent_path());
    std::ofstream{broken, std::ios::binary} << "not a zip";
    c.mods({"CarIdLate"});
    c.launch(L"snapshot");
    CHECK(has(c.log, "test-pack: couldn't read the zip directory of game:\\media\\cars\\test_broken.zip"));
    CHECK(has(c.log, "[car pack test-pack] database: left out, so none of its changes were made: TEST_Pack01's Id, 3003, is "
                     "taken now: CarIdLate's SQL adds Data_Engine 3003."));
    CHECK(car(3003) == "" && car(3001) == "LIT_Pack01" && q(layer, "SELECT count(*) FROM Data_Engine WHERE EngineID = 3003") == "1");
    CHECK(listed(record) == ids);
    CHECK(has(c.log, "[car pack test-pack] database: TEST_Pack01 (car 3003), which a save may have, isn't in the game database this "
                     "session: TEST_Pack01's Id, 3003, is taken now: CarIdLate's SQL adds Data_Engine 3003."));
    CHECK(has(c.log, "copied to fh2-mods\\save-snapshots\\car-packs-") &&
          has(c.log, "(the newest 5 kept), for the FH2 Mod Platform (cars a save may have aren't in the game database: TEST_Pack01 (car 3003))"));
    CHECK(listed(missing) == "TEST_Pack01\t3003\n");
    // the pack, and why on a line of its own (each a message each language's Main.str gets in its own words)
    CHECK(has(slurp(title), "Car pack {0}'s cars aren't in the game this time.") && has(slurp(title), "Test pack") &&
          has(slurp(title), "is taken now: {2}'s SQL adds {3}.") && !has(slurp(title), "can't read its") &&
          has(slurp(title), "A copy of your saves from before is in fh2-mods\\save-snapshots."));
    bool copied = false;
    for (const auto& e : fs::directory_iterator(c.dir / "fh2-mods" / "save-snapshots"))
        copied = copied || (e.path().filename().wstring().rfind(L"car-packs-", 0) == 0 && slurp(e.path() / "test.sav") == "a save");
    CHECK(copied);
    c.launch();
    CHECK(has(c.log, "TEST_Pack01 (car 3003), which a save may have, isn't in the game database this session") &&
          !has(c.log, "save snapshot:") && has(slurp(title), "Car pack {0}'s cars aren't in the game this time."));
    // no copy this session: the one from the session before is still there, found in fh2-mods\save-snapshots
    CHECK(has(slurp(title), "A copy of your saves from before is in fh2-mods\\save-snapshots."));

    // That mod gone: the pack is back with the same Id, and nothing is said about it.
    fs::remove(broken);
    c.mods({});
    c.launch();
    CHECK(car(3003) == "TEST_Pack01" && car(3000) == "" && listed(record) == ids);
    CHECK(!present(missing) && !has(c.log, "which a save may have") && !has(slurp(title), "Car pack {0}"));

    // The keys of the car names given as text gone (platform-db-layer-strings.txt): the database is built again, not
    // reused with names no string table has.
    const fs::path names = c.dir / "fh2-mods" / "platform-db-layer-strings.txt";
    CHECK(has(listed(names), "65280\tTest car\n"));
    fs::remove(names);
    c.launch();
    CHECK(has(c.log, "database: fh2-mods\\platform-db-layer-strings.txt doesn't have the keys of the names this folder's "
                     "database gives as text, so it's built again"));
    CHECK(!has(c.log, "reusing this folder's database") && has(listed(names), "65280\tTest car\n"));

    // The record lost (fh2-mods emptied to reinstall, say): its copy next to this folder's database has it.
    const fs::path copy = layer.parent_path() / "platform-car-ids.txt";
    CHECK(listed(copy) == ids);
    fs::remove(record);
    c.launch();
    CHECK(listed(record) == ids && car(3003) == "TEST_Pack01");
    CHECK(has(c.log, "database: 3 car Id(s) fh2-mods\\platform-car-ids.txt didn't have were taken from its copy next to this "
                     "folder's database"));

    // Both lost: the cars keep the Ids they have in the database built last time. Given new ones, TEST_Pack01 would be
    // 3002 now that no mod adds car 3000. LIT_Pack01's own SQL put it at 3001, so it's recorded with that one.
    fs::remove(record);
    fs::remove(copy);
    c.launch();
    CHECK(car(3003) == "TEST_Pack01" && car(3500) == "WISH_Pack01" && car(3002) == "");
    CHECK(has(c.log, "[car pack test-pack] database: TEST_Pack01 is car 3003 again, as in this folder's database on the temp "
                     "drive, which the platform built last time (fh2-mods\\platform-car-ids.txt didn't have it)"));
    const std::string recovered = "LIT_Pack01\t3001\nTEST_Pack01\t3003\nWISH_Pack01\t3500\n";
    CHECK(listed(record) == recovered && listed(copy) == recovered);

    // The record edited by hand, its last line left without a line end: a new car's line isn't joined to it.
    std::string text = slurp(record);
    text.erase(text.find_last_not_of("\r\n") + 1);
    std::ofstream{record, std::ios::binary} << text;
    const fs::path more = c.dir / "fh2-cars" / "more-pack";
    fs::create_directories(more / "media");
    std::ofstream{more / "pack.ini"} << "[pack]\nname = More pack\n\n[car MORE_Pack01]\nname = More car\nid = 3600\n";
    std::ofstream{more / "MORE_Pack01.sql"} << "CREATE TEMP TABLE mc AS SELECT * FROM Data_Car WHERE Id = 441;\n"
                                               "UPDATE mc SET Id = {car:MORE_Pack01}, MediaName = 'MORE_Pack01';\n"
                                               "INSERT INTO Data_Car SELECT * FROM mc; DROP TABLE mc;\n";
    c.launch();
    CHECK(listed(record) == recovered + "MORE_Pack01\t3600\n" && listed(copy) == listed(record) && car(3600) == "MORE_Pack01");

    // Extra Options installed, without its FH2_ExtraOptions.ini (so it doesn't start): the packs aren't read, so none of
    // their cars is in the database the game reads, and the title screen says why.
    c.launch(L"eo");
    CHECK(has(c.log, "database: TEST_Pack01 (car 3003), which a save may have, isn't in the game database this session: The 4 car "
                     "pack(s) in fh2-cars aren't read: Extra Options can't read its FH2_ExtraOptions.ini, so it doesn't start."));
    CHECK(has(slurp(title), "The car packs in fh2-cars aren't read this time.") &&
          has(slurp(title), "Extra Options can't read its FH2_ExtraOptions.ini, so it doesn't start."));
    CHECK(has(listed(missing), "MORE_Pack01\t3600\n"));
}

// A pack that gives an upgrade level's and an upgrade category's name and description as text (a race gearbox by
// gear count, a wheel spacer category): each becomes a key in Upgrades.str or UpgradeTypes.str, as a car's name does
// in Data_Car.str, since the game shows database text only by string-table keys. The same text gets one key.
static void upgrade_names() {
    Case c{"upgrade-names"};
    fs::create_directories(c.dir / "data" / "titles" / "1A96545B" / "tmp" / "Turn10Temp.scratch");
    const fs::path media = c.dir / "data" / "titles" / "1A96545B" / "tmp" / "fh2-platform" / "media";
    const fs::path layer = media / "Stripped" / "gamedbRC.slt";
    const fs::path names = c.dir / "fh2-mods" / "platform-db-layer-strings.txt";
    // the game's string tables, when the test folder has them (run_platform_test.sh), so the tables are written
    const fs::path zip    = "FH2\\Mount\\media\\Stripped\\StringTables\\EN.zip";
    const bool has_tables = present(zip);
    if (has_tables) CopyFileW(zip.c_str(), (c.dir / "FH2" / "Mount" / "media" / "Stripped" / "StringTables" / "EN.zip").c_str(), FALSE);
    const fs::path pack = c.dir / "fh2-cars" / "names-pack";
    fs::create_directories(pack / "media");
    std::ofstream{pack / "pack.ini"} << "[pack]\nname = Names pack\n\n[car NAME_Pack01]\nname = Names car\n";
    std::ofstream{pack / "NAME_Pack01.sql"}
        << "CREATE TEMP TABLE pc AS SELECT * FROM Data_Car WHERE Id = 441;\n"
           "UPDATE pc SET Id = {car:NAME_Pack01}, MediaName = 'NAME_Pack01', DisplayName = 'Names car';\n"
           "INSERT INTO Data_Car SELECT * FROM pc; DROP TABLE pc;\n"
           "INSERT OR IGNORE INTO Upgrades (id, TypeId, IsException, Name, Level, Description, IconPath, ImagePath) "
           "SELECT 294, TypeId, IsException, 'Race 7-Speed Transmission', 7, 'A race gearbox with seven gears.', IconPath, ImagePath "
           "FROM Upgrades WHERE TypeId = '15' AND Level = 3;\n"
           "INSERT OR IGNORE INTO Upgrades (id, TypeId, IsException, Name, Level, Description, IconPath, ImagePath) "
           "SELECT 295, TypeId, IsException, 'Race 8-Speed Transmission', 8, 'A race gearbox with seven gears.', IconPath, ImagePath "
           "FROM Upgrades WHERE TypeId = '15' AND Level = 3;\n"
           "INSERT OR IGNORE INTO UpgradeTypes (id, PartEnum, AreaId, IsException, DisplayOrder, EverymanUpgradeDisplayOrder, Name, "
           "Description, IconPath, ImagePath) SELECT 90, 26, AreaId, IsException, 9, -1, 'Front Track Width', "
           "'Wheel spacers for the front axle.', IconPath, ImagePath FROM UpgradeTypes WHERE id = 22;\n";
    c.launch();
    CHECK(!has(c.log, "FAILED"));
    // Upgrades.str's references start 0x7091, UpgradeTypes.str's 0xF0AF; the new keys go from 0xFF00 in each
    CHECK(q(layer, "SELECT Name FROM Upgrades WHERE id = 294") == "_&1888616192" &&
          q(layer, "SELECT Description FROM Upgrades WHERE id = 294") == "_&1888616193");
    CHECK(q(layer, "SELECT Name FROM Upgrades WHERE id = 295") == "_&1888616194" &&
          q(layer, "SELECT Description FROM Upgrades WHERE id = 295") == "_&1888616193");   // the same text: the same key
    CHECK(q(layer, "SELECT Name FROM UpgradeTypes WHERE id = 90") == "_&4038065920" &&
          q(layer, "SELECT Description FROM UpgradeTypes WHERE id = 90") == "_&4038065921");
    CHECK(q(layer, "SELECT count(*) FROM Upgrades WHERE substr(Name, 1, 2) <> '_&' OR substr(Description, 1, 2) <> '_&'") == "0");
    CHECK(has(c.log, "database: 1 car name(s) given as text get Data_Car.str keys 0xFF00-0xFF00"));
    CHECK(has(c.log, "database: 3 upgrade name(s) and description(s) given as text get Upgrades.str keys 0xFF00-0xFF02"));
    CHECK(has(c.log, "database: 2 upgrade category name(s) and description(s) given as text get UpgradeTypes.str keys 0xFF00-0xFF01"));
    CHECK(has(listed(names), "65280\tNames car\n") && has(listed(names), "upgrades.str/65280\tRace 7-Speed Transmission\n") &&
          has(listed(names), "upgrades.str/65282\tRace 8-Speed Transmission\n") &&
          has(listed(names), "upgradetypes.str/65281\tWheel spacers for the front axle.\n"));
    if (has_tables) {
        // the tables are written with the keys' text (UTF-16), in the folder's own layer
        const auto table = [&](const char* name) {
            std::error_code ec;
            for (const auto& e : fs::recursive_directory_iterator(media, ec))
                if (e.path().filename() == name) return slurp(e.path());
            return std::string{};
        };
        const auto wide = [](const char* s) {
            std::string out;
            for (; *s; ++s) out += *s, out += '\0';
            return out;
        };
        CHECK(has(c.log, "wrote Upgrades.str for ") && has(c.log, "3 names added"));
        CHECK(has(c.log, "wrote UpgradeTypes.str for ") && has(c.log, "2 names added"));
        CHECK(table("Upgrades.str").find(wide("Race 7-Speed Transmission")) != std::string::npos);
        CHECK(table("Upgrades.str").find(wide("Race Transmission")) != std::string::npos);   // the game's own still there
        CHECK(table("UpgradeTypes.str").find(wide("Front Track Width")) != std::string::npos);
        CHECK(table("Data_Car.str").find(wide("Names car")) != std::string::npos);
    }

    // The same again: the database is reused, with its keys.
    c.launch();
    CHECK(has(c.log, "database: same changes as last launch, reusing this folder's database on the temp drive"));
    CHECK(q(layer, "SELECT Name FROM Upgrades WHERE id = 294") == "_&1888616192");

    // The keys' record gone: the database is built again, not reused with names no string table has.
    fs::remove(names);
    c.launch();
    CHECK(!has(c.log, "reusing this folder's database") && has(listed(names), "upgrades.str/65280\tRace 7-Speed Transmission\n"));

    // The pack gone: the rows and the tables' keys go with it.
    std::error_code ec;
    fs::remove_all(pack, ec);
    c.launch();
    CHECK(!present(names) && !present(layer));
    if (has_tables) CHECK(has(c.log, "removed Upgrades.str overrides") && has(c.log, "removed UpgradeTypes.str overrides"));
}

// A pack that gives its cars cameras for the pictures the game renders of them for MY CARS (pack.ini's
// garage_camera_big and garage_camera_small): once the cars have their Ids, their lines are in a copy of the game's
// ThumbnailCamSettings.xml in the folder's own layer, which the game reads ahead of its own.
static void pack_cameras() {
    Case c{"garage-cameras"};
    fs::create_directories(c.dir / "data" / "titles" / "1A96545B" / "tmp" / "Turn10Temp.scratch");
    const fs::path media = c.dir / "data" / "titles" / "1A96545B" / "tmp" / "fh2-platform" / "media";
    const fs::path cams = media / "ThumbnailCamSettings.xml", game = c.dir / "FH2" / "Mount" / "media" / "ThumbnailCamSettings.xml";
    const std::string usual = "  <Thumb ordinal=\"-1\" size=\"big\" posx=\"5.691259\" posy=\"0.714395\" posz=\"-6.314502\" facex=\"-0.649602\" "
                              "facey=\"0.028570\" facez=\"0.759737\" fov=\"18.681919\" roll=\"0.000000\"/>\r\n"
                              "  <Thumb ordinal=\"441\" size=\"small\" posx=\"10.195738\" posy=\"0.446348\" posz=\"3.172843\" facex=\"-0.945910\" "
                              "facey=\"0.041978\" facez=\"-0.321702\" fov=\"11.680755\" roll=\"-0.217202\"/>\r\n";
    const std::string list = "\r\n<Thumbnails>\r\n" + usual + "</Thumbnails>";
    std::ofstream{game, std::ios::binary} << list;
    const fs::path pack = c.dir / "fh2-cars" / "cams-pack";
    fs::create_directories(pack / "media");
    const auto write_pack = [&](const char* second_small) {
        std::ofstream{pack / "pack.ini"} << "[pack]\nname = Cameras pack\n\n[car CAM_Pack01]\nname = Tall car\n"
                                            "garage_camera_big = 8.520548 1.213333 -10.089935 -0.649602 0.028570 0.759737 18.681919 0.000000\n"
                                            "garage_camera_small = 18.296740 0.873655 6.145670 -0.945910 0.041978 -0.321702 11.680755 -0.217202\n"
                                            "\n[car CAM_Pack02]\nname = Long car\n"
                                            "garage_camera_big = 14.060672, 1.670001, -15.410594, -0.649602, 0.028570, 0.759737, 18.681919, 0\n"
                                            "garage_camera_small = " << second_small << "\n";
    };
    write_pack("23.8 1.08 7.27 -0.94591");   // four numbers: no camera
    std::ofstream{pack / "CAM_Pack.sql"}
        << "CREATE TEMP TABLE pc AS SELECT * FROM Data_Car WHERE Id = 441;\n"
           "UPDATE pc SET Id = {car:CAM_Pack01}, MediaName = 'CAM_Pack01', DisplayName = 'Tall car';\n"
           "INSERT INTO Data_Car SELECT * FROM pc;\n"
           "UPDATE pc SET Id = {car:CAM_Pack02}, MediaName = 'CAM_Pack02', DisplayName = 'Long car';\n"
           "INSERT INTO Data_Car SELECT * FROM pc; DROP TABLE pc;\n";
    c.launch();
    CHECK(!has(c.log, "FAILED") && !has(c.log, "left out"));
    CHECK(has(c.log, "database: CAM_Pack01 is car 3000 from now on") && has(c.log, "database: CAM_Pack02 is car 3001 from now on"));
    const garage_cameras::Entry tall_big{3000, true, {8.520548, 1.213333, -10.089935, -0.649602, 0.02857, 0.759737, 18.681919, 0.0}};
    const garage_cameras::Entry tall_small{3000, false, {18.29674, 0.873655, 6.14567, -0.94591, 0.041978, -0.321702, 11.680755, -0.217202}};
    const garage_cameras::Entry long_big{3001, true, {14.060672, 1.670001, -15.410594, -0.649602, 0.02857, 0.759737, 18.681919, 0.0}};
    const garage_cameras::Entry long_small{3001, false, {23.804348, 1.080722, 7.278101, -0.94591, 0.041978, -0.321702, 11.680755, -0.217202}};
    const auto lines = [](std::initializer_list<garage_cameras::Entry> es) {
        std::string s;
        for (const auto& e : es) s += garage_cameras::line(e) + "\r\n";
        return s;
    };
    // the game's own lines as they were, then the pack's: the second car's small picture keeps the game's usual camera
    CHECK(slurp(cams) == "\r\n<Thumbnails>\r\n" + usual + lines({tall_big, tall_small, long_big}) + "</Thumbnails>");
    CHECK(has(c.log, "car packs: cams-pack: CAM_Pack02's garage_camera_small isn't eight numbers a camera can have"));
    CHECK(has(c.log, "ThumbnailCamSettings.xml from ") && has(c.log, " with garage cameras for 2 pack car(s)"));
    CHECK(has(c.log, "car packs:   cams-pack: CAM_Pack01 (car 3000), both pictures") &&
          has(c.log, "car packs:   cams-pack: CAM_Pack02 (car 3001), the big picture"));
    CHECK(slurp(game) == list);   // the game's own file is never written

    // The same again: nothing is written. (The database is reused; the cameras are looked at all the same.)
    c.launch();
    CHECK(has(c.log, "ThumbnailCamSettings.xml unchanged (garage cameras for 2 pack car(s))"));

    // The pack's cameras changed and nothing else: the list is written again, though the database is the same.
    write_pack("23.804348 1.080722 7.278101 -0.945910 0.041978 -0.321702 11.680755 -0.217202");
    c.launch();
    CHECK(has(c.log, "reusing this folder's database") && has(c.log, " with garage cameras for 2 pack car(s)"));
    CHECK(has(c.log, "car packs:   cams-pack: CAM_Pack02 (car 3001), both pictures"));
    const std::string both = "\r\n<Thumbnails>\r\n" + usual + lines({tall_big, tall_small, long_big, long_small}) + "</Thumbnails>";
    CHECK(slurp(cams) == both);

    // A list in the layer the platform didn't write (a mod's set_file): left as it is, and said.
    std::ofstream{cams, std::ios::binary} << list;
    c.launch();
    CHECK(has(c.log, "ThumbnailCamSettings.xml as it is: the platform didn't write it") && slurp(cams) == list);
    std::error_code ec;
    fs::remove(cams, ec);
    c.launch();
    CHECK(slurp(cams) == both);

    // The game's list unreadable: nothing of the platform's is left for the game to read in its place.
    std::ofstream{game, std::ios::binary} << "<Thumbnails>\r\n" + usual;
    c.launch();
    CHECK(has(c.log, "couldn't read the game's ThumbnailCamSettings.xml") && !present(cams));
    std::ofstream{game, std::ios::binary} << list;
    c.launch();
    CHECK(slurp(cams) == both);

    // The pack gone: the platform's list goes with it.
    fs::remove_all(pack, ec);
    c.launch();
    CHECK(!present(cams) && has(c.log, "removed the platform's ThumbnailCamSettings.xml"));
}

// The same with Extra Options: the list goes to eo-media, which the game reads ahead of everything, and stays there
// through the clean-up of that folder at each start.
static void pack_cameras_eo() {
    Case c{"garage-cameras-eo"};
    const fs::path ini = "FH2_ExtraOptions.ini";
    std::ofstream{ini} << "[Global]\r\nEnabled=1\r\n[Files]\r\nEnableMediaOverrides=1\r\n";
    const fs::path tmp = c.dir / "data" / "titles" / "1A96545B" / "tmp", mount = c.dir / "FH2" / "Mount";
    const fs::path cams = tmp / "fh2-platform" / "eo-media" / "ThumbnailCamSettings.xml";
    fs::create_directories(tmp / "Turn10Temp.scratch");
    std::ofstream{mount / "media" / "zipmanifest.xml", std::ios::binary} << "<ZipFiles>\r\n</ZipFiles>\r\n";
    const std::string usual = "  <Thumb ordinal=\"-1\" size=\"big\" posx=\"5.691259\" posy=\"0.714395\" posz=\"-6.314502\" facex=\"-0.649602\" "
                              "facey=\"0.028570\" facez=\"0.759737\" fov=\"18.681919\" roll=\"0.000000\"/>\r\n";
    const std::string list = "\r\n<Thumbnails>\r\n" + usual + "</Thumbnails>";
    std::ofstream{mount / "media" / "ThumbnailCamSettings.xml", std::ios::binary} << list;
    const fs::path pack = c.dir / "fh2-cars" / "cams-pack";
    fs::create_directories(pack / "media" / "cars");
    std::ofstream{pack / "media" / "cars" / "CAM_Pack01.zip", std::ios::binary} << std::string("PK\x05\x06", 4) + std::string(18, '\0');
    const auto write_pack = [&](bool with_cameras) {
        std::ofstream{pack / "pack.ini"} << "[pack]\nname = Cameras pack\n\n[car CAM_Pack01]\nname = Tall car\n"
                                         << (with_cameras ? "garage_camera_big = 8.520548 1.213333 -10.089935 -0.649602 0.028570 0.759737 18.681919 0.000000\n"
                                                            "garage_camera_small = 18.296740 0.873655 6.145670 -0.945910 0.041978 -0.321702 11.680755 -0.217202\n"
                                                          : "");
    };
    write_pack(true);
    std::ofstream{pack / "CAM_Pack01.sql"}
        << "CREATE TEMP TABLE pc AS SELECT * FROM Data_Car WHERE Id = 441;\n"
           "UPDATE pc SET Id = {car:CAM_Pack01}, MediaName = 'CAM_Pack01', DisplayName = 'Tall car';\n"
           "INSERT INTO Data_Car SELECT * FROM pc; DROP TABLE pc;\n";
    c.launch(L"eo");
    CHECK(!has(c.log, "FAILED"));
    CHECK(has(c.log, "car packs: 1 pack(s) in fh2-cars are read with Extra Options loaded"));
    const garage_cameras::Entry big{3000, true, {8.520548, 1.213333, -10.089935, -0.649602, 0.02857, 0.759737, 18.681919, 0.0}};
    const garage_cameras::Entry small{3000, false, {18.29674, 0.873655, 6.14567, -0.94591, 0.041978, -0.321702, 11.680755, -0.217202}};
    const std::string merged = "\r\n<Thumbnails>\r\n" + usual + garage_cameras::line(big) + "\r\n" + garage_cameras::line(small) + "\r\n</Thumbnails>";
    CHECK(slurp(cams) == merged);
    CHECK(has(c.log, "eo-media\\ThumbnailCamSettings.xml from ") && has(c.log, " with garage cameras for 1 pack car(s)"));
    CHECK(has(c.log, "car packs:   cams-pack: CAM_Pack01 (car 3000), both pictures"));
    // written before the platform says its first write is done, which is what the game's database waits for
    CHECK(c.log.find(" with garage cameras for 1 pack car(s)") < c.log.find("the platform's first write is done"));

    // Again: the folder's clean-up leaves the list, and it isn't written again.
    c.launch(L"eo");
    CHECK(!has(c.log, "removed ThumbnailCamSettings.xml") && has(c.log, "ThumbnailCamSettings.xml unchanged (garage cameras for 1 pack car(s))"));
    CHECK(slurp(cams) == merged);

    // A file of another's there under that name: eo-media is the platform's alone, so it's replaced.
    std::ofstream{cams, std::ios::binary} << list;
    c.launch(L"eo");
    CHECK(slurp(cams) == merged);

    // The pack without cameras: the list goes, and the game reads its own.
    write_pack(false);
    c.launch(L"eo");
    CHECK(!present(cams) && has(c.log, "removed the platform's ThumbnailCamSettings.xml"));
    DeleteFileW(ini.c_str());
}

// A pack whose car is of a maker the game hasn't got (a Chevron, say): the maker's row, with its name as text where the
// platform says it makes keys of them, and the car put under it. The name gets a key in List_CarMake.str, the car's
// maker name takes its maker's reference, as every car of the game's has it, and so does a car of the game's own
// whose maker name was written as text.
static void maker_names() {
    Case c{"maker-names"};
    fs::create_directories(c.dir / "data" / "titles" / "1A96545B" / "tmp" / "Turn10Temp.scratch");
    const fs::path media = c.dir / "data" / "titles" / "1A96545B" / "tmp" / "fh2-platform" / "media";
    const fs::path layer = media / "Stripped" / "gamedbRC.slt";
    const fs::path stock = c.dir / "FH2" / "Mount" / "media" / "Stripped" / "gamedbRC.slt";
    const fs::path names = c.dir / "fh2-mods" / "platform-db-layer-strings.txt";
    const fs::path zip    = "FH2\\Mount\\media\\Stripped\\StringTables\\EN.zip";
    const bool has_tables = present(zip);
    if (has_tables) CopyFileW(zip.c_str(), (c.dir / "FH2" / "Mount" / "media" / "Stripped" / "StringTables" / "EN.zip").c_str(), FALSE);
    const fs::path pack = c.dir / "fh2-cars" / "makers-pack";
    fs::create_directories(pack / "media");
    std::ofstream{pack / "pack.ini"} << "[pack]\nname = Makers pack\n\n[car MAKE_Pack01]\nname = Makers car\n";
    std::ofstream{pack / "MAKE_Pack01.sql"}
        << "CREATE TABLE IF NOT EXISTS Platform_Features (Name TEXT PRIMARY KEY);\n"
           "CREATE TEMP TABLE pc AS SELECT * FROM Data_Car WHERE Id = 441;\n"
           "UPDATE pc SET Id = {car:MAKE_Pack01}, MediaName = 'MAKE_Pack01', DisplayName = 'Makers car';\n"
           "INSERT INTO Data_Car SELECT * FROM pc; DROP TABLE pc;\n"
           // the maker only where the platform will give its name a key, and the car under it only where the row is
           "INSERT OR IGNORE INTO List_CarMake (ID, DisplayName, ManufacturerCode, CountryID, IconPath, IconPathLarge, IconPathBase, "
           "Profile) SELECT 192, 'Chevron', 'CHV', 9, 'game:\\Media\\Stripped\\RC1\\Manu_Logo_CHV.swatchbin', "
           "'game:\\Media\\Stripped\\RC1\\L_Manu_Logo_CHV.swatchbin', 'CHV', 'Chevron' "
           "WHERE EXISTS (SELECT 1 FROM Platform_Features WHERE Name = 'maker names as text');\n"
           "UPDATE Data_Car SET MakeID = 192, MakeName = 'Chevron', CountryID = 9, RegionID = 2 WHERE Id = {car:MAKE_Pack01} "
           "AND EXISTS (SELECT 1 FROM List_CarMake WHERE ID = 192 AND ManufacturerCode = 'CHV');\n"
           // one of the game's own cars with its maker's name written out
           "UPDATE Data_Car SET MakeName = 'A name as text' WHERE Id = 441;\n";
    c.launch();
    CHECK(!has(c.log, "FAILED") && !has(c.log, "left out"));
    CHECK(has(c.log, "[car pack makers-pack] database: MAKE_Pack01 is car 3000 from now on"));
    // List_CarMake.str's references start 0x3323; the new key is 0xFF00, one for the name and the profile (the same text)
    CHECK(q(layer, "SELECT DisplayName || ' ' || Profile || ' ' || ManufacturerCode || ' ' || CountryID FROM List_CarMake WHERE ID = 192") ==
          "_&857997056 _&857997056 CHV 9");
    CHECK(q(layer, "SELECT MakeID || ' ' || MakeName FROM Data_Car WHERE MediaName = 'MAKE_Pack01'") == "192 _&857997056");
    CHECK(q(layer, "SELECT MakeName FROM Data_Car WHERE Id = 441") == q(stock, "SELECT MakeName FROM Data_Car WHERE Id = 441") &&
          q(layer, "SELECT substr(MakeName, 1, 2) FROM Data_Car WHERE Id = 441") == "_&");
    // every car's maker name is its maker's, as in the game's own database
    CHECK(q(layer, "SELECT count(*) FROM Data_Car c JOIN List_CarMake m ON m.ID = c.MakeID WHERE c.MakeName <> m.DisplayName") == "0");
    CHECK(has(c.log, "database: 1 maker name(s) and profile(s) given as text get List_CarMake.str keys 0xFF00-0xFF00"));
    CHECK(has(c.log, "database: 2 car(s) whose maker name was given as text have their maker's (List_CarMake's) name"));
    CHECK(has(listed(names), "list_carmake.str/65280\tChevron\n"));
    if (has_tables) {
        const auto table = [&](const char* name) {
            std::error_code ec;
            for (const auto& e : fs::recursive_directory_iterator(media, ec))
                if (e.path().filename() == name) return slurp(e.path());
            return std::string{};
        };
        const auto wide = [](const char* s) {
            std::string out;
            for (; *s; ++s) out += *s, out += '\0';
            return out;
        };
        CHECK(has(c.log, "wrote List_CarMake.str for ") && has(c.log, "1 names added"));
        CHECK(table("List_CarMake.str").find(wide("Chevron")) != std::string::npos);
        CHECK(table("List_CarMake.str").find(wide("Ford")) != std::string::npos);   // the game's own still there
    }
    CHECK(q(layer, "SELECT count(*) FROM Platform_Features WHERE Name = 'maker names as text'") == "1");

    // The same again: the database is reused, with its maker and the key.
    c.launch();
    CHECK(has(c.log, "database: same changes as last launch, reusing this folder's database on the temp drive"));
    CHECK(q(layer, "SELECT DisplayName FROM List_CarMake WHERE ID = 192") == "_&857997056");
}

// A pack that gives its car wheel spacers, and one of the game's own cars too: rows in the two tables the platform
// makes for them before any SQL runs (src/spacers.hpp). The database gets the game's kind of rows for them, the
// options by car for the platform's hooks, and their names as string-table keys, like any name given as text.
static void spacers() {
    Case c{"spacers"};
    fs::create_directories(c.dir / "data" / "titles" / "1A96545B" / "tmp" / "Turn10Temp.scratch");
    const fs::path media = c.dir / "data" / "titles" / "1A96545B" / "tmp" / "fh2-platform" / "media";
    const fs::path layer = media / "Stripped" / "gamedbRC.slt";
    const fs::path zip    = "FH2\\Mount\\media\\Stripped\\StringTables\\EN.zip";
    const bool has_tables = present(zip);
    if (has_tables) CopyFileW(zip.c_str(), (c.dir / "FH2" / "Mount" / "media" / "Stripped" / "StringTables" / "EN.zip").c_str(), FALSE);
    const fs::path pack = c.dir / "fh2-cars" / "spacers-pack";
    fs::create_directories(pack / "media");
    std::ofstream{pack / "pack.ini"} << "[pack]\nname = Spacers pack\n\n[car SPC_Pack01]\nname = Spacers car\n";
    std::ofstream{pack / "SPC_Pack01.sql"}
        // as a pack made for older platforms too begins: the tables made where there are none, which is no error here
        << "CREATE TABLE IF NOT EXISTS Platform_Features (Name TEXT PRIMARY KEY);\n"
           "CREATE TABLE IF NOT EXISTS List_UpgradeCarBodyTrackSpacingFront (Id INTEGER PRIMARY KEY, CarBodyId INT, Spacing REAL, "
           "IsStock INT, Level INT, Price INT);\n"
           "CREATE TEMP TABLE pc AS SELECT * FROM Data_Car WHERE Id = 441;\n"
           "UPDATE pc SET Id = {car:SPC_Pack01}, MediaName = 'SPC_Pack01', DisplayName = 'Spacers car';\n"
           "INSERT INTO Data_Car SELECT * FROM pc; DROP TABLE pc;\n"
           "INSERT INTO List_UpgradeCarBody (Id, Ordinal, Level, CarBodyID, IsStock, ManufacturerID, MassDiff, Price, RequiresGraphics) "
           "VALUES ({car:SPC_Pack01} * 1000, {car:SPC_Pack01}, 0, {car:SPC_Pack01} * 1000, 1, 0, 0.0, 0, 1);\n"
           "INSERT INTO List_UpgradeEngine (Id, Ordinal, Level, EngineID, IsStock, ManufacturerID, Price, MassDiff, WeightDistDiff, "
           "DragScale, WindInstabilityScale) VALUES ({car:SPC_Pack01} * 1000, {car:SPC_Pack01}, 0, 1, 1, 0, 0, 0.0, 0.0, 1.0, 1.0);\n"
           "INSERT INTO List_UpgradeCarBodyTrackSpacingFront (Id, CarBodyId, Spacing, IsStock, Level, Price) VALUES "
           "({car:SPC_Pack01} * 1000, {car:SPC_Pack01} * 1000, 0.0, 1, 0, 0), "
           "({car:SPC_Pack01} * 1000 + 501, {car:SPC_Pack01} * 1000, 0.02, 0, 1, 100), "
           "({car:SPC_Pack01} * 1000 + 502, {car:SPC_Pack01} * 1000, 0.03, 0, 2, 200);\n"
           "INSERT INTO List_UpgradeCarBodyTrackSpacingRear (Id, CarBodyId, Spacing, IsStock, Level, Price) VALUES "
           "({car:SPC_Pack01} * 1000 + 501, {car:SPC_Pack01} * 1000, 0.035, 0, 1, 100);\n"
           // a statement without the car's Id runs on the copy the Ids are planned on too: the tables are there as well
           "INSERT INTO List_UpgradeCarBodyTrackSpacingRear (Id, CarBodyId, Spacing, IsStock, Level, Price) VALUES (441501, 441000, 0.03, 0, 1, 150);\n";
    c.launch();
    CHECK(!has(c.log, "FAILED") && !has(c.log, "left out"));
    CHECK(has(c.log, "[car pack spacers-pack] database: SPC_Pack01 is car 3000 from now on"));
    CHECK(has(c.log, "database: wheel spacers for 2 car(s), as parts under Tires & Rims (1 at the front, 2 at the rear)"));
    // the options by car, for the hooks: the pack car's three at the front and two at the rear (its own body's row
    // made there), and car 441's two at the rear
    CHECK(q(layer, "SELECT group_concat(PartId || ':' || PartEnum || ':' || Level || ':' || Price || ':' || Metres, ' ') FROM "
                   "(SELECT * FROM Platform_WheelSpacers ORDER BY PartId)") ==
          "1503000000:22:0:0:0.0 1503000501:22:1:100:0.02 1503000502:22:2:200:0.03 1600441501:42:1:150:0.03 1603000501:42:1:100:0.035 "
          "1650000441:42:0:0:0.0 1650003000:42:0:0:0.0");
    // the game's kind of rows: a part each in the two slots' tables, a category each, and an option name per Level
    CHECK(q(layer, "SELECT count(*) FROM List_UpgradeEngineRestrictorPlate WHERE Id >= 1500000000 AND EngineID = -1") == "3" &&
          q(layer, "SELECT count(*) FROM List_UpgradeMotorParts WHERE Id >= 1600000000 AND MotorID = -1") == "4");
    CHECK(q(layer, "SELECT group_concat(PartEnum || ':' || AreaId || ':' || DisplayOrder || ':' || Name || ':' || Description, ' ') FROM "
                   "(SELECT * FROM UpgradeTypes WHERE IsException = 1 AND PartEnum IN (22, 42) ORDER BY PartEnum)") ==
          "22:4:7:_&4038065920:_&4038065921 42:4:8:_&4038065922:_&4038065923");
    const std::string front = q(layer, "SELECT id FROM UpgradeTypes WHERE PartEnum = 22 AND IsException = 1");
    const std::string rear  = q(layer, "SELECT id FROM UpgradeTypes WHERE PartEnum = 42 AND IsException = 1");
    // the same name at both ends is one key; each end's descriptions are its own
    CHECK(q(layer, ("SELECT group_concat(Level || ':' || Name || ':' || Description, ' ') FROM (SELECT * FROM Upgrades WHERE TypeId = '" + front +
                    "' AND IsException = 1 ORDER BY Level)").c_str()) ==
          "0:_&1888616192:_&1888616193 1:_&1888616194:_&1888616195 2:_&1888616196:_&1888616197");
    CHECK(q(layer, ("SELECT group_concat(Level || ':' || Name || ':' || Description, ' ') FROM (SELECT * FROM Upgrades WHERE TypeId = '" + rear +
                    "' AND IsException = 1 ORDER BY Level)").c_str()) ==
          "0:_&1888616192:_&1888616198 1:_&1888616194:_&1888616199");
    CHECK(has(c.log, "database: 8 upgrade name(s) and description(s) given as text get Upgrades.str keys 0xFF00-0xFF07"));
    CHECK(has(c.log, "database: 4 upgrade category name(s) and description(s) given as text get UpgradeTypes.str keys 0xFF00-0xFF03"));
    if (has_tables) {
        const auto table = [&](const char* name) {
            std::error_code ec;
            for (const auto& e : fs::recursive_directory_iterator(media, ec))
                if (e.path().filename() == name) return slurp(e.path());
            return std::string{};
        };
        const auto wide = [](const char* s) {
            std::string out;
            for (; *s; ++s) out += *s, out += '\0';
            return out;
        };
        CHECK(table("UpgradeTypes.str").find(wide("Front Track Width")) != std::string::npos &&
              table("UpgradeTypes.str").find(wide("Rear Track Width")) != std::string::npos);
        CHECK(table("Upgrades.str").find(wide("Sport Wheel Spacers")) != std::string::npos &&
              table("Upgrades.str").find(wide("The rear wheels where the factory put them.")) != std::string::npos);
    }
    // what a pack's SQL can ask before it relies on either
    CHECK(q(layer, "SELECT group_concat(Name, ', ') FROM (SELECT Name FROM Platform_Features ORDER BY Name)") == "maker names as text, upgrade names as text, wheel spacers");
    // No game here, so no hooks: the platform says nothing of them.
    CHECK(!has(c.log, "[Wheel spacers]"));

    // The same again: the database is reused, with its rows.
    c.launch();
    CHECK(has(c.log, "database: same changes as last launch, reusing this folder's database on the temp drive"));
    CHECK(q(layer, "SELECT count(*) FROM Platform_WheelSpacers") == "7");
}

// A mod that replaces zipmanifest.xml with set_file: its own without a car pack zip, as before; refused while the
// platform writes the merged one, with a pack's zip, to the layer (which the mod's would otherwise replace).
static void zip_manifest() {
    Case c{"zip-manifest"};
    fs::create_directories(c.dir / "data" / "titles" / "1A96545B" / "tmp" / "Turn10Temp.scratch");
    const fs::path manifest = c.dir / "data" / "titles" / "1A96545B" / "tmp" / "fh2-platform" / "media" / "zipmanifest.xml";
    std::ofstream{c.dir / "FH2" / "Mount" / "media" / "zipmanifest.xml", std::ios::binary} << "<ZipFiles>\r\n</ZipFiles>\r\n";
    c.mods({"ZipTest"});
    c.launch();
    CHECK(has(c.log, "[ZipTest] zipmanifest.xml replaced") && slurp(manifest) == "<ZipFiles>\r\n</ZipFiles>\r\n");
    const fs::path cars = c.dir / "fh2-cars" / "zip-pack" / "media" / "cars";
    fs::create_directories(cars);
    std::ofstream{cars / "zip_car.zip", std::ios::binary} << std::string("PK\x05\x06", 4) + std::string(18, '\0');   // an empty zip
    c.launch();
    CHECK(has(c.log, "[ZipTest] set_file: media\\zipmanifest.xml isn't replaced: this session the platform writes it to this "
                     "Azimuth folder's own layer, with the car packs' zips (fh2-cars) added to the game's."));
    CHECK(has(c.log, "[ZipTest] zipmanifest.xml refused"));
    CHECK(has(slurp(manifest), "<Zip version=\"1\" path=\"game:\\media\\cars\\zip_car.zip\""));
}

// Whether an Azimuth folder gets its own layer, decided as the platform starts (src/car_packs.cpp, instance_layer):
// the game folder found, data\titles\1A96545B, and the tmp\Turn10Temp.scratch folder the game makes on its T:\ drive
// there, which shows that T:\ is that folder. The log says which one is missing, and the car packs why they aren't
// read; without the game folder, only the log (there's no MODS tab then, and nothing is written for the game).
static void no_layer() {
    Case c{"no-layer"};
    const fs::path titles = c.dir / "data" / "titles" / "1A96545B", away = c.dir / "FH2-away";
    fs::create_directories(c.dir / "fh2-cars" / "test-pack" / "media");
    std::ofstream{c.dir / "fh2-cars" / "test-pack" / "pack.ini"} << "[pack]\nname = Test pack\nversion = 1\n";
    c.mods({});
    c.launch();
    CHECK(has(c.log, "media overrides: this Azimuth folder has no data\\titles\\1A96545B yet (Azimuth makes it the first time the "
                     "game starts), so for this whole session the platform's files go to mediaoverride"));
    CHECK(has(c.log, "car packs: The 1 car pack(s) in fh2-cars aren't read: This Azimuth folder has no data\\titles\\1A96545B folder "
                     "yet: Azimuth makes it the first time the game starts."));
    // data\titles\1A96545B\tmp, but not the game's own folder there: as before
    fs::create_directories(titles / "tmp");
    c.launch();
    CHECK(has(c.log, "media overrides: this Azimuth folder has data\\titles\\1A96545B, but no tmp\\Turn10Temp.scratch in it (the game "
                     "makes that folder on its T:\\ drive the first time it starts), so it can't be told that the game's T:\\ is there; "
                     "for this whole session the platform's files go to mediaoverride"));
    CHECK(has(c.log, "car packs: The 1 car pack(s) in fh2-cars aren't read: This Azimuth folder has no "
                     "data\\titles\\1A96545B\\tmp\\Turn10Temp.scratch folder yet: the game makes it the first time it starts."));
    CHECK(!present(titles / "tmp" / "fh2-platform"));
    // the game folder not found: the log says so, and nothing about data\titles to the player
    fs::create_directories(titles / "tmp" / "Turn10Temp.scratch");
    fs::rename(c.dir / "FH2", away);
    c.launch();
    fs::rename(away, c.dir / "FH2");
    CHECK(has(c.log, "media overrides: the game's Mount folder wasn't found, so the platform writes nothing for the game this "
                     "session (to this Azimuth folder's own layer or anywhere else), and car packs aren't read"));
    CHECK(!has(c.log, "no data\\titles") && !has(c.log, "Turn10Temp.scratch folder yet") && !has(c.log, "car packs: The "));
    // all there: the layer, and the pack is read
    c.launch();
    CHECK(has(c.log, "media overrides: this Azimuth folder has data\\titles\\1A96545B (where Azimuth keeps the game's T:\\ drive), so "
                     "for this whole session its own files go to "));
    CHECK(!has(c.log, "car packs: The ") && has(c.log, "car packs: 1 pack(s) in "));
}

// Car packs read with Extra Options (platform 2.9.0; the chain itself is the hook test's "eo-packs" phases). Their zip
// list goes to eo-media on the game's temp drive, a folder that is the platform's alone, and is only written when it
// changes. A pack with a file that's also in mediaoverride, mediapc or a mod of Extra Options' that's turned on is
// left out whole. Their SQL isn't run in this build, so mediaoverride's database, which every Azimuth folder on the
// game folder reads, gets the mods' changes and none of the packs' rows; no engine sound is listed for a car that
// isn't in the game; and a mod can't replace zipmanifest.xml.
static void eo_packs() {
    Case c{"eo-packs"};
    const fs::path ini = "FH2_ExtraOptions.ini";
    std::ofstream{ini} << "[Global]\r\nEnabled=1\r\n[Files]\r\nEnableMediaOverrides=1\r\n";
    const fs::path tmp = c.dir / "data" / "titles" / "1A96545B" / "tmp", mount = c.dir / "FH2" / "Mount";
    const fs::path eo_media = tmp / "fh2-platform" / "eo-media", manifest = eo_media / "zipmanifest.xml";
    const fs::path synths = c.dir / "fh2-mods" / "platform-engine-synths.txt", outcome = c.dir / "fh2-mods" / "platform-eo-packs.txt";
    fs::create_directories(tmp / "Turn10Temp.scratch");
    std::ofstream{mount / "media" / "zipmanifest.xml", std::ios::binary} << "<ZipFiles>\r\n</ZipFiles>\r\n";
    const std::string zip = std::string("PK\x05\x06", 4) + std::string(18, '\0');   // an empty zip
    // Two packs with a zip each; the first adds a car with SQL.
    const fs::path a = c.dir / "fh2-cars" / "a-pack", b = c.dir / "fh2-cars" / "b-pack";
    fs::create_directories(a / "media" / "cars");
    fs::create_directories(b / "media" / "cars");
    std::ofstream{a / "media" / "cars" / "A_Car.zip", std::ios::binary} << zip;
    std::ofstream{b / "media" / "cars" / "B_Car.zip", std::ios::binary} << zip;
    std::ofstream{a / "pack.ini"} << "[pack]\nname = A pack\nversion = 1\n\n[car A_Pack01]\nname = A car\n";
    std::ofstream{a / "A_Pack01.sql"} << "CREATE TEMP TABLE pc AS SELECT * FROM Data_Car WHERE Id = 441;\n"
                                         "UPDATE pc SET Id = {car:A_Pack01}, MediaName = 'A_Pack01', DisplayName = 'A car';\n"
                                         "INSERT INTO Data_Car SELECT * FROM pc; DROP TABLE pc;\n";
    // Left in eo-media by another build or a tool, and the engine sound list from a session that had the packs' cars.
    fs::create_directories(eo_media / "Stripped");
    std::ofstream{eo_media / "Stripped" / "gamedbRC.slt"} << "stale";
    std::ofstream{eo_media / "Stripped" / "stray.bin"} << "stray";
    std::ofstream{eo_media / "stray.txt"} << "stray";
    std::ofstream{synths} << "PG_X\tPG_Y\tC:\\x\tx\ta-pack\tX\r\n";
    const auto listed_zip = [&](const char* name) {
        return has(slurp(manifest), (std::string("path=\"game:\\media\\cars\\") + name + "\"").c_str());
    };
    c.mods({"NitroTest", "ZipTest"});
    c.launch(L"eo");
    CHECK(has(c.log, "car packs: 2 pack(s) in fh2-cars are read with Extra Options loaded (version 0.6.0)"));
    CHECK(listed_zip("a_car.zip") && listed_zip("b_car.zip"));
    CHECK(has(c.log, "car packs: wrote zipmanifest.xml in T:\\fh2-platform\\eo-media\\ from "));
    CHECK(!present(eo_media / "Stripped" / "stray.bin") && !present(eo_media / "stray.txt"));
    CHECK(has(c.log, "car packs: removed stray.txt from T:\\fh2-platform\\eo-media\\: only the platform's own files go there"));
    CHECK(!present(mount / "mediaoverride" / "zipmanifest.xml") && !present(tmp / "fh2-platform" / "media"));
    CHECK(present(tmp / "fh2-platform" / "packs" / "a-pack" / "cars" / "A_Car.zip"));
    // mediaoverride's database: the mod's change, and no pack car.
    CHECK(backfire(c.T) && q(c.T, "SELECT count(*) FROM Data_Car WHERE MediaName = 'A_Pack01'") == "0");
    // eo-media's own, built over the stale file left there: the pack's car, then the mod's change; its car's name in a
    // Data_Car.str beside it; and the car isn't reported missing.
    const fs::path eo_db = eo_media / "Stripped" / "gamedbRC.slt";
    CHECK(backfire(eo_db) && q(eo_db, "SELECT count(*) FROM Data_Car WHERE MediaName = 'A_Pack01'") == "1");
    CHECK(has(c.log, "database: wrote this folder's database on the temp drive with changes from "));
    CHECK(has(c.log, "wrote Data_Car.str in T:\\fh2-platform\\eo-media\\ for "));
    CHECK(present(c.dir / "fh2-mods" / "platform-db-eo.txt") && !present(c.dir / "fh2-mods" / "platform-db-layer.txt"));
    CHECK(present(eo_media / "Stripped" / "platform-car-ids.txt"));
    CHECK(!has(c.log, "A_Pack01 (car ") && !has(c.log, "isn't in the game database this session"));
    CHECK(has(c.log, "car packs with Extra Options: the platform's first write is done; eo-media has this session's database"));
    CHECK(!present(synths));
    CHECK(has(c.log, "[ZipTest] set_file: media\\zipmanifest.xml isn't replaced: this session the platform reads the car packs in "
                     "fh2-cars with Extra Options"));
    CHECK(has(c.log, "[ZipTest] zipmanifest.xml refused"));
    CHECK(line1(outcome).rfind("on\t", 0) == 0);
    c.mods({"NitroTest"});

    // The same again: the zip list isn't written a second time.
    const Stamp written = stamp(manifest);
    c.launch(L"eo");
    CHECK(stamp(manifest) == written && has(c.log, "car packs: zipmanifest.xml in T:\\fh2-platform\\eo-media\\ unchanged (2 pack zip(s))"));
    CHECK(has(c.log, "database: same changes as last launch, reusing this folder's database on the temp drive"));
    CHECK(q(eo_db, "SELECT count(*) FROM Data_Car WHERE MediaName = 'A_Pack01'") == "1" && q(c.T, "SELECT count(*) FROM Data_Car WHERE MediaName = 'A_Pack01'") == "0");

    // A copy of a pack's zip in mediaoverride, which Extra Options has the game read ahead of the pack's folder: that
    // pack is left out whole, and the other is still read.
    fs::create_directories(mount / "mediaoverride" / "cars");
    std::ofstream{mount / "mediaoverride" / "cars" / "B_Car.zip", std::ios::binary} << zip;
    c.launch(L"eo");
    CHECK(has(c.log, "car packs: b-pack: its cars\\B_Car.zip is also in mediaoverride, which can be read instead of it with Extra "
                     "Options, so this pack is left out this session (its folder, its zips and its SQL)"));
    CHECK(listed_zip("a_car.zip") && !listed_zip("b_car.zip"));
    CHECK(has(c.log, "car packs: 1 pack(s) in fh2-cars are read with Extra Options loaded (version 0.6.0)"));
    fs::remove_all(mount / "mediaoverride" / "cars");
    // The zip's files loose in mediapc (a folder named as the zip): the same.
    fs::create_directories(mount / "mediapc" / "cars" / "B_Car");
    c.launch(L"eo");
    CHECK(has(c.log, "car packs: b-pack: its cars\\B_Car (a folder, for B_Car.zip) is also in mediapc, which can be read instead"));
    CHECK(listed_zip("a_car.zip") && !listed_zip("b_car.zip"));
    fs::remove_all(mount / "mediapc" / "cars");

    // The same car in a mod of Extra Options' own that's turned on: the pack is left out. Turned off in its
    // loadorder.txt ("#"), it isn't in the way.
    const fs::path eo_mods = c.dir / "mods" / "Forza Horizon 2";
    fs::create_directories(eo_mods / "CarMod" / "media" / "cars");
    std::ofstream{eo_mods / "CarMod" / "media" / "cars" / "a_car.zip", std::ios::binary} << zip;
    std::ofstream{eo_mods / "loadorder.txt"} << "CarMod\r\n";
    c.launch(L"eo");
    CHECK(has(c.log, "car packs: a-pack: its cars\\A_Car.zip is also in Extra Options' mod Forza Horizon 2\\CarMod, which can be read "
                     "instead of it with Extra Options, so this pack is left out this session"));
    CHECK(!listed_zip("a_car.zip") && listed_zip("b_car.zip"));
    CHECK(q(eo_db, "SELECT count(*) FROM Data_Car WHERE MediaName = 'A_Pack01'") == "0");   // its SQL isn't run: its car is gone
    CHECK(has(c.log, "A_Pack01 (car ") && has(c.log, "isn't in the game database this session"));
    // With it, a mod that's a database.json alone: the car it inserts in the packs' range is read (not the row it changes).
    fs::create_directories(eo_mods / "IdMod");
    std::ofstream{eo_mods / "IdMod" / "database.json"}
        << R"({"format_version": 2, "policy": {"id_conflicts": "nearest"}, "requires": {"records": {"Data_Car": []}}, "tables": )"
           R"({"Data_Car": {"key": ["Id"], "insert": [{"Id": 3050, "MediaName": "x"}], "update": [{"where": {"Id": 3051}}]}}})";
    std::ofstream{eo_mods / "loadorder.txt"} << "#CarMod\r\nIdMod\r\n";
    c.launch(L"eo");
    CHECK(!has(c.log, "is also in") && listed_zip("a_car.zip") && listed_zip("b_car.zip"));
    CHECK(has(c.log, "car packs: Extra Options' mod Forza Horizon 2\\IdMod adds car(s) with Id 3050; no new pack car is given one of those"));
    // And one as Extra Options 0.4 has them (mods\<mod>\media), which it turns on as it starts.
    fs::remove_all(c.dir / "mods");
    fs::create_directories(c.dir / "mods" / "OldCarMod" / "media" / "cars");
    std::ofstream{c.dir / "mods" / "OldCarMod" / "media" / "cars" / "B_Car.zip", std::ios::binary} << zip;
    c.launch(L"eo");
    CHECK(has(c.log, "car packs: b-pack: its cars\\B_Car.zip is also in Extra Options' mod OldCarMod, which can be read instead"));
    CHECK(listed_zip("a_car.zip") && !listed_zip("b_car.zip"));
    fs::remove_all(c.dir / "mods");
    // A mod of Extra Options' with a list of zips of its own, which the packs' merged one would hide: no pack is read.
    fs::create_directories(c.dir / "mods" / "ListMod" / "media");
    std::ofstream{c.dir / "mods" / "ListMod" / "media" / "zipmanifest.xml", std::ios::binary} << "<ZipFiles>\r\n</ZipFiles>\r\n";
    c.launch(L"eo");
    CHECK(has(c.log, "car packs: a-pack: Extra Options' mod ListMod has a zipmanifest.xml of its own, which the packs' merged one would "
                     "hide, so no pack is read this session"));
    CHECK(has(c.log, "car packs: every pack in fh2-cars is left out this session, so nothing is added behind Extra Options' file lookup"));
    CHECK(!present(manifest) && line1(outcome).rfind("lost\t", 0) == 0);
    fs::remove_all(c.dir / "mods");

    // Without Extra Options this folder has its own layer: the packs are read there, and the outcome with Extra
    // Options, which is last session's now, goes.
    c.launch();
    CHECK(!present(outcome) && present(tmp / "fh2-platform" / "media" / "zipmanifest.xml"));
    CHECK(q(tmp / "fh2-platform" / "media" / "Stripped" / "gamedbRC.slt", "SELECT count(*) FROM Data_Car WHERE MediaName = 'A_Pack01'") == "1");
    DeleteFileW(ini.c_str());
}

// Wheel spacers with Extra Options loaded, where the packs' cars are in eo-media's database: the spacers are made in
// that one, which the game reads, and not in mediaoverride's, which has no pack's car.
static void spacers_eo() {
    Case c{"spacers-eo"};
    const fs::path ini = "FH2_ExtraOptions.ini";
    std::ofstream{ini} << "[Global]\r\nEnabled=1\r\n[Files]\r\nEnableMediaOverrides=1\r\n";
    const fs::path tmp = c.dir / "data" / "titles" / "1A96545B" / "tmp", mount = c.dir / "FH2" / "Mount";
    const fs::path eo_db = tmp / "fh2-platform" / "eo-media" / "Stripped" / "gamedbRC.slt";
    fs::create_directories(tmp / "Turn10Temp.scratch");
    std::ofstream{mount / "media" / "zipmanifest.xml", std::ios::binary} << "<ZipFiles>\r\n</ZipFiles>\r\n";
    const fs::path pack = c.dir / "fh2-cars" / "spacers-pack";
    fs::create_directories(pack / "media" / "cars");
    std::ofstream{pack / "media" / "cars" / "SPC_Pack01.zip", std::ios::binary} << std::string("PK\x05\x06", 4) + std::string(18, '\0');
    std::ofstream{pack / "pack.ini"} << "[pack]\nname = Spacers pack\n\n[car SPC_Pack01]\nname = Spacers car\n";
    std::ofstream{pack / "SPC_Pack01.sql"}
        << "CREATE TABLE IF NOT EXISTS Platform_Features (Name TEXT PRIMARY KEY);\n"
           "CREATE TEMP TABLE pc AS SELECT * FROM Data_Car WHERE Id = 441;\n"
           "UPDATE pc SET Id = {car:SPC_Pack01}, MediaName = 'SPC_Pack01', DisplayName = 'Spacers car';\n"
           "INSERT INTO Data_Car SELECT * FROM pc; DROP TABLE pc;\n"
           "INSERT INTO List_UpgradeCarBody (Id, Ordinal, Level, CarBodyID, IsStock, ManufacturerID, MassDiff, Price, RequiresGraphics) "
           "VALUES ({car:SPC_Pack01} * 1000, {car:SPC_Pack01}, 0, {car:SPC_Pack01} * 1000, 1, 0, 0.0, 0, 1);\n"
           "INSERT INTO List_UpgradeEngine (Id, Ordinal, Level, EngineID, IsStock, ManufacturerID, Price, MassDiff, WeightDistDiff, "
           "DragScale, WindInstabilityScale) VALUES ({car:SPC_Pack01} * 1000, {car:SPC_Pack01}, 0, 1, 1, 0, 0, 0.0, 0.0, 1.0, 1.0);\n"
           "CREATE TABLE IF NOT EXISTS List_UpgradeCarBodyTrackSpacingFront (Id INTEGER PRIMARY KEY, CarBodyId INT, Spacing REAL, "
           "IsStock INT, Level INT, Price INT);\n"
           "INSERT INTO List_UpgradeCarBodyTrackSpacingFront (Id, CarBodyId, Spacing, IsStock, Level, Price) VALUES "
           "({car:SPC_Pack01} * 1000, {car:SPC_Pack01} * 1000, 0.0, 1, 0, 0), "
           "({car:SPC_Pack01} * 1000 + 1, {car:SPC_Pack01} * 1000, 0.02, 0, 1, 100), "
           "({car:SPC_Pack01} * 1000 + 2, {car:SPC_Pack01} * 1000, 0.03, 0, 2, 200);\n"
           // a name as text only where the platform says it makes keys of them
           "UPDATE Upgrades SET Name = 'Race Transmission, the pack\'\'s' WHERE id = 58 AND EXISTS "
           "(SELECT 1 FROM Platform_Features WHERE Name = 'upgrade names as text');\n";
    c.launch(L"eo");
    CHECK(!has(c.log, "FAILED"));
    CHECK(has(c.log, "car packs: 1 pack(s) in fh2-cars are read with Extra Options loaded"));
    CHECK(has(c.log, "database: wheel spacers for 1 car(s), as parts under Tires & Rims (1 at the front, 0 at the rear)"));
    CHECK(q(eo_db, "SELECT group_concat(PartId || ':' || Level || ':' || Metres, ' ') FROM (SELECT * FROM Platform_WheelSpacers ORDER BY PartId)") ==
          "1503000000:0:0.0 1503000001:1:0.02 1503000002:2:0.03");
    CHECK(q(eo_db, "SELECT count(*) FROM UpgradeTypes WHERE IsException = 1 AND PartEnum = 22") == "1" &&
          q(eo_db, "SELECT count(*) FROM List_UpgradeEngineRestrictorPlate WHERE Id >= 1500000000 AND EngineID = -1") == "3");
    CHECK(q(eo_db, "SELECT substr(Name, 1, 2) FROM Upgrades WHERE id = 58") == "_&" &&
          q(eo_db, "SELECT Name FROM Upgrades WHERE id = 58") != q(mount / "media" / "Stripped" / "gamedbRC.slt", "SELECT Name FROM Upgrades WHERE id = 58"));
    // mediaoverride's has no pack's car, so no spacers
    CHECK(!present(c.T) || q(c.T, "SELECT count(*) FROM sqlite_master WHERE name = 'Platform_WheelSpacers'") == "0");
    DeleteFileW(ini.c_str());
}

// Car packs with Extra Options loaded (platform 2.9.0): whether they're read is decided once, as the platform starts,
// and logged with why not (src/car_packs.cpp, eo_packs). The hook test's stand-in plays Extra Options (fake-eo.dll,
// with its FH2_ExtraOptions.ini beside it, in this test's folder); its own mods are in the Azimuth folder's mods folder.
static void eo_decision() {
    Case c{"eo-decision"};
    const fs::path ini = "FH2_ExtraOptions.ini";
    const fs::path scratch = c.dir / "data" / "titles" / "1A96545B" / "tmp" / "Turn10Temp.scratch";
    fs::create_directories(scratch);
    const fs::path pack = c.dir / "fh2-cars" / "test-pack";
    fs::create_directories(pack / "media");
    std::ofstream{pack / "pack.ini"} << "[pack]\nname = Test pack\nversion = 1\n";
    const fs::path synths = c.dir / "fh2-mods" / "platform-engine-synths.txt";
    c.mods({});
    const auto unread = [&](const char* why) {
        return has(c.log, (std::string("car packs: The 1 car pack(s) in fh2-cars aren't read: ") + why).c_str());
    };

    // No FH2_ExtraOptions.ini: Extra Options refuses to start. What it is goes in the log first. The engine sound list
    // from a session that read the packs goes: no pack is read now.
    DeleteFileW(ini.c_str());
    std::ofstream{synths} << "PG_X\tPG_Y\tC:\\x\tx\ttest-pack\tX\r\n";
    c.launch(L"eo");
    CHECK(has(c.log, "car packs: Extra Options is ") && has(c.log, "fake-eo.dll (version 0.6.0, PE time stamp 0x"));
    CHECK(has(c.log, "car packs: with Extra Options loaded, the 1 pack(s) in fh2-cars aren't read this session: there's no "
                     "FH2_ExtraOptions.ini next to Extra Options' winmm.dll, so it refuses to start"));
    CHECK(unread("Extra Options can't read its FH2_ExtraOptions.ini, so it doesn't start."));
    CHECK(!has(c.log, "They need Azimuth 1.0 or later"));
    CHECK(!present(synths) && has(c.log, "car packs: no pack is read this session; removed platform-engine-synths.txt"));

    // Switched off.
    std::ofstream{ini} << "[Global]\r\nEnabled=0\r\n[Files]\r\nEnableMediaOverrides=1\r\n";
    c.launch(L"eo");
    CHECK(unread("Extra Options is switched off in its FH2_ExtraOptions.ini ([Global] Enabled=0)."));

    // Its media overrides off and no mod of its own (one that its loadorder.txt turns off doesn't count): it mounts no
    // folder, so the packs' couldn't be put in front of its.
    std::ofstream{ini} << "[Global]\r\nEnabled=1\r\n[Files]\r\nEnableMediaOverrides=0\r\n";
    const fs::path eo_mods = c.dir / "mods" / "Forza Horizon 2";
    fs::create_directories(eo_mods / "SomeMod" / "media");
    std::ofstream{eo_mods / "loadorder.txt"} << "# SomeMod\r\n";
    c.launch(L"eo");
    CHECK(has(c.log, "car packs: Extra Options' media overrides are off (EnableMediaOverrides in FH2_ExtraOptions.ini), and it has 0 "
                     "mod(s) of its own with a media folder, turned on"));
    CHECK(unread("Extra Options' media overrides are off (EnableMediaOverrides=0 in FH2_ExtraOptions.ini) and it has no mods, so it "
                 "doesn't let the game read other folders."));

    // The mod turned on (or one Extra Options hasn't listed yet, as 0.4 has them): it mounts its folders, so the packs
    // can be read with it.
    std::ofstream{eo_mods / "loadorder.txt"} << "SomeMod\r\n";
    fs::create_directories(c.dir / "mods" / "OlderMod" / "media");
    c.launch(L"eo");
    CHECK(has(c.log, "it has 2 mod(s) of its own with a media folder, turned on"));
    CHECK(has(c.log, "car packs: 1 pack(s) in fh2-cars are read with Extra Options loaded (version 0.6.0)"));
    CHECK(!has(c.log, "car packs: The "));
    fs::remove_all(c.dir / "mods");

    // FH2MP in this Azimuth folder, offline: the packs are read. With a session from its launcher (online play): not.
    std::ofstream{ini} << "[Global]\r\nEnabled=1\r\n[Files]\r\nEnableMediaOverrides=1\r\n";
    fs::create_directories(c.dir / "fh2mp");
    c.launch(L"eo");
    CHECK(has(c.log, "car packs: FH2MP is in this Azimuth folder but has no session to play online with"));
    CHECK(has(c.log, "car packs: 1 pack(s) in fh2-cars are read with Extra Options loaded (version 0.6.0)"));
    const fs::path session = (fs::exists(c.dir / "data" / "bin") ? c.dir / "data" / "bin" : c.dir) / "fh2mp-session.txt";
    std::ofstream{session} << "xuid=1\ntoken=test\n";
    c.launch(L"eo");
    CHECK(unread("This game was started for online play with FH2MP. With Extra Options, car packs are only read when you play offline."));
    fs::remove(session);
    fs::remove_all(c.dir / "fh2mp");

    // No T:\ yet.
    fs::remove(scratch);
    c.launch(L"eo");
    CHECK(unread("This Azimuth folder has no data\\titles\\1A96545B\\tmp\\Turn10Temp.scratch folder yet: the game makes it the first "
                 "time it starts."));
    fs::create_directories(scratch);

    // No pack: nothing to say to the player.
    fs::remove_all(c.dir / "fh2-cars");
    c.launch(L"eo");
    CHECK(has(c.log, "car packs: Extra Options is loaded and fh2-cars has no pack, so there's nothing to read with it"));
    CHECK(!has(c.log, "car packs: The "));
    DeleteFileW(ini.c_str());
}

// An update from 2.8.0 in an Azimuth folder with its own layer (data\titles\1A96545B, with the game's
// tmp\Turn10Temp.scratch), where 2.8.0 wrote its files and string tables to mediaoverride and listed them
// without a root: the ones it listed are moved to
// fh2-mods\platform-old-overrides\mediaoverride once, before anything is written, and nothing else in mediaoverride
// is touched (another mod's file and table, another mod's database). A file that can't be moved is tried again next
// launch. Then Extra Options, which mounts mediaoverride: what the platform wrote to the layer is moved aside the
// same way, to platform-old-overrides\layer.
static void upgrade() {
    Case c{"upgrade-from-2.8.0"};
    fs::create_directories(c.dir / "data" / "titles" / "1A96545B" / "tmp" / "Turn10Temp.scratch");
    const fs::path mo = c.dir / "FH2" / "Mount" / "mediaoverride", old = c.dir / "fh2-mods" / "platform-old-overrides";
    const fs::path layer  = c.dir / "data" / "titles" / "1A96545B" / "tmp" / "fh2-platform" / "media";
    const fs::path files  = c.dir / "fh2-mods" / "platform-files.txt", tables = c.dir / "fh2-mods" / "platform-tables.txt";
    const fs::path tables_en = fs::path{"Stripped"} / "StringTables" / "EN", tables_pl = fs::path{"Stripped"} / "StringTables" / "PL";
    const auto write = [](const fs::path& f, const std::string& text) {
        fs::create_directories(f.parent_path());
        std::ofstream{f, std::ios::binary} << text;
    };
    write(mo / "UI" / "keep.xml", "2.8.0's");
    write(mo / "UI" / "gone.xml", "2.8.0's, for a mod removed since");
    write(mo / "UI" / "other.xml", "another mod's");
    write(mo / tables_en / "Main.str", "2.8.0's notice");
    write(mo / tables_pl / "Main.str", "2.8.0's notice");
    write(mo / tables_en / "AIPlayers.str", "2.8.0's names");
    write(mo / tables_en / "Other.str", "another mod's table");
    Case::put(g_traffic, c.T);
    write(files, "UI\\keep.xml\tTestMod\nUI\\gone.xml\tGoneMod\n");
    // AIPlayers.str twice, as 2.8.0 leaves it after a short session following a 2.9.0 one: its own line, then 2.9.0's
    write(tables, "AIPlayers.str\nAIPlayers.str\tlayer\nMain.str\n");
    c.mods({});

    // keep.xml is open in another program: it stays where it is, listed in both roots, and is tried again next launch
    HANDLE h = hold(mo / "UI" / "keep.xml");
    c.launch();
    CloseHandle(h);
    CHECK(slurp(mo / "UI" / "keep.xml") == "2.8.0's" && has(c.log, "files: couldn't move mediaoverride\\UI\\keep.xml"));
    CHECK(!present(mo / "UI" / "gone.xml") && slurp(old / "mediaoverride" / "UI" / "gone.xml") == "2.8.0's, for a mod removed since");
    CHECK(!present(mo / tables_en / "Main.str") && !present(mo / tables_pl / "Main.str") && !present(mo / tables_en / "AIPlayers.str"));
    CHECK(slurp(old / "mediaoverride" / tables_pl / "Main.str") == "2.8.0's notice" &&
          slurp(old / "mediaoverride" / tables_en / "AIPlayers.str") == "2.8.0's names");
    CHECK(slurp(mo / "UI" / "other.xml") == "another mod's" && slurp(mo / tables_en / "Other.str") == "another mod's table");
    CHECK(same_file(c.T, g_traffic));
    CHECK(listed(files) == "UI\\gone.xml\tGoneMod\tlayer\nUI\\keep.xml\tTestMod\tmediaoverride layer\n");
    CHECK(listed(tables) == "AIPlayers.str\tlayer\n");   // Main.str removed with the first write: no title notices here
    CHECK(has(c.log, "files: 1 file(s) the platform wrote to mediaoverride before (an older platform, or a session that wrote there) "
                     "were moved to fh2-mods\\platform-old-overrides\\mediaoverride, as this session's go to this Azimuth folder's own layer"));
    CHECK(has(c.log, "string tables: 3 table file(s) the platform wrote to mediaoverride before"));
    CHECK(has(listed(old / "moved.txt"), "\tmediaoverride\tStripped\\StringTables\\EN\\AIPlayers.str\n"));

    // Next launch: the file that was open goes too; nothing else is moved again
    c.launch();
    CHECK(!present(mo / "UI" / "keep.xml") && slurp(old / "mediaoverride" / "UI" / "keep.xml") == "2.8.0's");
    CHECK(has(c.log, "files: moved mediaoverride\\UI\\keep.xml to fh2-mods\\platform-old-overrides\\mediaoverride") &&
          !has(c.log, "string tables: "));
    CHECK(listed(files) == "UI\\gone.xml\tGoneMod\tlayer\nUI\\keep.xml\tTestMod\tlayer\n");
    c.launch();
    CHECK(!has(c.log, "platform-old-overrides"));

    // Extra Options installed: the platform's files in the layer are moved aside, and the lists say mediaoverride
    write(layer / "UI" / "keep.xml", "2.9.0's");
    write(layer / tables_en / "AIPlayers.str", "2.9.0's names");
    c.launch(L"eo");
    CHECK(has(c.log, "media overrides: Extra Options is here, so mediaoverride is left to it"));
    CHECK(!present(layer / "UI" / "keep.xml") && slurp(old / "layer" / "UI" / "keep.xml") == "2.9.0's");
    CHECK(!present(layer / tables_en / "AIPlayers.str") && slurp(old / "layer" / tables_en / "AIPlayers.str") == "2.9.0's names");
    CHECK(listed(files) == "UI\\gone.xml\tGoneMod\tmediaoverride\nUI\\keep.xml\tTestMod\tmediaoverride\n");
    CHECK(listed(tables) == "AIPlayers.str\tmediaoverride\n");
    CHECK(has(c.log, "files: 1 file(s) the platform wrote to this Azimuth folder's own layer before"));
    CHECK(slurp(mo / "UI" / "other.xml") == "another mod's" && same_file(c.T, g_traffic));
}

// A copy another install of the platform built (with the mark): built over
// from the game's own, and kept aside.
static void other_install() {
    {
        Case c{"other-install"};
        c.mods({"NitroTest", "CountTest"});
        Case::put(g_other, c.T);
        c.launch();
        CHECK(what(c.T) == "" && backfire(c.T) && xp(c.T) == xp(g_stock) + 1 && !present(c.B) && same_file(c.P, g_other));
        CHECK(has(c.log, "has the platform's mark, but isn't this install's copy; kept it as fh2-mods\\platform-db-base.previous.slt"));
    }
    {
        // Put there once no mod changes the database: kept aside, and the other mod's put back.
        Case c{"other-install-then-none"};
        c.mods({"NitroTest"});
        Case::put(g_traffic, c.T);
        c.launch();
        c.mods({});
        Case::put(g_other, c.T);
        c.launch();
        CHECK(same_file(c.T, g_traffic) && same_file(c.P, g_other) && !present(c.S));
        CHECK(has(c.log, "database: kept mediaoverride's gamedbRC.slt (it has the platform's mark, but isn't this install's copy)"));
    }
}

// FH2ML's copy, built on another mod's database that FH2ML kept: built on that.
static void fh2ml() {
    {
        Case c{"fh2ml"};
        c.mods({"NitroTest"});
        Case::put(g_fh2ml, c.T);
        const fs::path ml = c.dir / "FH2ML" / "cache";
        Case::put(g_traffic, ml / "database-base.slt");
        std::ofstream{ml / "database.txt"} << "0123456789abcdef " << stamp(c.T).size << ' ' << stamp(c.T).time << "\nSomeMod\t1 row(s) changed\n";
        c.launch();
        CHECK(has(c.log, "database: mediaoverride's gamedbRC.slt is FH2ML's copy; building over it"));
        CHECK(what(c.T) == "traffic" && backfire(c.T) && same_file(c.B, g_traffic) && !present(c.P));
        c.launch();
        CHECK(has(c.log, "database: same changes as last launch, reusing the copy"));
    }
    {
        // When the platform has kept one itself, that one is built on.
        Case c{"fh2ml-after-platform"};
        c.mods({"NitroTest"});
        Case::put(g_traffic, c.T);
        c.launch();
        Case::put(g_fh2ml, c.T);
        const fs::path ml = c.dir / "FH2ML" / "cache";
        Case::put(g_traffic2, ml / "database-base.slt");
        std::ofstream{ml / "database.txt"} << "0123456789abcdef " << stamp(c.T).size << ' ' << stamp(c.T).time << "\nSomeMod\t1 row(s) changed\n";
        c.launch();
        CHECK(what(c.T) == "traffic" && backfire(c.T) && same_file(c.B, g_traffic) && !present(c.P));
    }
}

// Files that can't be written: nothing is lost, and a later launch finishes the job.
static void failures() {
    {
        Case c{"cant-keep-a-copy"};
        c.mods({"NitroTest"});
        Case::put(g_traffic, c.T);
        fs::create_directories(c.B); // a folder where the copy goes
        c.launch();
        CHECK(same_file(c.T, g_traffic) && !present(c.S));
        CHECK(has(c.log, "database: couldn't keep a copy of another mod's gamedbRC.slt (error "));
        fs::remove(c.B);
        c.launch();
        CHECK(what(c.T) == "traffic" && backfire(c.T) && same_file(c.B, g_traffic));
    }
    // The first launch after 2.7.1, whose platform-db.txt names its copy by its
    // own date, with another mod's database installed just before (dated now).
    // platform-db.txt is put back with its date too, so the next launch doesn't
    // take that database for 2.7.1's copy, with the mod removed or still there.
    for (const bool still_on : {false, true}) {
        Case c{still_on ? "from-2.7.1-cant-keep-on" : "from-2.7.1-cant-keep"};
        c.mods({"NitroTest"});
        std::ofstream{c.S} << "0123456789abcdef\nNitroTest\t16 row(s) changed\n";
        set_time(c.S, now() - 2 * 86400 * kSecond);
        const std::string state = slurp(c.S);
        const Stamp state_date  = stamp(c.S);
        Case::put(g_traffic, c.T);
        set_time(c.T, now());
        const Stamp traffic = stamp(c.T);
        fs::create_directories(c.B); // a folder where the copy goes
        c.launch();
        CHECK(has(c.log, "database: couldn't keep a copy of another mod's gamedbRC.slt (error "));
        CHECK(slurp(c.S) == state && stamp(c.S) == state_date && same_bytes(c.T, g_traffic) && stamp(c.T) == traffic);
        fs::remove(c.B);
        if (still_on) {
            c.launch();
            CHECK(what(c.T) == "traffic" && backfire(c.T) && same_bytes(c.B, g_traffic) && stamp(c.B) == traffic);
        } else {
            c.mods({});
            c.launch();
            CHECK(same_bytes(c.T, g_traffic) && stamp(c.T) == traffic && !present(c.S));
        }
    }
    {
        Case c{"in-use"};
        c.mods({"NitroTest"});
        Case::put(g_traffic, c.T);
        HANDLE h = hold(c.T);
        c.launch();
        CloseHandle(h);
        CHECK(same_file(c.T, g_traffic) && same_file(c.B, g_traffic) && line1(c.S).ends_with(" 0 0"));
        CHECK(has(c.log, "database: couldn't write "));
        c.launch();
        CHECK(what(c.T) == "traffic" && backfire(c.T) && same_file(c.B, g_traffic));
        c.mods({});
        h = hold(c.T);
        c.launch();
        CloseHandle(h);
        CHECK(what(c.T) == "traffic" && backfire(c.T) && present(c.S) && same_file(c.B, g_traffic));
        CHECK(has(c.log, "database: couldn't put back the gamedbRC.slt another mod had in mediaoverride (error "));
        c.launch();
        CHECK(same_file(c.T, g_traffic));
    }
    {
        // The copy was never written, and the player removes the other mod's
        // database with the last mod: it isn't put back.
        Case c{"in-use-then-removed"};
        c.mods({"NitroTest"});
        Case::put(g_traffic, c.T);
        HANDLE h = hold(c.T);
        c.launch();
        CloseHandle(h);
        c.mods({});
        DeleteFileW(c.T.c_str());
        c.launch();
        CHECK(!present(c.T) && !present(c.B) && same_file(c.P, g_traffic) && !present(c.S));
    }
    {
        Case c{"in-use-no-other-mod"};
        c.mods({"NitroTest"});
        c.launch();
        c.mods({});
        HANDLE h = hold(c.T);
        c.launch();
        CloseHandle(h);
        CHECK(backfire(c.T) && present(c.S) && has(c.log, "database: couldn't remove the game database override (error "));
        c.launch();
        CHECK(!present(c.T) && !present(c.S));
    }
    {
        // The other mod's database is put back, but platform-db-base.txt can't
        // be removed: platform-db.txt stays too, and the next launch finishes.
        Case c{"cant-remove-built"};
        c.mods({"NitroTest"});
        Case::put(g_traffic, c.T);
        c.launch();
        c.mods({});
        const fs::path built = c.dir / "fh2-mods" / "platform-db-base.txt";
        HANDLE h = hold(built);
        c.launch();
        CloseHandle(h);
        CHECK(same_file(c.T, g_traffic) && present(c.S) && present(built));
        CHECK(has(c.log, "database: couldn't remove fh2-mods\\platform-db-base.txt (error "));
        c.launch();
        CHECK(same_file(c.T, g_traffic) && !present(c.S) && !present(built) && !present(c.B) && !present(c.P));
    }
    {
        Case c{"cant-move-aside"};
        c.mods({"NitroTest"});
        Case::put(g_traffic, c.T);
        c.launch();
        DeleteFileW(c.T.c_str());
        fs::create_directories(c.P);
        c.launch();
        CHECK(!present(c.T) && same_file(c.B, g_traffic));
        CHECK(has(c.log, "database: couldn't move fh2-mods\\platform-db-base.slt aside (error "));
        fs::remove(c.P);
        c.launch();
        CHECK(what(c.T) == "" && backfire(c.T) && same_file(c.P, g_traffic) && !present(c.B));
    }
    {
        Case c{"read-only"};
        c.mods({"NitroTest"});
        Case::put(g_traffic, c.T);
        SetFileAttributesW(c.T.c_str(), FILE_ATTRIBUTE_READONLY);
        c.launch();
        CHECK(what(c.T) == "traffic" && backfire(c.T) && same_file(c.B, g_traffic));
        c.mods({});
        c.launch();
        CHECK(same_file(c.T, g_traffic));
    }
}

int wmain(int argc, wchar_t** argv) {
    if (argc > 1 && std::wstring{argv[1]} == L"launch") {
        // As azimuth.exe: the platform logs "N mod(s) loaded" once the database is done. The last
        // launch's log goes first: the platform only starts a new one from its own thread, and on a
        // slow drive the old one's "mod(s) loaded" could otherwise end this launch before it starts.
        DeleteFileW(L"fh2-mods\\platform.log");
        const std::wstring how = argc > 2 ? argv[2] : L"";
        if (how == L"eo") {   // Extra Options, loaded before the platform as azimuth.exe's import is
            wchar_t eo[MAX_PATH];
            if (!GetFullPathNameW(L"..\\..\\fake-eo.dll", MAX_PATH, eo, nullptr) || !LoadLibraryW(eo)) return 4;
        }
        const HMODULE platform = LoadLibraryW(L"d3dcompiler_47.dll");
        if (!platform) return 2;
        for (int i = 0; i < 600; ++i) {
            Sleep(50);
            const std::string log = slurp(L"fh2-mods\\platform.log");
            if (!has(log, "mod(s) loaded") || (how == L"snapshot" && !has(log, "save snapshot:"))) continue;
            if (how == L"carinfo") {   // car_info through the export, into fh2-mods\car-info-test.txt
                const auto car_info = reinterpret_cast<FH2CarInfoFn>(GetProcAddress(platform, "fh2mod_car_info"));
                const auto player   = reinterpret_cast<FH2PlayerCarIdFn>(GetProcAddress(platform, "fh2mod_player_car_id"));
                if (!car_info || !player) TerminateProcess(GetCurrentProcess(), 5);
                std::ofstream out{"fh2-mods\\car-info-test.txt", std::ios::binary};
                for (const int32_t id : {3500, 3003, 3000, 441, 77777}) {
                    FH2CarInfo ci{};
                    ci.size     = sizeof ci;
                    const int r = car_info(id, &ci);
                    out << id << ' ' << r << " pack " << ci.from_pack << " source_id " << ci.source_id << " base " << ci.base_id << " key "
                        << ci.key << " game " << ci.game << " source " << ci.source << " source_media " << ci.source_media << " base "
                        << ci.base << " pack " << ci.pack << " name " << ci.name << '\n';
                }
                out << "player " << player() << '\n';
            }
            TerminateProcess(GetCurrentProcess(), 0);
        }
        TerminateProcess(GetCurrentProcess(), 3);
        return 3;
    }
    wchar_t self[MAX_PATH];
    GetModuleFileNameW(nullptr, self, MAX_PATH);
    g_self = self;
    std::error_code ec;
    fs::remove_all("db-test", ec);
    fs::create_directories(kFiles, ec);
    // The game's own, dated as shipped.
    g_stock = kFiles / "stock.slt";
    if (!CopyFileW(L"FH2\\Mount\\media\\Stripped\\gamedbRC.slt", g_stock.c_str(), FALSE)) {
        std::printf("FAIL no FH2\\Mount\\media\\Stripped\\gamedbRC.slt\n");
        return 1;
    }
    SetFileAttributesW(g_stock.c_str(), FILE_ATTRIBUTE_NORMAL);
    set_date(g_stock, 1723994054);
    const std::string cars = "INSERT INTO TrafficCars (CarId, IsLaunchChunkCar) VALUES (900001, 0), (900002, 0), (900003, 0), "
                             "(900004, 0), (900005, 0), (900006, 0), (900007, 0);";
    g_traffic  = make("traffic.slt", "traffic", cars, 1746403200);
    g_traffic2 = make("traffic2.slt", "traffic 2", cars + "INSERT INTO TrafficCars VALUES (900008, 0);", 1748736000);
    g_server   = make("server.slt", "server", "", 1751328000);
    g_server2  = make("server2.slt", "server 2", "", 1754006400);
    g_server3  = make("server3.slt", "server 3", "", 1756684800);
    g_carpack  = make("carpack.slt", "car pack", "", 1740787200);
    const std::string built = "UPDATE BackfireLevels SET BackfireLevel = 3; PRAGMA application_id = 1179136580;";
    g_other = make("other.slt", "other install", built + "UPDATE AIPlayers SET XP = XP + 1 WHERE Id = 1;", 1738368000);
    g_fh2ml = make("fh2ml.slt", "FH2ML build", built, 1738454400);
    // A server's database with the traffic mod's cars: the same size as its database.
    g_server_cars = make("server-cars.slt", "server cars", cars, 1759276800);

    // database_test.exe <case> runs that one alone (its function's name), to try a change quickly
    const std::wstring only = argc > 1 ? argv[1] : L"";
    const auto run = [&](const wchar_t* name, void (*test)()) {
        if (only.empty() || only == name) test();
    };
    run(L"player", player);
    run(L"uninstall", uninstall);
    run(L"replaced", replaced);
    run(L"deleted_with_sql", deleted_with_sql);
    run(L"game_copy", game_copy);
    run(L"all_fail", all_fail);
    run(L"from_2_7_1", from_2_7_1);
    run(L"fh2mp_copy", fh2mp_copy);
    run(L"fh2mp_other_folder", fh2mp_other_folder);
    run(L"fh2mp_coarse_dates", fh2mp_coarse_dates);
    run(L"fh2mp_near_date", fh2mp_near_date);
    run(L"fh2mp_one_list", fh2mp_one_list);
    run(L"fh2mp_copy_dated_now", fh2mp_copy_dated_now);
    run(L"fh2mp_new_database", fh2mp_new_database);
    run(L"fh2mp_after_release", fh2mp_after_release);
    run(L"fh2mp_keep", fh2mp_keep);
    run(L"fh2mp_keep_newer", fh2mp_keep_newer);
    run(L"fh2mp_copying", fh2mp_copying);
    run(L"car_pack", car_pack);
    run(L"car_ids", car_ids);
    run(L"upgrade_names", upgrade_names);
    run(L"maker_names", maker_names);
    run(L"spacers", spacers);
    run(L"pack_cameras", pack_cameras);
    run(L"zip_manifest", zip_manifest);
    run(L"no_layer", no_layer);
    run(L"eo_decision", eo_decision);
    run(L"eo_packs", eo_packs);
    run(L"spacers_eo", spacers_eo);
    run(L"pack_cameras_eo", pack_cameras_eo);
    run(L"upgrade", upgrade);
    run(L"other_install", other_install);
    run(L"fh2ml", fh2ml);
    run(L"failures", failures);

    std::printf(fails ? "\n%d FAILED\n" : "\nALL PASSED\n", fails);
    std::fflush(stdout);
    return fails;
}
