// A mod for trying the platform's menus in Fast & Furious by hand (fh2ff-mods), not part of the automated tests:
// a switch that needs a restart, a page on the ACHIEVEMENTS tile and one on FORZA HUB (Y: a message box, X:
// close_menus), a title-screen entry, and commands for open_map and fast_travel:
//   fh2mod FFFeature map
//   fh2mod FFFeature travel <x> <y> <z>
// Everything it's told goes to the log.
#include "fh2mod.h"

#include <windows.h>

#include <cstdio>
#include <string>

static const FH2ModApi* g_api;
static FH2Mod* g_mod;

static void say(const std::string& s) { g_api->log(g_mod, s.c_str()); }

static int on_button(void*, const char* page, int button) {
    static const char* const choices[] = {"Keep it", "Change it"};
    FH2MessageBox box{sizeof box};
    box.key          = "Ask";
    box.title        = "A test box";
    box.message      = "From a page on a tile.";
    box.choices      = choices;
    box.choice_count = 2;
    box.on_choose    = [](void*, const char*, uint32_t choice) { say("box: choice " + std::to_string(static_cast<int>(choice))); };
    if (button == FH2_BUTTON_Y) {
        const int shown = g_api->show_message_box(g_mod, &box);
        say(std::string("page ") + page + ": Y, box shown " + std::to_string(shown));
        return shown ? FH2_PAGE_HANDLED : FH2_PAGE_IGNORED;
    }
    if (button == FH2_BUTTON_X) {
        const int closed = g_api->close_menus(g_mod);
        say(std::string("page ") + page + ": X, close_menus " + std::to_string(closed));
        return FH2_PAGE_HANDLED;
    }
    return FH2_PAGE_IGNORED;
}

static void add_tile_page(const char* key, const char* title, const char* tile) {
    FH2Page pg{sizeof pg};
    pg.key         = key;
    pg.title       = title;
    pg.label       = title;
    pg.description = "Y: a message box. X: back to driving.";
    pg.tile        = tile;
    pg.on_select   = [](void*, const char* page, const char* row) { say(std::string("page ") + page + ": row " + row); };
    pg.on_button   = &on_button;
    say(std::string("add_page ") + key + " on " + tile + ": " + std::to_string(g_api->add_page(g_mod, &pg)));
    FH2PageRow rows[2] = {};
    for (FH2PageRow& r : rows) r.size = sizeof r;
    rows[0].key = "One";
    rows[0].label = "A row";
    rows[0].value = "1";
    rows[1].key = "Two";
    rows[1].label = "Another row";
    rows[1].value = "2";
    g_api->set_page_rows(g_mod, key, rows, 2);
}

static void command(void*, const char* name, const char* args, char* reply, size_t size) {
    int ok = 0;
    if (std::string(name) == "map") {
        ok = g_api->open_map(g_mod);
    } else {
        float at[3] = {};
        if (std::sscanf(args ? args : "", "%f %f %f", &at[0], &at[1], &at[2]) != 3) {
            std::snprintf(reply, size, "error: travel <x> <y> <z>");
            return;
        }
        ok = g_api->fast_travel(g_mod, at);
    }
    say(std::string(name) + ": " + std::to_string(ok));
    std::snprintf(reply, size, "%s: %d", name, ok);
}

FH2MOD_EXPORT int fh2mod_init(const FH2ModApi* api) {
    if (api->api_version < 13) return 1;
    g_api = api;
    FH2ModInfo info{sizeof info, "FFFeature", "0.1.0", nullptr, FH2MOD_PLATFORM_VERSION, 0};
    info.description = "Tries the platform's menus in Fast & Furious.";
    g_mod = api->register_mod(&info);
    if (!g_mod) return 1;
    say(std::string("game ") + std::to_string(api->game()) + ", FH2's 0x11F49B0 is " + std::to_string(api->game_offset(0x11F49B0)));

    FH2Setting s{sizeof s};
    s.key = "Restart";
    s.label = "A switch for the next start";
    s.description = "Changing it asks to restart when you leave.";
    s.needs_restart = 1;
    api->add_setting(g_mod, &s);

    add_tile_page("Ach", "Test achievements", "Achievements");
    // a page of its own design, so its buttons reach on_button (Y: the box, X: close_menus)
    say("set_page_xaml: " + std::to_string(api->set_page_xaml(
                                g_mod, "Ach", nullptr,
                                "<Grid x:Name=\"TestContent\"><Button x:Name=\"FirstItem\" Content=\"Y: a box. X: back to driving.\" /></Grid>",
                                "<ContentControl x:Name=\"DefaultHelpPanel\" Style=\"{StaticResource A_Style_ContentControl_DefaultButtonBar}\" />")));
    add_tile_page("Hub", "Test hub", "ForzaHub");

    FH2TitleEntry te{sizeof te};
    te.key      = "Test";
    te.label    = "FF test entry";
    te.on_press = [](void*, const char*) {
        say("title entry pressed");
        return FH2_TITLE_HANDLED;
    };
    say("add_title_entry: " + std::to_string(api->add_title_entry(g_mod, &te)));

    // with ffmod_pack.txt beside azimuth.exe, the HOME tab's title in PauseMenu.str, for a car pack's copy of it (by hand)
    if (GetFileAttributesW(L"ffmod_pack.txt") != INVALID_FILE_ATTRIBUTES)
        api->replace_string(g_mod, "PauseMenu.str", L"HOME", L"PACK HOME");
    api->add_command(g_mod, "map", "open the map", &command, nullptr);
    api->add_command(g_mod, "travel", "fast travel to <x> <y> <z>", &command, nullptr);
    return 0;
}
