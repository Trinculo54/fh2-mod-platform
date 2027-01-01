# Forza Horizon 2 Presents Fast & Furious

From 2.10.0 the platform serves the Fast & Furious standalone as well as Forza Horizon 2. It's the same `DWrite.dll` (and `d3dcompiler_47.dll`) next to `azimuth.exe`: when Azimuth starts Fast & Furious, the platform loads the mods in **`fh2ff-mods`** instead of `fh2-mods`. A mod made for FH2 never loads in Fast & Furious, and the other way round, as each game's code is at other addresses.

## For players

- Put Fast & Furious mods in `fh2ff-mods` next to `azimuth.exe`. Everything the platform keeps for the game is there too: `platform.log`, `platform-logs`, `crashes`, `platform-popups.ini` and the rest, as `fh2-mods` has them for FH2.
- With both games set up in Azimuth's launcher, no mod is loaded until you pick one, and then only that game's (the title gate). `--skip-launcher` starts the game picked last time, with its mods. Until you pick, the platform's log is `fh2-mods\platform.log`, as before 2.10.0, so it's there even if you close the launcher; picking Fast & Furious ends that one with a line saying so, and the whole session's log is `fh2ff-mods\platform.log`.
- Mod settings are where they are in FH2: the pause menu's **MODS** tab, after PROGRESS (Fast & Furious has no Marketplace tab, which FH2's MODS tab takes the place of, so there it's a fourth tab), and **Pause > Settings > MODS**. A mod's page can be on the PROGRESS tab's ACHIEVEMENTS tile or the HOME tab's FORZA HUB tile, and the HOME tab gets the EXIT GAME tile, as in FH2. The FORZA HORIZON 2 BUY NOW tile still shows the game's purchase options.
- Car packs go in **`fh2ff-cars`** next to `azimuth.exe`, not `fh2-cars`: Fast & Furious's database and cars aren't FH2's. A pack made for FH2 needs its SQL checked against Fast & Furious's database before it's used there.
- Extra Options up to 0.6 is for FH2 alone and doesn't start in Fast & Furious. From 0.7 it does, and adds its own folders below the platform's. With either, the platform mounts the game's folders itself, with this Azimuth folder's own layer, as on an FH2 install without Extra Options.
- Fast & Furious's fonts have fewer Japanese and Korean characters than FH2's: in those languages some of the platform's and mods' words show boxes in places.

Everything the platform does in FH2 works in Fast & Furious from 2.10.0: loading mods, logs, sessions and crash reports, hooks and byte patches, game text, file and database changes, car packs, hotkeys and commands, the MODS tab and Pause > Settings > MODS with each mod's page and the restart question, pages on tiles, title-screen entries, message boxes, `close_menus`, `open_map` and `fast_travel`, pop-ups and tips, UI sounds, the HUD layer and the pad layer. What the game has that isn't there (online play with FH2MP) isn't either. If a part of the game isn't as the platform expects, the feature that needs it is left off and `fh2ff-mods\platform.log` says which. 2.9.4's Modded category isn't in Fast & Furious: two of the game's sites it needs have no counterpart there, so car packs' cars stay in their own categories. Wheel spacers and `player_car_id` go through the same offsets as everything else, and turn themselves off (with a line in the log) where the code doesn't match.

## For mod makers

A Fast & Furious mod is built exactly as an FH2 one ([writing-a-mod.md](writing-a-mod.md)) and goes in `fh2ff-mods`. Fast & Furious is the 27 Jul 2015 `forza_durango_release_final.exe` (TimeDateStamp 0x55B62FDE, SizeOfImage 0x3A89000), a build of the same game four months before FH2's, so most of FH2's code is there, at other addresses:

