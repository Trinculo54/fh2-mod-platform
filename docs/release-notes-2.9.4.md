# FH2 Mod Platform 2.9.4: release notes

A car pack release on top of 2.9.3, and it has everything in [2.9.3](release-notes-2.9.3.md). Pack cars get a category of their own in the Autoshow and the garages, one for the game they came from, wheel spacers in the upgrade shop, upgrade and maker names of their own, and garage pictures that show the whole car. For mod makers, API 13 tells a mod which cars came from car packs and where from, with a key that names a car the same on every install, and which car the player is driving.

## For players

### New

- **A Modded category.** The CAR TYPE filter in the Autoshow and in the garages has **Modded** at the end of its list, with every car pack's cars in it. Each pack car stays in its own category too (Hypercars, JDM Icons and so on), which championships go by, so nothing else about a car changes. Modded is never on the championships' category pages.
- **The game a car came from.** After Modded the filter also lists **Forza Horizon 6**, **Forza Horizon 5** and **Forza Motorsport**, each only when a pack car comes from it, so you can see the converted cars of one game at a time. Picking Modded or a game together with another category shows the cars of either, not only the cars in both.
- **Wheel spacers.** A pack can give its cars wheel spacers, and they are parts in the upgrade shop under Tires & Rims: **Front Track Width** and **Rear Track Width**, with Street, Sport and Race Wheel Spacers as options. Fitting one moves that end's wheels outwards. They only change where the wheels sit: the body, the wheel arches and the camera stay as they are. The way they are fitted, the slots they borrow and the places in the game's code are those of conner-mcvay's [fh2wheels](https://github.com/conner-mcvay/fh2-mods/tree/main/mods/fh2wheels) (MIT), with thanks. With fh2wheels' own rows in the database, the packs' spacers are left out, so the two never clash.
- **Upgrades with names of their own.** A pack's own parts can be named in the upgrade shop, such as a car's "Race 7-Speed Transmission", where before they could only take a name the game already had.
- **Makers the game hasn't got.** A car of a maker FH2 has none of (a Chevron, a Brabham) is listed under its own make in the Autoshow and MY CARS, with its name and badge, where before it sat under the make of the car it was copied from.
- **Mods can tell pack cars apart.** A pack car's number can differ from one player's install to another's, so a mod that keeps or shares cars by number, such as a leaderboard, could show another car's name for a converted one. Mods can now ask the platform what a car is, which pack it came from and which car you're driving, with a name for each car that's the same on every install. Nothing changes until a mod uses it.
- **Garage pictures that show the whole car.** The pictures of a car in MY CARS are rendered by the game with one usual camera, placed for a car about 4.5 m long, so a pack's truck or bus showed only its cab and a wheel. A pack can now give each of its cars its own two cameras, and the platform adds them to the game's list once the cars have their Ids, from the first start.

### Fixed

- **Pack cars with another car's wheels, weight or engine on Extra Options.** Some Extra Options mods of shared records write a car's body, parts and physics rows for cars their other mods add, without adding those cars: ZS's FH4 Common Data mods write rows for about 375 car numbers from 3000 up. The platform only kept pack cars off the numbers such mods add cars under, so a pack car could get one of the others, and Extra Options then replaced its rows with that mod's (they replace rows already there). A converted Panda showed another car's wide track, and a Furai lost its engine sound. The platform now keeps new pack cars off every car number an Extra Options mod writes rows for, and gives a pack car already on one a new number, after copying your saves. The MODS tab says so for that car, and a copy of it you bought before isn't in the garage any more: buy it again.
- **A start of about 30 seconds, and car packs left out, when a mod had an update waiting.** When a mod's update check found a newer release while the mods were starting, the platform wrote the title screen's notice from that check's own thread, and the rest of the start waited for it. Beside a mod that holds other threads' reads of the game's files until the game's code is ready, each of those reads took 3 seconds: Azimuth was held for about 30 seconds, and with Extra Options the car packs were left out for that session ("Extra Options didn't take over the game's file lookup this time" in `platform.log`). Now only the platform's own loader writes the game's text while the mods start, so the notice is on the title screen as before and the start never waits for it.

### What to do

Install as always: extract the zip into your Azimuth folder, with Azimuth closed. Every mod's zip ships the platform it was built with, so if you use several mods, extract the one with the newest platform last.

The new things only show with packs made for them: Modded has every pack's cars, but the game categories, spacers, names, makers and cameras come from what a pack's `pack.ini` and SQL say. Packs made for 2.9.4 still work on an older platform, without these.

### If something looks wrong

`fh2-mods\platform.log` says what each one did when the database was built:

- "database: car packs' cars are in the Modded category too (bucket 41), and in their game's: Forza Horizon 6, Forza Motorsport" (a car without a category of its own is named as left out);
- "database: wheel spacers for 2 car(s), as parts under Tires & Rims (1 at the front, 2 at the rear)", and "[Wheel spacers] on: ..." once the game's code is hooked;
- "database: 2 upgrade name(s) and description(s) given as text get Upgrades.str keys ...", and the same for upgrade categories and makers;
- "car packs: wrote ... with garage cameras for 8 pack car(s)";
- "database: car_info knows 410 car(s), 56 of them from car packs", and "[Car info] on: player_car_id follows the car the player drives" once the game's code is hooked;
- "car packs: Extra Options' mod ... writes rows of 375 car(s) it doesn't add, such as Data_CarBody 3000000 ..." for each such mod, and for a moved car "... was car 3000, but Extra Options has ..., so it's car 3008 from now on".

