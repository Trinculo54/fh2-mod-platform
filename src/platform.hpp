// Shared between the platform's source files.
#pragma once

#include "fh2mod.h"
#include "game.hpp"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

struct FH2Mod {
    std::string name, version, repo, platform_version, description;
    std::wstring wname, dll;
    bool check_updates = true;
    bool offline_only  = false;      // FH2ModInfo.offline_only (API 9)
    // Not the first mod its DLL registered (platform 2.9.0): a DLL that loads other mods registers each one, and the
    // first stands for the DLL itself. YOUR MODS lists each; the DLL's Load switches belong to the first.
    bool member = false;
    // Stopped for online play (platform 2.9.0): it had started offline, then FH2MP went online. Until
    // the game restarts its hooks are off, its text, SQL and files are out and new ones refused, and
    // its hotkeys, commands, pad layers, HUD layer calls and title-screen entries do nothing.
    // Read and written through fh2platform::stopped_online and stop_online (atomic).
    bool stopped_online = false;
    // What it has done to the game that can't be undone (kRan bits, platform 2.9.0): its hooks or byte patches went
    // in, or its game text, SQL or files were written for the game (the loader's first write, or later). Such a mod
    // is never stopped by FH2Platform.Online's going_online, only reported. Through ran_bits and note_ran (atomic).
    uint32_t ran = 0;
    // table (lower case) -> edits
    std::map<std::string, std::map<uint16_t, std::wstring>> set;
    std::map<std::string, std::map<std::wstring, std::wstring>> repl;
    // table (lower case) -> key -> (msg key, English): set_string_tr's, each language's own text (API 10)
    std::map<std::string, std::map<uint16_t, std::pair<std::string, std::wstring>>> set_tr;
    std::vector<std::string> notice; // from set_notice
    std::string update_notice;       // the platform's own title notice that a newer version is out ("" for none)
    std::vector<std::string> status; // the platform's other title notices: platform too old
    std::set<std::wstring> files;    // mediaoverride paths this mod owns (lower case)
    std::vector<std::string> sql;    // database statements, in the order given
    std::string latest;              // latest release on GitHub, once checked
};