- `api->game()` (API 14) says which game runs: `FH2MOD_GAME_FH2` or `FH2MOD_GAME_FF`.
- `api->game_offset(fh2_offset)` (API 14) gives Fast & Furious's offset for one of FH2's, as `fh2game.h` lists them, or 0 when the platform doesn't know it. The bytes there are the same instructions, but the addresses they reach differ, so `fh2game.h`'s `_BYTES` don't match in Fast & Furious: read what you expect from the Fast & Furious exe.
- `wait_for_code`, `game_base`, the hooks and the crash reports work as in FH2, on Fast & Furious's exe.
- Call `api->game()` (or `game_offset`) before you hook or patch the game: in Fast & Furious, the platform refuses `hook_*` and `patch_bytes` in the game from a DLL that never did, as a mod made for FH2 (its addresses are FH2's, and other code is there in Fast & Furious). Its other features still work, so an FH2 mod copied to `fh2ff-mods` loses what it changes in the game instead of crashing it. The platform can't see a mod writing to the game's memory itself, so such a mod can still crash it.

## For the platform's developers

The platform's own sites are still written as FH2's offsets. `game_rva()` (src/game.hpp) gives Fast & Furious's for each, from `src/ff_offsets.inc`, which `tools/port` makes:

```
python -I tools/port/match_exes.py <FH2 exe> <F&F exe> map.json      # pairs the two exes' code and data (2 min)
python -I tools/port/make_offsets.py <FH2 exe> <F&F exe> map.json .  # writes src/ff_offsets.inc
```

`match_exes.py` pairs every function by its instructions with their addresses masked, then by the calls that reach them and by their place between paired neighbours; `resolve.py` finds each offset the sources name from those pairs: whole functions and the instructions in them, strings by their text, vtables by their RTTI, functions by the strings they use, the vtable slots that hold them or the paired code that calls them. Offsets found by reading both exes go in `tools/port/manual.txt`, with how. Those it doesn't find are listed at the end of `ff_offsets.inc`; `game_rva` gives 0 for them, and every feature that needs one stays off with a log line.

The byte checks stay FH2's: in Fast & Furious, `disk_bytes_equal` and the other code checks accept the same instructions with other RIP-relative displacements and call or jump offsets (`game_code_like`), so a struct offset, a register or a constant that differs still fails the check. Where Fast & Furious's code is another shape (a flag set in a function of its own, a state number that differs), a check gives Fast & Furious's own bytes (`BF` in hud_layer.cpp and popups.cpp).

Where Fast & Furious lacks something FH2 has, the platform does it another way there (settings.cpp and media_overrides.cpp, each marked with "Fast & Furious"):

- **The MODS tab** is a fourth tab the platform adds to `A_PauseMenu.xaml`, with tiles of its own it wires (`wire_ff_hub_tiles`). FH2's tiles fire the Car Packs tile's `car_packs` event, which `pause.xml` sends to the page; Fast & Furious has no Car Packs tile, so its tiles set a sticky (`LaunchMarketplaceOverridePage`, which nothing in Fast & Furious uses) and fire the FORZA HORIZON 2 tile's `horizon_upsell` event as that tile's handler does (`fire_ff_hub_event`). `pause.xml` checks the sticky: set, the page; not, the purchase options as before.
- **The tracks path.** Fast & Furious builds `game:\media\tracks\ + trackName + \TriggerZones\tz_world_constraints\` as a constant and looks in it in every folder the game reads; Azimuth stops the game when that happens on its `T:\` drive (this Azimuth folder's layer and the car packs are there). The platform writes `_x_trackName_x_` over ` + trackName + ` as the game is mapped, a folder that isn't there either, and one Azimuth takes. Where the exe isn't as expected, the platform writes to `mediaoverride` instead, without car packs.
- **Code of another shape.** Where Fast & Furious's code differs from FH2's in more than the addresses (a register saved or not, a state number, a flag set in a function of its own), the check gives Fast & Furious's own bytes (`BF` in hud_layer.cpp and popups.cpp, the `kFF` constants in settings.cpp), and offsets found by reading both exes are in `tools/port/manual.txt`.

`tests/ff_feature_mod.cpp` (FFFeatureMod.dll, built with the tests) tries these by hand in Fast & Furious: a switch that needs a restart, pages on both tiles with a message box and `close_menus`, a title-screen entry, and `fh2mod FFFeature map` and `fh2mod FFFeature travel <x> <y> <z>`.