Each one that needs the game's code checks it first. If a place isn't as the platform expects, the log says which, that one thing is off, and everything else works as before.

## For car pack makers

[car-packs.md](car-packs.md) has the details:

- **The Modded and game categories** need nothing from a pack. A car's game is the first word of its `[car]` section's `source`, `fh5` or `fm`, else Forza Horizon 6 when it has an `fh6 =` line; a pack made by hand is only in Modded ([The Modded category](car-packs.md#the-modded-category)).
- **Where a car came from** is read from its `pack.ini` section for mods that ask (`car_info`): `base`, `fh6`, `source` and the new `source_id`, the car's `Data_Car` Id in its own game. A car made from a mod's car names the mod in `source` after the game (`fh5 mod`, or `mod` or the mod's name for an FH6 mod), so it's keyed by its own media name, not as the car it replaces ([Making a pack](car-packs.md#making-a-pack)).
- **Wheel spacers** are rows in two new tables, `List_UpgradeCarBodyTrackSpacingFront` and `...Rear`, with the columns Forza Horizon 5 and 6 give theirs ([Wheel spacers](car-packs.md#wheel-spacers)).
- **Upgrade names** (`Upgrades`, `UpgradeTypes`) and **maker names** (`List_CarMake`) can be given as text, as car names could from 2.9.0; they get keys from `0xFF00` in `Upgrades.str`, `UpgradeTypes.str` and `List_CarMake.str` ([Database rows](car-packs.md#database-rows)).
- **A pack's SQL can ask what the platform does**: the table `Platform_Features` has a row for `upgrade names as text`, `wheel spacers` and `maker names as text`. Write `CREATE TABLE IF NOT EXISTS Platform_Features (Name TEXT PRIMARY KEY);` first, so the same SQL works on an older platform, where the answer is no.
- **Garage cameras** are two lines in a car's `pack.ini` section, `garage_camera_big` and `garage_camera_small` ([The garage shots](car-packs.md#the-garage-shots)).

## For mod makers

Everything below is added: nothing you use changes. Check `api_version >= 13` (or `api->size`) before using the new members.

**API 13: `car_info` and `player_car_id`** ([api.md](api.md#cars-car_info-and-player_car_id-api-13)). A pack car's Id can differ between installs, since a car gets the Id its pack asks for only when it's free. `car_info` says whether a car is one of the game's or a pack's, and for a pack's which pack, the game it came from, its Id and media name there, the FH2 car it was built on, and a key that's the same on every install (`fh6:bmw_m2comp_20`, `fh2:<media name>` for the game's own, `mod:<media name>` for a car made from a mod's): keep that, not the Id, for anything shared between players, such as leaderboards. `player_car_id` gives the Id of the car the player is driving. DLLs that aren't platform mods, such as Extra Options plugins, get both from the platform's DLL as the exports `fh2mod_car_info` and `fh2mod_player_car_id`. Packs say where a car came from with `base`, `fh6`, `source` and the new `source_id` in `pack.ini` ([car-packs.md](car-packs.md#making-a-pack)).

The platform hooks some new places in the game's code, each only in a session that needs it, so don't hook them yourself ([game-notes.md](game-notes.md#sites-the-platform-hooks), `include/fh2game.h`):

- for the Modded category, the four sites that format the category filter of pages opened on one category (game+0x910F82, 0xCA57E3, 0xCCA885, 0xCCA961) and the CAR TYPE filter's check and test (game+0xC967DB, 0xDB115D);
- for wheel spacers, the game's SQLite `sqlite3Prepare` (game+0x3CDC0) and two places in the car build (game+0x10567FB, 0x1058645);
- for `player_car_id`, every session its code matches, ForzaCar's per-frame update at game+0x2A9436 (an instruction hook that only reads; others there chain).

A mod that sets `ThumbnailCamSettings.xml` with `set_file` keeps it: the platform then leaves the file alone and says so in the log.

## Known limitations

- **Spacers borrow two part slots that almost no car uses**, the restrictor plate's at the front and an electric motor's parts' at the rear. So a car with restrictor plates gets no front spacers (85 of the game's cars, mostly those that can swap to the rally engine or the 787B's rotary), and the Model S gets no rear ones.
- **The game categories' names are the games' titles** in every language. Modded is in each language's own words.
- **A garage picture the game has already rendered stays as it is** in the save. A car bought before its pack had cameras keeps its old picture.
- **`player_car_id` is 0 until your car has first been driven**, and after a change of car it gives the new one once that car moves on the road. In the menus and photo mode it's the car last driven.
- **Packs made before `source_id` was written** give 0 for a car's Id in its own game until they're rebuilt. Their keys don't need it.
- **On an older platform** a pack's spacers aren't used, its upgrade and maker names fall back to the game's own, and its car stays under the make it was copied from.
- Everything in [2.9.3's known limitations](release-notes-2.9.3.md#known-limitations) and [2.9.2's](release-notes-2.9.2.md#known-limitations) still holds.