namespace fh2platform {

// One line to platform.log; `who` is a mod name, or "" for the platform.
void log_line(const std::string& who, const std::string& text);
inline void plog(const std::string& text) { log_line("", text); }

// The loader thread, before every fh2mod_init has returned (a mod's fh2mod_init is running).
bool in_mod_init();
// An interface the platform itself offers, there before any mod starts, so a mod finds it from
// fh2mod_init on and can't publish the name. No log line.
void publish_platform_interface(const char* name, uint32_t version, const void* iface, FH2Mod* owner);

// The pad layer preview (pad_layer.cpp): FH2Platform.PadLayer v1, and its start once every fh2mod_init
// has returned.
const void* pad_interface();
FH2Mod* pad_layer_owner();
void pad_layer_start(const FH2ModApi* api);

// Base of the mapped game exe (the running game's, game.hpp), or nullptr (always, once Azimuth has started another
// game).
void* find_game();
// Base of that game's exe if it's mapped anywhere, not kept (the title gate's search before the game is known).
void* find_game_image(const GameInfo& g);
// One function of the platform's own to run as the game's code is found ready, before any mod's wait_for_code returns
// (hooks.cpp): hooks it makes go in ahead of the mods'. Set it before the game is mapped.
void set_early_hooks(void (*fn)(void* game));
// API 14's at_code_ready: a mod's fn, called on the code-ready thread after the platform's early hooks (0: too late).
int api_at_code_ready(FH2Mod* m, void (*fn)(void* game, void* user), void* user);
// Copies n bytes, false if any of them can't be read or written; dst may then hold part of the copy,
// so don't use it. For memory that can change under the platform: the game's image while Azimuth
// maps it, or a region freed after VirtualQuery.
bool safe_copy(void* dst, const void* src, std::size_t n);

// titles.cpp: which game Azimuth started. Azimuth 1.0.1 runs several Forza games, all from a
// forza_durango_release_final.exe mapped at 0x140000000 (platform 2.8.0).
enum class Launched { not_yet, fh2, other };
Launched launched_game();
const char* launched_game_name(); // the other game, for a log line or crash report ("" until then)
// A game other than FH2 that Azimuth's command line starts straight away (--skip-launcher, or
// --game=DIR), with how it was told, for the log; "" for FH2, or when the launcher shows first.
// When it's another game, launched_game() says so from then on.
std::string other_game_on_command_line();
std::filesystem::path command_line_game_folder(); // --game=DIR, else empty
bool holds_game_exe(const std::filesystem::path& folder); // the running game's exe, in its Mount folder or itself
// The other game's name when `p` is in a game exe mapped at 0x140000000 that isn't the running
// game's (FH2's 24 Nov 2015 one, or Fast & Furious's), else "". Nothing is hooked or patched there.
std::string other_game_at(const void* p);
// Watches for Azimuth mapping the game, says in platform.log which one it is, and then calls
// `fh2` or `other` on its own thread.
void watch_launched_game(std::function<void()> fh2, std::function<void()> other);
// The title gate: in an Azimuth folder set up for another game besides FH2, waits for the launcher's pick before
// any mod is loaded, and holds Azimuth at FH2's start until `mods_ready` (an event) is set. False when the pick is
// another game: load nothing. True straight away where the gate doesn't apply (titles.cpp says when).
bool wait_for_launcher_pick(void* mods_ready);
// While the title gate waits: platform.log is fh2-mods\platform.log until the pick, as before games had their own
// mods folders, so this session's log is there even if the launcher is closed without a pick (platform.cpp).
void open_early_log();

std::filesystem::path azimuth_dir();
std::filesystem::path game_mount(); // empty if not found

// files.cpp: file overrides in Extra Options' mediaoverride folder.
int set_file(FH2Mod* mod, const char* media_path, const void* data, std::size_t size);
// set_file as mods call it (the API): the platform's own UI files (xaml_safety.hpp) are refused, with a log line.
int mod_set_file(FH2Mod* mod, const char* media_path, const void* data, std::size_t size);
void clear_file(FH2Mod* mod, const char* media_path);
// Removes overrides from earlier launches that no mod owns now.
void clean_leftover_files(const std::vector<FH2Mod*>& mods);
// Removes one override from an earlier launch now, if no mod replaces it this time.
void remove_leftover_file(const char* media_path);

// media_overrides.cpp: mounts mediaoverride and mediapc itself when Extra Options isn't loaded, and with Extra
// Options, the car packs behind its file lookup (eo_packs).
void start_media_overrides();
// Fast & Furious's exe on disk has the tracks path media_overrides.cpp fixes in memory, so its T:\ layer can be used.
bool ff_track_path_known();

// car_packs.cpp: this Azimuth folder's own media layer, and car packs.
struct CarPack {
    std::string name;                         // its folder's name in fh2-cars
    std::filesystem::path root, media, mirror; // fh2-cars\<name>, its media folder, its copy on the temp drive
    std::vector<std::string> sql;             // its *.sql files' text, by file name (database.cpp runs them)
    std::string title, version;               // pack.ini's [pack] name and version
    std::vector<std::string> cars;            // the cars it adds: pack.ini's [car <media name>] sections
    std::vector<std::string> car_names;       // and each one's name= there ("" for none), for the MODS tab
    std::vector<std::string> wanted_ids;      // and its id= ("" for none): the Id it asks for (car_ids.cpp)
    std::vector<std::string> games;           // and the game it comes from, by its source= and fh6= (pack_car_game)
    // and, for car_info (car_info.hpp): its base= (the FH2 car it was built on), fh6= (its media name in the game it came
    // from), source= as written, and source_id= (its Id there: "" for none)
    std::vector<std::string> bases, source_media, sources, source_ids;
    // A car's engine sound of its own (pack.ini's [car] engine_sound, engine_sound_base, engine_synth): the pack's SQL
    // names the stock engine_sound_base (the game finds events only under stock names); the platform links that bank
    // under engine_sound, and an engine sound mod (SynthWrapper) told about it in fh2-mods\platform-engine-synths.txt
    // renames the car's engine to engine_sound when it can play it.
    struct EngineSound {
        std::string car, sound, base, synth; // media name; PG_ bank names without "PG_"; .synth file under the pack
    };
    std::vector<EngineSound> engine_sounds;
    // A car's cameras for the pictures the game renders of it for MY CARS (pack.ini's [car] garage_camera_big and
    // garage_camera_small: posx posy posz facex facey facez fov roll, garage_cameras.hpp). Once the car has its Id they
    // go into the game's list of thumbnail cameras (write_garage_cameras); without them it gets the game's usual one.
    struct GarageCamera {
        std::string car;                     // media name
        std::array<double, 8> big{}, small{};
        bool has_big = false, has_small = false;
    };
    std::vector<GarageCamera> garage_cameras;
    // Left out whole this session (with Extra Options: a file of it is also somewhere Extra Options has the game read
    // ahead of the packs): not mounted, no zip lines, no SQL. Its row says why (car_pack_problem).
    bool left_out = false;
};
// <Azimuth>\data\titles\1A96545B\tmp, the folder Azimuth gives the game as its T:\ drive.
std::filesystem::path temp_drive();
// How the game spells a folder under temp_drive(): "T:\...\".
std::string temp_drive_spelling(const std::filesystem::path& folder);
std::filesystem::path instance_media(); // temp_drive()\fh2-platform\media
// fh2-mods\platform-engine-synths.txt: the car packs' own engine sounds (car_packs.cpp).
void write_engine_synths();
// The platform mounts its own folders (no Extra Options, Azimuth 1.0 or later): what it writes goes
// to instance_media(), which only this Azimuth folder's game sees. Decided once, as the platform starts: the game
// folder found, no Extra Options, and temp_drive()\Turn10Temp.scratch there (the game makes it on its T:\ drive).
bool instance_layer();
// Why instance_layer() is false, decided with it: the first of those it didn't find (none when it's true).
// fast_furious: Fast & Furious enumerates a path Azimuth refuses on T:\ ("tracks\ + trackName + \TriggerZones\..."); the
// platform fixes it in memory (media_overrides.cpp), and only where its exe isn't as expected do its files go to its own
// game folder's mediaoverride (platform 2.10.0).
enum class NoLayer { none, no_game, extra_options, no_titles, no_scratch, fast_furious };
NoLayer instance_layer_missing();
// Car packs with Extra Options loaded (platform 2.9.0): the platform reads fh2-cars itself and chains its file lookup
// behind Extra Options' (media_overrides.cpp). Decided once, as the platform starts, and logged with its reason: Extra
// Options found by its export (not only expected, under Wine), its FH2_ExtraOptions.ini there and not saying [Global]
// Enabled=0, its media overrides on or a mod of its own there (without either it mounts nothing), its status not
// already final ("REFUSED" or "DISABLED"), the game's Mount folder known, T:\ there (instance_layer's checks), no
// session of FH2MP's to play online with, and a pack in fh2-cars.
bool eo_packs();
// The car Ids in the packs' range that Extra Options' own turned-on mods insert (their database.json), for car_ids::plan.
namespace car_ids { struct Reserved; }
std::map<int64_t, car_ids::Reserved> eo_mod_car_ids();
// Why not, while Extra Options is loaded and eo_packs() is false: a message from later(), or "" when there's nothing
// to tell the player (no pack in fh2-cars, no game folder).
std::string eo_packs_off_reason();
// Car packs are read this session: in this folder's own layer, or with Extra Options.
bool car_packs_mountable();
// temp_drive()\fh2-platform\eo-media: with Extra Options, the folder mounted ahead of every other, which holds the
// packs' merged zipmanifest.xml. The platform owns it outright: anything else in it is removed at start.
std::filesystem::path eo_media();
// With Extra Options, once the packs were read: they aren't in the game this session after all (`why`: a message from
// later()). Each pack's row says so in red, over any other problem it had, and the log and fh2-mods\platform-eo-packs.txt
// say why. The first reason given is kept. Any thread of the platform's own: it writes a file, which can take a
// moment, so never from a game thread (media_overrides.cpp hands its reasons to its watcher).
void car_packs_lost(const std::string& why);
bool eo_packs_lost();
// (database.cpp) After that: the recorded cars are looked for again, in the database the game reads without the packs.
void recheck_recorded_cars();
// (media_overrides.cpp) The platform's first write is done: eo-media's database and car names are this session's.
// Until then the game is told eo-media has neither; if it asks for one before, the packs are lost for the session.
void eo_overlay_ready();
// fh2-mods\platform-eo-packs.txt, this session's outcome with Extra Options: "on" (read; the game hasn't looked
// anything up yet), "in" (their folders are ahead of Extra Options') or "lost", a tab, and why or how in English.
// Written as it's known; "" removes it (a session where the packs aren't read with Extra Options). Once lost, it
// stays so.
void note_eo_packs_outcome(const std::string& outcome, const std::string& why);
// Where overrides are written: instance_media(), else the game's mediaoverride.
std::filesystem::path override_root();
// The two places the platform writes files for the game (its roots): mediaoverride, and this Azimuth folder's own
// layer. From 2.9.0 a line of fh2-mods\platform-files.txt or platform-tables.txt ends in the roots its file is in
// ("mediaoverride", "layer", or both); a line without them is from 2.8.0 or older (which wrote mediaoverride) or a
// 2.9.0 test build (which may have written the layer), so it counts as both.
enum : unsigned { kRootOverride = 1, kRootLayer = 2, kRootBoth = 3 };
unsigned current_root();                                // this session's (instance_layer)
std::filesystem::path root_folder(unsigned root);       // one root's folder
std::string root_names(unsigned roots);                 // as a manifest line ends
std::string root_shown(unsigned root);                  // one root, for the log
unsigned parse_roots(const std::string& text);          // the reverse; kRootBoth when it names none
// At start, before anything is written: the platform's own files (platform-files.txt) and string tables
// (platform-tables.txt) in the root this session doesn't write to (what 2.8.0 left in mediaoverride, or a
// session with the other root), moved into fh2-mods\platform-old-overrides\<root>\, keeping their paths.
// Nothing the manifests don't list is touched. files.cpp; the tables' part is move_old_tables (platform.cpp).
void move_old_overrides();
void move_old_tables();
// Moves the platform's copy of `rel` (relative to the root's folder) to fh2-mods\platform-old-overrides\<root>\rel,
// and lists it in moved.txt there: 1 moved, 0 nothing there, -1 couldn't be moved (`error` says why).
int move_old_override(unsigned root, const std::filesystem::path& rel, std::string& error);
const std::vector<CarPack>& car_packs();
// Finds the packs, puts their files on the temp drive, and writes the merged zipmanifest.xml to
// instance_media(), or with Extra Options to eo_media(). Their SQL goes into the database with the mods'
// (apply_database) in the layer; with Extra Options it isn't run yet.
void prepare_car_packs();
// That merged zipmanifest.xml is the platform's this session (a pack has zips): set_file refuses a mod's.
bool car_packs_manifest();
// The layer's audio\fmodanthem\durango\MasterBank.strings.bank is the platform's this session, with the paths of the packs'
// own engine sound banks added: set_file refuses a mod's.
bool car_packs_sound_strings();
// Once a pack's cars have their Ids (database.cpp): the part Ids of their own that their carbins
// name (<car>.part-ids.txt), set in their zips on the temp drive.
void place_car_ids(const CarPack& pack, const std::vector<std::pair<std::string, int64_t>>& cars);
// Once the packs' cars have their Ids (database.cpp, with every pack's cars that got one; before the game is given its
// database, which it opens before it reads the cameras): the game's ThumbnailCamSettings.xml with the cars' garage
// cameras added, written to instance_media(), or with Extra Options to eo_media(). With no camera to add, the copy the
// platform wrote before goes.
void write_garage_cameras(const std::vector<std::pair<std::string, int64_t>>& cars);
// When the packs in fh2-cars aren't read (no layer, and not with Extra Options): says so (with `why`) when there are
// any, and removes fh2-mods\platform-engine-synths.txt.
void car_packs_unavailable(const std::string& why);   // why: a sentence, as a message from later() (text.hpp)
// Why the packs in fh2-cars aren't read this session (for the MODS tab), or "".
std::string car_packs_unread();
std::string car_packs_unread_why();                 // and only the reason given to car_packs_unavailable
// Why a pack (by folder name) isn't working this session, or "": the first reason given.
void note_car_pack_problem(const std::string& pack, const std::string& why);   // why: a message from later() (text.hpp)
std::string car_pack_problem(const std::string& pack);

// database.cpp: SQL patches applied to a copy of the game database.
void apply_database(const std::vector<FH2Mod*>& mods);
// The keys the database's names have that a pack or mod gave as text, with their text, by string table (its file
// name in lower case: "data_car.str" for car names, "upgrades.str" and "upgradetypes.str" for upgrades' and their
// categories' names and descriptions, "carbuckets.str" for the Modded category's name, a message from later() in each
// language's words, and the games' categories' names). The string tables are written with them. A table with none isn't listed.
using TableStrings = std::map<std::string, std::map<uint16_t, std::wstring>>;
TableStrings database_strings();
// The same for eo-media's database (with Extra Options and car packs): its tables are written beside it.
TableStrings eo_database_strings();
// Those tables: {file name in lower case, as it's written}.
inline constexpr std::pair<const char*, const char*> kDatabaseStringTables[] = {
    {"data_car.str", "Data_Car.str"}, {"upgrades.str", "Upgrades.str"}, {"upgradetypes.str", "UpgradeTypes.str"},
    {"list_carmake.str", "List_CarMake.str"}, {"carbuckets.str", "CarBuckets.str"}};
// Whether the database the game reads this session has the Modded category, with the packs' cars in it (car_buckets.hpp),
// from the last build: the category filter is hooked.
bool modded_bucket();
// The categories the platform made, Modded and each game's: each one's Id and its cars' Ids, in order (none without
// Modded). The filter shows one when a car of its is in a list.
struct ModdedCars {
    int bucket = 0;
    std::vector<int> cars;
};
std::vector<ModdedCars> modded_cars();
// What in a car pack's (by folder name) or a mod's (by name) SQL could clash with car packs' cars, from
// the last build, or "": rows by an Id car packs' cars are given (3000 to 8999), a pack's car its
// SQL never gives as {car:...}, or one that can't have the Id its pack.ini asks for (so saves from
// other installs don't show it). Only looked for while a pack adds cars. For the MODS tab.
std::string car_pack_sql_warning(const std::string& pack);
std::string mod_sql_warning(const std::string& mod);
// Cars fh2-mods\platform-car-ids.txt records (a save may have them) that the database the game reads this session
// doesn't have: whether a pack's (by folder name) are, or those of the packs that aren't read (car_packs_unread), and
// the title screen's lines saying so (messages from later()), from the last build. The first session one goes
// missing, the saves are copied first (platform_save_snapshot).
bool car_pack_cars_missing(const std::string& pack);
bool unread_cars_missing();
std::vector<std::string> car_pack_title_lines();
// Where the database the game reads comes from, for the database guards (db_guards.hpp): the files as they are
// now, told apart as apply_database tells them.
struct DbFacts;
DbFacts database_facts();
// The cars in that database whose powertrain isn't in its Powertrains table, as "MEDIANAME (Id)" (db_guards.hpp's
// query), or none when there are none or it can't be read.
std::vector<std::string> cars_without_powertrain();

// hooks.cpp: the hook API, and what crash reports say about hooks.
// The folder of Extra Options' winmm.dll if it's loaded, else empty. Extra Options is recognised
// by its Fh2TweaksStatus export, looked for in every loaded DLL, not by the name winmm.dll: it
// loads the system's own winmm.dll as well, and Wine and Proton load their own winmm.dll instead
// of the one beside azimuth.exe unless told otherwise (WINEDLLOVERRIDES="winmm=n,b"), and still
// report that file's path for it.
std::filesystem::path extra_options_dir();
// That DLL itself (its HMODULE), or nullptr.
void* extra_options_module();
// What's known about it without importing anything (platform 2.9.0, car packs with Extra Options): its file, where its
// image is in memory (from its PE header), its version (the "Forza Horizon 2 Extra Options x.y.z" in its image; "" when
// it has none), its PE TimeDateStamp and its file's size. All empty when it isn't loaded.
struct ExtraOptionsFacts {
    std::filesystem::path module;
    uintptr_t lo = 0, hi = 0;
    std::string version;
    uint32_t timestamp = 0;
    uint64_t file_size = 0;
};
ExtraOptionsFacts extra_options_facts();
// Its status now, as its Fh2TweaksStatus export gives it: "Not initialized" and "Waiting for Azimuth to prepare the
// loaded game." before the game is mapped, then "OK: ...", "REFUSED: ...", "DISABLED: ..." or "INACTIVE: ...".
// "" when it isn't loaded.
std::string extra_options_status();
// Under Wine or Proton, when the list of loaded DLLs can't be read, so whether Extra Options is
// loaded can't be told: whether its winmm.dll is next to azimuth.exe and Wine is set to load it
// rather than its own (WINEDLLOVERRIDES, or winecfg's DLL overrides). It then counts as loaded:
// mounting mediaoverride under it would make it refuse all of its patches. Worked out once.
// False whenever the list can be read, and always on Windows.
bool extra_options_expected();
// Whether FH2_ExtraOptions.log next to azimuth.exe was written this launch: Extra Options rewrites
// it every time it starts.
bool extra_options_log_is_new();
// How long after the game is mapped Extra Options can still be waited for: it patches the game
// right away.
inline constexpr unsigned long long kExtraOptionsTimeoutMs = 20000;
void fill_hook_api(FH2ModApi& api);
bool hook_at(const void* p, char* out, std::size_t n); // p is in a hook's trampoline or stub
// A function hook made through the platform (a mod's hook_function, or the platform's own) starts at p: its first bytes
// in memory are the hook's jump, and the platform's own hook there chains with it.
bool function_hooked_at(const void* p);
// api->game or game_offset was called from `caller` (a return address): that DLL knows which game runs, so in
// Fast & Furious its hooks and patches in the game are let through (hooks.cpp's made_for_fh2).
void note_asked_game(const void* caller);
// Whether the exe on disk holds `expect` at game address p, n <= 256 bytes (the HUD layer's code checks): FH2's code
// as `expect` gives it, or in Fast & Furious the same instructions reaching their own addresses (game_code_like).
bool disk_bytes_equal(const void* p, const void* expect, std::size_t n);
// The same for data, byte for byte in either game: a string, a vtable slot (with game_pointer's value in F&F).
bool disk_data_equal(const void* p, const void* expect, std::size_t n);
bool disk_image_readable();   // the exe on disk could be opened for disk_bytes_equal
int hook_count();
const char* hook_line(int i, bool* enabled);

// settings.cpp: rows on each mod's page under Pause > MODS > YOUR MODS (API 4).
int settings_add(FH2Mod* mod, const FH2Setting* setting);
void settings_mark_hotkey(FH2Mod* mod, const char* key);   // hotkeys.cpp: that row is a hotkey's
int settings_get(FH2Mod* mod, const char* key);
void settings_set(FH2Mod* mod, const char* key, int value);
float settings_get_slider(FH2Mod* mod, const char* key);
void settings_set_slider(FH2Mod* mod, const char* key, float value);
// "fh2mod Platform ui set" (Developer=1): the platform's Mod pop-ups or Tips row, or a mod's Pop-ups row (`which`:
// ModPopups, Tips or the mod's name), changed as the player would. Returns the command's reply.
std::string settings_player_set(const std::string& which, bool on);
// A row's text, in the game's language (API 10): settings_set_text for the platform's own calls for a mod's rows,
// api_set_setting_text for the mod's (set_setting_text), which logs the first change of each row in a session.
int settings_set_text(FH2Mod* mod, const char* key, const char* label, const char* description, const char* const* choices,
                      uint32_t choice_count);
int api_set_setting_text(FH2Mod* mod, const char* key, const char* label, const char* description, const char* const* choices,
                         uint32_t choice_count);
// Pages of the mods' own (API 8).
int pages_add(FH2Mod* mod, const FH2Page* page);
int pages_set_rows(FH2Mod* mod, const char* page_key, const FH2PageRow* rows, uint32_t count);
int pages_set_xaml(FH2Mod* mod, const char* page_key, const char* resources, const char* content, const char* help);
int pages_get_slot(FH2Mod* mod, const char* page_key, int slot);
int pages_set_slot(FH2Mod* mod, const char* page_key, int slot, int value);
int pages_focus(FH2Mod* mod, const char* page_key, const char* name);
int pages_set_tile_text(FH2Mod* mod, const char* page_key, const char* text);
int pages_set_tile_colors(FH2Mod* mod, const char* page_key, uint32_t background, uint32_t text);
// The UI templates on the mods' pages (API 10): their help bar and hint line, and the game's message box from their
// page, setting and title-screen callbacks.
int pages_set_help(FH2Mod* mod, const char* page_key, const FH2Prompt* prompts, uint32_t count);
int pages_set_hints(FH2Mod* mod, const char* page_key, const char* const* texts, uint32_t count);
int pages_show_hint(FH2Mod* mod, const char* page_key, int index, uint32_t kind);
// Page texts (API 11): a mod's text for a game page it set with set_file, {Binding FH2Mod_Text_<name>}; and its refresh.
int pages_add_text(FH2Mod* mod, const char* name, FH2PageTextFn get, void* user);
void pages_text_changed(FH2Mod* mod, const char* name, void* page);
int pages_close_menus(FH2Mod* mod);
int pages_set_tile_icon(FH2Mod* mod, const char* page_key, const char* icon);
int pages_open_map(FH2Mod* mod);
int pages_fast_travel(FH2Mod* mod, const float* at);
int settings_show_box(FH2Mod* mod, const FH2MessageBox* box);
// Title-screen entries (API 9).
int title_add(FH2Mod* mod, const FH2TitleEntry* entry);
const char* title_started_by(FH2Mod* mod);
// After every fh2mod_init: writes the pages and hooks the game if any mod added a row.
void settings_start(const FH2ModApi* api);
void settings_game_language();   // l10n.cpp: the game picked its language: the HUD page again if it was written in another

// The MODS tab (platform 2.5.0): every mod in fh2-mods, loaded or turned off there.
struct ModEntry {
    std::wstring dll;                 // file name in fh2-mods
    std::string name, version, description, repo;
    bool enabled = true;              // loaded this time (false: turned off on the MODS tab)
    std::string problem;              // why it didn't load or start ("" if it did)
    bool platform_mod = false;        // has fh2mod_init (an old-style mod doesn't register)
    FH2Mod* mod = nullptr;            // when loaded and registered
    bool offline_only = false;        // its author says it shouldn't run online (FH2ModInfo.offline_only)
    bool loads_online = true;         // loaded when playing online (the player's choice, else !offline_only)
    bool online_off = false;          // not running this time because the game is online (FH2MP)
    bool fresh = false;               // new in fh2-mods since the last launch (platform-mods.txt didn't list it);
                                      // the seen store's mod.new keeps it (a second start in one launch sees false)
    // A DLL that registers more than one mod (a loader of other mods, platform 2.9.0) has an entry for each: its own
    // first, then its members in the order they registered. A member has its loader's name here; `enabled` and `dll`
    // are the DLL's, and it has no Load switch of its own.
    std::string host;
    std::string key;                  // what the seen store, platform-popups.ini and platform-mods.txt know it by: the
                                      // DLL's file name, or "<DLL>|<Name>" for a member
};
// In load order, turned-off ones included, each DLL's members straight after it. The first call also puts what's new in the seen store (first, mod.new).
std::vector<ModEntry> mod_entries();
// Whether fh2-mods\platform-mods.txt was there when this launch started: false on a first launch.
bool mods_list_existed();
// The platform's own lines on the title screen, in English (each language's Main.str gets them in its own
// words), kept in fh2-mods\platform-title.txt; none takes them away. Written from settings_start, after the first
// write of the tables.
void set_platform_notice(const std::vector<std::string>& english_lines);
// fh2-mods\platform-disabled.txt: the DLLs the MODS tab turned off (lower case).
std::set<std::wstring> disabled_mods();
void set_mod_enabled(const std::wstring& dll, bool on);
// Online play (platform 2.8.0): FH2MP is on and has a session to play online with. Decided before
// the mods load; from 2.9.0 it can also turn true later (FH2MP's session found once it has started,
// or FH2MP saying it's going online), never back.
bool playing_online();
// FH2MP's launcher left a session to play online with (its file, or FH2MP_TOKEN): `why` for the log. Whether or not
// FH2MP is in fh2-mods; usable before the mods load.
bool fh2mp_has_session(std::string* why);
// (media_overrides.cpp) The game went online after the platform had started: with Extra Options, the packs are lost.
void eo_packs_went_online();
bool fh2mp_installed();              // FH2MP is in fh2-mods (turned on or not), as FH2MP.dll or under another name
// That entry is FH2MP itself (it always loads online): FH2MP.dll, or the DLL FH2MP registered from. A
// mod that only registers under the name FH2MP isn't.
bool is_fh2mp(const ModEntry& e);
// FH2Mod::stopped_online, from any thread.
inline bool stopped_online(const FH2Mod* m) {
    return m && std::atomic_ref<bool>(const_cast<FH2Mod*>(m)->stopped_online).load();
}
inline void stop_online(FH2Mod* m) { std::atomic_ref<bool>(m->stopped_online).store(true); }
// FH2Mod::ran, from any thread.
constexpr uint32_t kRanHooks = 1;   // a hook or byte patch of its went in (hooks.cpp's switch_hooks)
constexpr uint32_t kRanEdits = 2;   // its game text, SQL or files were written for the game
inline uint32_t ran_bits(const FH2Mod* m) { return m ? std::atomic_ref<uint32_t>(const_cast<FH2Mod*>(m)->ran).load() : 0; }
inline void note_ran(FH2Mod* m, uint32_t bits) {
    if (m) std::atomic_ref<uint32_t>(m->ran).fetch_or(bits);
}
// The loader has begun its first write of the string tables and the database: a mod's text, SQL and files from then
// on are the game's (kRanEdits). Any thread.
bool first_write_begun();
// files.cpp: whether the mod has files of its own in place (set_file).
bool owns_files(FH2Mod* mod);
// `f` with no hook switched (hooks.cpp) or file set (files.cpp) meanwhile, for FH2Platform.Online's going_online:
// whether a mod has run, and stopping it if it hasn't, as one step. Taken after the platform's own lock, never
// before it.
bool hooks_locked(const std::function<bool()>& f);
bool files_locked(const std::function<bool()>& f);
// fh2-mods\platform-online.txt: the player's choice per DLL, "Load when playing online".
void set_mod_online(const std::wstring& dll, bool on);
// The latest release of a mod on GitHub, once checked ("" before that, or if unknown).
std::string latest_known(const FH2Mod* m);
// A mod's description now: set_mod_description's, or FH2ModInfo's in the game's language (its
// catalogue's "mod.description", API 10).
std::string mod_description(FH2Mod* m);

// session.cpp: this run of the game (API 9). start_session makes the id and opens the copy of
// platform.log that fh2-mods\platform-logs keeps; session_line is platform.log's line about it.
FILE* start_session();
std::string session_line();
const char* session_id();
const wchar_t* session_log_path(FH2Mod* mod, const wchar_t* folder, uint32_t keep);
// fh2-mods\platform-session.json: rewritten as the mods load and the command pipe starts, and
// marked crashed (with the report's name, relative to fh2-mods) by the crash handler.
void write_session_status();
void set_session_pipe(const std::string& name);
void write_session_crashed(const wchar_t* fh2mods_dir, const char* report);
// Copies of the saves folder that mods ask for from fh2mod_init (API 9), made once they've all
// returned (start_save_snapshot).
int request_save_snapshot(FH2Mod* mod, const char* reason, uint32_t keep);
void start_save_snapshot();
// The platform's own copy of the saves, to fh2-mods\save-snapshots\car-packs-<session id>, started now on a thread of
// its own, once a session; the newest 5 are kept, counted apart from the mods' copies. False when there's no saves
// folder. And whether one was started this session (and hasn't failed) or is kept from before (save-snapshots is
// looked in once a session).
bool platform_save_snapshot(const std::string& why);
bool platform_save_snapshots_kept();

// crash.cpp
struct LoadedDll {
    std::wstring name;
    const char* base;
    std::size_t size;
};
void install_crash_handler(const std::vector<LoadedDll>& mods);
void add_crash_dll(const LoadedDll& dll); // one loaded later (a mod from before the platform)
void recheck_crash_handler();
void add_dump_memory(FH2Mod* mod, const void* p, std::size_t n); // memory a mod wants in every dump (API 9)

// hotkeys.cpp: keys and controller chords that call mods back, with rows on the Mods page (API 9).
int hotkey_add(FH2Mod* mod, const FH2Hotkey* hotkey);
// Their rows' text, in the game's language now (before the pages are written).
void hotkeys_refresh_text();
// A mod's hotkey by its key: its binding now (the player may have changed it on the Mods page). False if the mod has
// no such hotkey. For tips that name one (FH2Prompt.hotkey, API 10).
bool hotkey_binding(const FH2Mod* mod, const std::string& key, uint32_t* vk, uint32_t* modifiers, uint32_t* chord);

// commands.cpp: mods' commands, run through a named pipe (API 9).
int command_add(FH2Mod* mod, const char* name, const char* help, FH2CommandFn fn, void* user);
// The platform's own command (ui_player.cpp's "Platform ui"): listed and run like a mod's, but it starts the pipe
// only with `start_pipe`; otherwise it can be run whenever a mod's command has started it.
int command_add_platform(FH2Mod* mod, const char* name, const char* help, FH2CommandFn fn, void* user, bool start_pipe);

} // namespace fh2platform
