# FH2 Mod Platform 2.10.0: release notes

The platform now serves **Forza Horizon 2 Presents Fast & Furious**, the standalone, as well as Forza Horizon 2. Its mods go in their own folder, `fh2ff-mods`. For FH2 players, mods' pop-ups now show every letter (below); nothing else changes, and every mod built for 2.9.4 or older works as it did. [fast-and-furious.md](fast-and-furious.md) has the details.

## For players

### New

- **Mods for Fast & Furious.** When Azimuth starts Fast & Furious, the platform loads the mods in `fh2ff-mods` next to `azimuth.exe`, with their own `platform.log`, crash reports and settings there. FH2's mods in `fh2-mods` are left alone, and in an Azimuth folder set up for both games, no mod loads until you pick one, and then only that game's. Until the pick the log is `fh2-mods\platform.log`, as before; picking Fast & Furious moves the session's log to `fh2ff-mods`.
- **The MODS tab in Fast & Furious**, after PROGRESS (its pause menu has no Marketplace tab, so it's a fourth tab), and Pause > Settings > MODS, with each mod's page, its switches and choices, and the restart question. Mods' pages on the ACHIEVEMENTS and FORZA HUB tiles, the HOME tab's EXIT GAME tile and mods' title-screen entries work there too.
- **Pop-ups and tips, UI sounds, the HUD layer and the pad layer** work in Fast & Furious, so do mods' text, file and database changes (Extra Options is for FH2 alone and doesn't start there, so the platform mounts the game's folders itself).
- **Car packs for Fast & Furious** go in their own folder, `fh2ff-cars`.
- **Pop-ups and tips show every letter**: mods' text reaches the game's notification as UTF-16, so Chinese, Japanese, Korean, Cyrillic and accented letters show as written instead of as "?" or plain letters. `WideText=0` under `[popups]` in `fh2-mods\platform-popups.ini` folds them to plain letters as before.
- **FH2 mods can't crash Fast & Furious through the platform's hooks.** A mod that doesn't ask which game runs was made for FH2, and its addresses are FH2's: in Fast & Furious other code is there, and a hook on it crashes the game (FH2 ANNA's on the driving controls did). The platform refuses such a mod's hooks and patches in the game (`made for Forza Horizon 2` in `platform.log`), so what it changes in the game stays off, while its MODS rows, pages and other platform features work. A crash in the bytes a hook wrote over now names that hook in the crash report.

Fast & Furious's fonts have fewer Japanese and Korean characters than FH2's, so in those languages some words show boxes.

### What to do

Install as always: extract the zip into your Azimuth folder, with Azimuth closed. For Fast & Furious, put its mods in `fh2ff-mods`.

## For mod makers

Everything below is added: nothing you use changes. Check `api_version >= 14` (or `api->size`) before using the new members.

### API 14

- **`game()`**: `FH2MOD_GAME_FH2` or `FH2MOD_GAME_FF`, known from `fh2mod_init` on.
- **`game_offset(fh2_offset)`**: Fast & Furious's offset for one of FH2's (`fh2game.h`'s, or any the platform knows), or 0. In FH2 it gives the offset back.
- **`read_game_file(mod, zip, name, buffer, size)`**: a file from the running game's own media zips, as the game ships it, to edit and give back with `set_file` (Fast & Furious's own copy in Fast & Furious).
- **`FH2MOD_START_FIRST`**: a DLL that exports it (`fh2mod_early`) is loaded and has its `fh2mod_init` called before the other mods are even loaded, for a change the game makes as it starts. If the DLL itself loads slowly (a network drive, an antivirus scan), the game's code can still be up first: check `at_code_ready`'s answer.
- **`at_code_ready(mod, fn, user)`**: `fn` runs on the platform's thread the moment the game's code is ready, before any `wait_for_code` returns, so its hooks go in before every other mod's (which queue up for half a second or more). For what the game does within a second of starting, like building its intro. `platform.log` says how long each took, and one that crashes is stopped there without taking the others with it.
- **In Fast & Furious, call `game()` (or `game_offset`) before hooking the game.** A DLL that never called either gets its `hook_*` and `patch_bytes` calls in the game refused, as made for FH2. A hosted .NET mod calling the API from managed code counts with every other such caller.

A Fast & Furious mod is built as an FH2 one and goes in `fh2ff-mods`. Its code is the 27 Jul 2015 exe's (TimeDateStamp 0x55B62FDE, SizeOfImage 0x3A89000): most of FH2's functions are there at other addresses, and the bytes `fh2game.h` gives don't match, as the addresses the instructions reach differ. See [fast-and-furious.md](fast-and-furious.md#for-mod-makers).

## Under the hood

- `src/game.cpp` holds which game runs (decided once, from Azimuth's command line, the only one of the two set up, or the launcher's pick) and the offsets of the platform's sites in Fast & Furious (`src/ff_offsets.inc`, made by `tools/port`). Every feature checks its sites before it uses them, and in Fast & Furious a check accepts the same instructions with other addresses in them, so code that differs keeps the feature off.
- Fast & Furious builds one path wrong (`tracks\ + trackName + \TriggerZones\...`) and looks in it in every folder it reads; on Azimuth's `T:\` drive (the Azimuth folder's own layer, and car packs) Azimuth stops the game for it. The platform fixes the path in memory as the game is mapped.
- Fast & Furious's MODS tab is the platform's own fourth tab: its tiles fire the FORZA HORIZON 2 tile's event with a sticky set, which `pause.xml` sends to the tab's page ([fast-and-furious.md](fast-and-furious.md#for-the-platforms-developers)).
- New offline test: `game_test.exe` (the offsets and the code check).
