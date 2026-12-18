# Car packs

From 2.9.0 the platform loads car packs: new cars for the Autoshow, each pack in a folder of its own in `fh2-cars` next to `azimuth.exe`. There's no installer, nothing is written to the game folder, and two packs can't overwrite each other's files or database rows.

## What they need

Azimuth 1.0 or later. The platform then mounts its own folders ahead of the game's ([game-notes.md](game-notes.md#azimuths-drives-and-this-folders-layer)), which is what packs are read from. Packs are read with Extra Options loaded too ([With Extra Options](#with-extra-options) below). On an older Azimuth packs aren't read, and `fh2-mods\platform.log` says so. Mods work there as before. What the platform looks for, as it starts, is the `data\titles\1A96545B` folder Azimuth keeps the game's temporary drive in (Azimuth 0.9.10 has it too), with the `tmp\Turn10Temp.scratch` folder in it that the game makes on that drive, which shows the drive really is there. A fresh Azimuth folder only has them once the game has been started, so packs are read from the second start. The log says which one was missing ("media overrides: this Azimuth folder has no data\titles\1A96545B yet ...", or "... has data\titles\1A96545B, but no tmp\Turn10Temp.scratch in it ...").

## Installing and removing a pack

Put the pack's folder in `fh2-cars`, so that its `pack.ini` is at `fh2-cars\<pack>\pack.ini`, and start the game. Its cars are in the Autoshow under their make. From 2.9.4 the Autoshow's and garages' category filter also has **Modded**, last in its list, with every pack's cars in it; each car stays in its own category too, which championships go by ([The Modded category](#the-modded-category)). `platform.log` lists each pack and the cars it adds, the Id each car got the first time ("FOR_MustangCL_15 is car 3000 from now on"), and why a pack was left out, if it was. The MODS tab's YOUR MODS lists the packs under the mods, with the cars each adds, and says in red when one isn't working; its About page has a row that opens `fh2-cars`.

To remove a pack, delete its folder. Its cars and files are gone from the next start. A car you bought is in your save by its Id, and in the one test so far the game loaded a save whose car had gone, put the player in another car where the missing one had been the car in use, and had the car back once the pack was. Other cars and packs may go differently, so keep a copy of your saves before removing a pack whose car you own. A car keeps its Id for good (see below), so putting the pack back gives it the same one.

### When a pack's cars are missing

A pack's cars can also be missing from the game's database without you removing anything: the pack is left out because a mod's SQL now takes one of its car's Ids, its own SQL fails after an update, the packs aren't read at all (with Extra Options, when one of the checks below fails), or the platform has gone back to an older version. The platform checks at every start, before the game reads your save, that every car it has given an Id to (`fh2-mods\platform-car-ids.txt`) is in the database the game reads. When one isn't:

- the first start it's missing, your saves are copied to `fh2-mods\save-snapshots\car-packs-<session>` (the newest 5 such copies are kept, apart from those mods ask for), and `fh2-mods\platform-cars-missing.txt` lists the cars;
- every start it's missing, the title screen says which pack's cars aren't in the game ("Car pack Mustang clone's cars aren't in the game this time."), with why on the line below, and the pack's row on the MODS tab says so in red. For a pack whose folder is gone only `platform.log` says so;
- when the database the platform built on can't be read, which passes on its own, the database from the last start is kept as it is, with the packs' cars, rather than one without them.

**Extracting an older mod zip takes car packs out.** Every mod zip ships the platform it was built with, and many (WreckingBall 1.3.3, Achievements 1.0.2 and others) still ship 2.8.0, which doesn't know car packs. Extract one of those and the next start has none of your packs' cars, with no warning, since 2.8.0 can't give one. Reinstall a mod that ships 2.9.0 (or the platform's own zip) before playing, and keep a copy of your saves if you own a pack's car.

## With Extra Options

Extra Options (`winmm.dll` next to `azimuth.exe`) takes over how the game finds its files, and reads `mediaoverride`, `mediapc` and its own mods' folders. The platform takes its turn after it: it adds the packs' folders, and one folder of its own, ahead of the ones Extra Options adds. You install packs the same way, in `fh2-cars`, and they get the same Ids as without Extra Options, so a save works either way.

What's different:

- **Where the files are.** The packs' database, their cars' names and the merged `zipmanifest.xml` are in `data\titles\1A96545B\tmp\fh2-platform\eo-media`, which only the platform writes to. Everything else the platform writes (mods' text and files, the MODS tab) goes to `mediaoverride`, as it always has with Extra Options. `mediaoverride`'s database gets mods' changes only, so other Azimuth folders on the same game folder don't see this folder's packs.
- **It needs Extra Options to be working.** Extra Options 0.6.0 is the version tested. Its `FH2_ExtraOptions.ini` has to be there with `[Global] Enabled` not 0, and either `EnableMediaOverrides=1` or a mod of its own turned on, since otherwise it adds no folders at all.
- **Everything is checked, every start.** That Extra Options took the file lookup, that the packs' folders went in before it set up its own, that they are ahead of its folders, and that the game read its list of zips and its database from the platform's folder. `platform.log` has a line for each, all starting "car packs with Extra Options:". If any check fails, the packs are switched off for that session and the game reads what it would without them, so it never plays with half of a pack. The title screen and the packs' rows on the MODS tab say why, and `fh2-mods\platform-eo-packs.txt` has the outcome ("in" or "lost").
- **The game waits for the packs' database.** The platform writes the packs' database and car names once every mod has started. If the game asks for either before that (a mod with a slow start, or packs whose zips changed), that question waits until they're written, two minutes at most, so the start takes a little longer and the packs are in. `platform.log` says "the game waited ... ms". Only after two minutes does the game go on without the packs.
- **A file in two places leaves the pack out.** If one of a pack's files (a car's zip, say) is also in `mediaoverride`, `mediapc` or one of Extra Options' own mods, that pack is left out for the session, with the file named in the log and on its row. Install a car as a pack or as an Extra Options mod, not both. An Extra Options mod with a `zipmanifest.xml` of its own leaves every pack out.
- **Extra Options' own car mods keep their Ids.** A new pack car is never given an Id that a turned-on Extra Options mod's `database.json` uses for a car: one it inserts into `Data_Car`, or one its other rows belong to, the way a pack car's do (`Data_CarBody` and the `List_` tables by the car's Id times 1000, `Data_Engine`, `Data_Drivetrain` and the like by the car's Id). Some mods of shared records write a car's body, parts and physics for cars their other mods add (ZS's FH4 Common Data mods write rows for hundreds of car Ids from 3000 up), and a pack car on one of those Ids would show that car's track width, weight and tyres. The log lists each mod's Ids. If such a mod arrives later with an Id a pack car already has, the pack car keeps it and Extra Options moves or refuses its own rows (its log says which), unless the mod shares rows by Id (`id_conflicts: last_wins`): then its rows would replace the car's, so the pack car is given a new Id, as a new car is. The MODS tab says so, `platform-car-ids.txt` has the new Id, and the saves are copied first: a copy of the car bought under its old Id is no longer in the garage.
- **FH2MP.** Started from the FH2MP launcher (online play), the packs are off for that session: online, the game has to read the server's database, which FH2MP puts in `mediaoverride`. Started normally, they're read. If FH2MP asks to go online while a game with the packs is running, it's told to have you start from its launcher instead.

Moving `winmm.dll` away (or back) changes nothing for the packs or your save: the cars and their Ids are the same, only the folder the database is read from differs.

## This Azimuth folder's own files

On Azimuth 1.0 or later without Extra Options, everything the platform writes for the game goes to the Azimuth folder itself, from 2.9.0: mods' text and files (`set_string`, `set_file`), the MODS tab's pages, the database, and the packs' merged `zipmanifest.xml`. They're in `data\titles\1A96545B\tmp\fh2-platform\media`, part of the temporary drive Azimuth keeps for FH2 in its own folder, which the game reads ahead of `mediaoverride`. So Azimuth folders that share one game folder no longer see each other's mods. `mediaoverride` is still read, after this: files other mods copy there, a traffic car mod's database. The first time the layer is used, the files and string tables the platform wrote to `mediaoverride` before (as 2.8.0 did) are moved to `fh2-mods\platform-old-overrides\mediaoverride`, so they can't show through from under it; `moved.txt` there lists them.

With FH2MP in the Azimuth folder (an `fh2mp` folder there), the database is the exception: online play needs exactly the server's database, which FH2MP puts in `mediaoverride`, so the platform builds the database there as before ([api.md](api.md#add_sql-clear_sql-and-apply_database-api-2)). Packs' other files are still read.

## Making a pack

```
fh2-cars\<pack>\
  pack.ini                                        the pack's name and the cars it adds
  <name>.sql                                      database changes (any name; run in name order)
  <car>.part-ids.txt                              where a car's carbin names its own part rows (see The model)
  media\cars\<car>.zip                            each car's model and data, as the game's own
  media\Stripped\RC1\Thumbnail_<car>_Big.swatchbin    its thumbnails
  media\Stripped\RC1\Thumbnail_<car>_Small.swatchbin
```

`pack.ini` names the pack and lists the cars it adds, one section each, named after the car's media name (its `Data_Car.MediaName`, and the name of its zip):

```ini
[pack]
name = Mustang clone
version = 1.0
author = Trinculo54

[car FOR_MustangCL_15]
name = Mustang GT Clone
id = 3000
```

The platform reads `[pack]`'s `name` and `version`, the `[car ...]` section names, and each car's `name` (the MODS tab lists it) and `id`, the Id the car asks for ([Database rows](#database-rows)). It also reads a car's `engine_sound`, `engine_sound_base` and `engine_synth` ([An engine sound of its own](#an-engine-sound-of-its-own)) and its `garage_camera_big` and `garage_camera_small` ([The garage shots](#the-garage-shots)). From 2.9.4 it reads what a car was made from, for the Modded category's games and for mods that ask (`car_info`, [api.md](api.md#cars-car_info-and-player_car_id-api-13)): `base`, the media name of the FH2 car it was built on; `fh6`, its media name in the game it came from; `source`, that game (`fh5` or `fm`; none for Forza Horizon 6) and, for a car made from a mod's, the mod after it (`fh5 mod`, or for an FH6 mod just `mod` or the mod's name); and `source_id`, its `Data_Car` Id there. With `fh6` and the game, a car has a key that's the same on every install even when its Id here isn't (`fh6:bmw_m2comp_20`), which is what a leaderboard or a lap-time record should keep. A mod's car is keyed by its own media name (`mod:bmw_750il`), since it isn't the car it replaces. Anything else in a car's section is for the tool that made the pack. Save `pack.ini` as UTF-8 without a byte order mark, so names with letters beyond ASCII ("Huracán EVO") show as written; with a byte order mark Windows doesn't read the file's first line. A pack without `pack.ini` adds no car, but its SQL and files are still used, so it can change stock cars too.

### Database rows

The pack's `.sql` files run on the platform's copy of the game database, in file-name order and before mods' statements, so mods that change every car change the pack's too. Each pack runs in a transaction of its own: if a statement fails, none of the pack's changes are made, and the log has the SQLite error.

Write `{car:<media name>}` wherever one of the pack's cars' Id goes, and never a number. The platform gives each car an Id the first time it sees it, and keeps it for good, since a bought car's Id is in the save. The Ids are recorded in `fh2-mods\platform-car-ids.txt`, which is each Azimuth folder's own, with a copy next to the folder's database (`data\titles\1A96545B\tmp\fh2-platform\media\Stripped\platform-car-ids.txt`), so emptying `fh2-mods` to reinstall doesn't lose them. A car that neither lists keeps the Id it has in the database the platform built last time, and the log says so ("TEST_Pack01 is car 3003 again").

A save shows the same cars on another install only if their cars have the same Ids there, so give each car an `id` in `pack.ini`, from 3000 to 8999 (the game's own cars go up to 2501, and FM5's to 2169), one no other pack's car has. A car new to an install gets the Id it asks for whenever that one is free there, so every install with the pack gives the car the same Id, whatever order its packs were added in. When it isn't free (another car has it, or a mod's or the database's rows take it), the car gets another, and the MODS tab and the log say why, and that saves from other installs don't show it. A car without an `id` gets the lowest free one from 3000 up that no other installed pack's new car asks for, so its Id can differ between installs. A car that already has an Id keeps it, even if `pack.ini` asks for another later; the log says so. An `id` that isn't a number from 3000 to 8999 is ignored, with a warning.

A car takes more than its `Data_Car` row: its Id `N` keys its rows in `Data_Car`, `Data_Engine`, `Data_Drivetrain`, `Data_Car_Buckets`, `CameraOverrides` and `CarExceptions`, and `N * 1000` to `N * 1000 + 999` its rows in `Data_CarBody` and the `List_*` tables. A new car gets an Id all of whose rows are free: in the database being built on, in the rows the mods' SQL adds, and in those packs add by numbers of their own. The platform runs that SQL on a copy in memory first to see them. So a mod that adds car 3014 itself, or engine 3014 or rows 3014000 up, doesn't clash with the next pack car: that one gets 3015. (The game's own drivetrain 5000 and its rows are skipped the same way.)

Car packs' cars get Ids from 3000 to 8999, never 9000 or above. A mod (or a pack without `pack.ini`) that has to add a car by an Id of its own should use one from 9000 up, and that car's rows from `Id * 1000`. One that adds rows by an Id from 3000 to 8999 works, but the MODS tab and the log warn about it: a pack car recorded with that Id before is left out (below). So is a pack whose SQL never says `{car:X}` for one of the cars its `pack.ini` lists, since that car doesn't get the Id the platform gives it (its carbin's part Ids are set for that one).

A new car needs, as the game's own cars have:

- a `Data_Car` row, with its `MediaName`, a `Thumbnail`, and `ContentId` 0 (no content licence to check);
- a `Data_Car_Buckets` row: its group in the Autoshow (`CarBucket`);
- its rows in the tables keyed by `Ordinal` or `CarId`: upgrades (`List_Upgrade*`), suspension and anti-roll bar physics, `Combo_Colors`, `CameraOverrides`, `CarPartPositions`. Their own ids are `<car Id> * 1000 + n` by the game's convention, so write them as `{car:X} * 1000 + n`. `Combo_Colors` ids aren't the car's: use ones after the highest there is.

Engines, drivetrains and bodies can be shared with a stock car. The game's notes on the database are in [game-notes.md](game-notes.md#cars).

The game trusts every row it reads, so a row a car needs that isn't there usually stops the game rather than showing an error ([game-notes.md](game-notes.md#rows-the-game-trusts)). Two to watch:

- **`Data_Car.PowertrainID` has to be an Id in `Powertrains`** (0 to 7 in the stock game: the drive type and where the engine sits, with the icon the menus show). Without it the game stops as soon as the Autoshow or a garage lists the car (issue #23). From 2.9.0 the platform catches that one: when the game reads a database a car pack or a mod changed, a car whose powertrain isn't in the table is listed without its drivetrain. `platform.log` names those cars as the game starts ("[Database guards] these cars' powertrains (in brackets) aren't in its Powertrains table, ...: PACK_Car (12)") and says so again the first time a menu lists one, and YOUR MODS ends with a "Game database" row, with a note in red, for the rest of the session. Fix the pack: the guard only keeps the game running.
- **A car's upgrades in a save.** A save keeps the part Ids of the upgrades fitted to each car. If a pack's upgrade rows change Id or go (a new version of the pack, or the pack removed and its car still in the garage), the game stops at `0x105BEEC` when it loads that car's physics. The platform can't catch this one safely yet. Keep upgrade rows' Ids (`{car:X} * 1000 + n`) the same from one version of a pack to the next, and keep a copy of your saves before updating or removing a pack whose car you've upgraded.

Give `Data_Car.DisplayName` and `ModelShort` as text. The game's own are string-table references (`_&<id>`), and the top bar only shows names from the string tables, so the platform gives each name a new key in `Data_Car.str` (from `0xFF00`) and writes it into every language's table ([string-tables.md](string-tables.md#adding-keys)). `DisplayName` is what the Autoshow and the top bar show.

From 2.9.4 the upgrade shop's names can be text in the same way: `Upgrades.Name` and `Description` (an option's, by part type and level) and `UpgradeTypes.Name` and `Description` (a part type's). They get keys in `Upgrades.str` and `UpgradeTypes.str` from `0xFF00`, one key for each different text, so a pack can give a part of its own a name the game hasn't got, such as "Race 7-Speed Transmission". An older platform leaves the text as it is, so only write a name as text where the platform will make its key. A statement can tell, as below.

**A maker the game hasn't got.** The Autoshow and MY CARS list cars under their make, and a car's make is a row of `List_CarMake`. A pack whose car is of a maker the game has none of (a Chevron, a Brabham) can add the row, and from 2.9.4 the platform gives the maker's name a key as it does a car's: `List_CarMake.DisplayName` and `Profile` given as text get keys in `List_CarMake.str` from `0xFF00`, one for each different text. A car's `Data_Car.MakeName` is its maker's `DisplayName` in every one of the game's own cars; write it as text (or copy the maker's) and the platform makes it the maker's reference. So a pack writes:

```
CREATE TABLE IF NOT EXISTS Platform_Features (Name TEXT PRIMARY KEY);
INSERT OR IGNORE INTO List_CarMake (ID, DisplayName, ManufacturerCode, CountryID, IconPath, IconPathLarge, IconPathBase, Profile)
    SELECT 192, 'Chevron', 'CHV', 9, 'game:\Media\Stripped\RC1\Manu_Logo_CHV.swatchbin', 'game:\Media\Stripped\RC1\L_Manu_Logo_CHV.swatchbin', 'CHV', 'Chevron'
    WHERE EXISTS (SELECT 1 FROM Platform_Features WHERE Name = 'maker names as text')
    AND NOT EXISTS (SELECT 1 FROM List_CarMake WHERE upper(ManufacturerCode) = 'CHV');
UPDATE Data_Car SET MakeID = (SELECT ID FROM List_CarMake WHERE upper(ManufacturerCode) = 'CHV'),
    MakeName = (SELECT DisplayName FROM List_CarMake WHERE upper(ManufacturerCode) = 'CHV')
    WHERE Id = {car:CHV_B16_70} AND EXISTS (SELECT 1 FROM List_CarMake WHERE upper(ManufacturerCode) = 'CHV');
```

- **Find the maker by its code, not its Id.** Another pack or mod may have added the same maker under another Id; the statements above join its row. Later Forza games keep a maker's Id from game to game, and most of theirs are free here, so use the later game's Id for a new row (Datsun's 124 is the one that isn't: it is another maker's in this game).
- **Never give a car a `MakeID` without a row.** A car list grouped by make stops the game at the first such car. That is why the car is only moved where the row is, and the row only made where the platform will name it: on an older platform the car stays under the make it was copied with.
- **The two logos** are the pack's files, 220 x 184 and 440 x 376 with a see-through background, encoded as the game's own (`Stripped\RC0\Manu_Logo_FOR.swatchbin` and `L_Manu_Logo_FOR.swatchbin`), beside the pack's thumbnails. `Profile` is shown nowhere (the game's own all read "... profile goes here..."); give it the name.

**What the platform does, for a pack's SQL to ask.** From 2.9.4 the database has a table `Platform_Features (Name TEXT PRIMARY KEY)` before any pack's statement runs, with a row for each thing of this kind the platform does: `upgrade names as text`, `wheel spacers` and `maker names as text` so far. A pack that also has to work on an older platform makes the table itself where there is none, so that asking is no error there and the answer is no:

```
CREATE TABLE IF NOT EXISTS Platform_Features (Name TEXT PRIMARY KEY);
UPDATE Upgrades SET Name = 'Race 7-Speed Transmission' WHERE id = 294
    AND EXISTS (SELECT 1 FROM Platform_Features WHERE Name = 'upgrade names as text');
```

Never add rows to it: they are the platform's to give.

A pack is left out, and the log says why, when the database already has one of its cars (by media name), when another pack adds the same car (the first pack by folder name keeps it), when one of the rows of the Id recorded for one of its cars is in the database now or is added by a mod's or another pack's SQL (its car keeps that Id: remove what has it and the pack is back), or when no Id below 9000 is free.

### Wheel spacers

The game has no wheel spacers. From 2.9.4 a pack can give its cars some, and the platform makes them parts of the upgrade shop: two part types under Tires & Rims, **Front Track Width** and **Rear Track Width**, with the car's own options, which move that end's wheels outwards when fitted.

Before any pack's or mod's statement runs, the platform makes two tables for them, named as later Forza games name theirs: `List_UpgradeCarBodyTrackSpacingFront` and `List_UpgradeCarBodyTrackSpacingRear`. A pack adds rows to them:

```
Id         the row's own, from 1 to 49,999,999: {car:X} * 1000 + n, as for the car's other upgrade rows
CarBodyId  the body the row is for, as in List_UpgradeCarBody.CarBodyID: every car with that body gets it
Spacing    how much wider that end's track is with it, in metres (at most 0.5): each wheel moves out by half of it
IsStock    1 for the row a car has as it comes, 0 for an option
Level      1 upwards for an option, each Level once for a car; the stock row is Level 0
Price      an option's price in credits
```

```
CREATE TABLE IF NOT EXISTS List_UpgradeCarBodyTrackSpacingFront (Id INTEGER PRIMARY KEY, CarBodyId INT, Spacing REAL, IsStock INT, Level INT, Price INT);
INSERT INTO List_UpgradeCarBodyTrackSpacingFront (Id, CarBodyId, Spacing, IsStock, Level, Price) VALUES
    ({car:X} * 1000,       {car:X} * 1000, 0.0,  1, 0, 0),
    ({car:X} * 1000 + 501, {car:X} * 1000, 0.02, 0, 1, 100),
    ({car:X} * 1000 + 502, {car:X} * 1000, 0.03, 0, 2, 200);
```

The columns mean what Forza Horizon 5's and 6's tables of the same names mean, so a car's rows there can be carried over as they are, less the stock row's `Spacing` where that isn't 0 (add that to the body's `ModelFrontTrackOuter` or `ModelRearTrackOuter` instead).

The `CREATE TABLE IF NOT EXISTS` line keeps the pack's SQL working on a platform before 2.9.4, where the rows are simply not used. A car needs at least one option at an end to get that end's part type; a car with options and no stock row gets a stock row of 0. `Spacing` is added to the track the car's model has, so the stock row is normally 0. Options are named by Level, the same for every car: Street, Sport and Race Wheel Spacers for Levels 1 to 3 (in English, for every language). As with any upgrade, a save keeps the Ids of the spacers fitted to a car (the row's `Id` plus 1,500,000,000 at the front and 1,600,000,000 at the rear), so keep the rows' Ids the same from one version of a pack to the next, and what [a car's upgrades in a save](#database-rows) says above holds for them too: take the spacers off a car before removing the pack that gave it them or going back to an older platform.

What to know:

- **The game has no part slot for them, so they borrow two that almost no car uses**: the restrictor plate's at the front and an electric motor's parts' at the rear. A car one of whose engines has restrictor plates gets no front spacers, and an electric car whose motor has parts gets no rear ones. A pack's own car is one of them only where the pack gives its engine restrictor plates or its motor parts. Of the game's cars, 85 can't have front spacers (three race cars, and the 82 that can swap to the rally engine or the 787B's rotary, which have restrictor plates) and the Model S can't have rear ones. `platform.log` names each such car, and each row left out for another reason.
- **They only change the car's two track widths**, which is where the game puts the wheels. The camera, the wheel arches and the model stay as they are.
- **Another mod's parts in the same two slots come first.** With fh2wheels' rows in the database (it gives every car wheel offsets by the same two slots), packs' spacers are left out and the log says so.
- **They need the game's code to be as the platform expects** (three places: where a car's parts list is made, and two in the car's build). If one isn't, the log says which, the spacers are off, and nothing else changes.

`platform.log` says how many cars got them when the database is built ("database: wheel spacers for 2 car(s), as parts under Tires & Rims (1 at the front, 2 at the rear)"), and "[Wheel spacers] on: ..." once the game's code is hooked. With no spacer rows the platform hooks nothing and says nothing.

### The Modded category

Every car a pack's `pack.ini` lists is in Modded as well as in its own category (its `Data_Car_Buckets` row). It's added once every pack's and mod's SQL has run, so their SQL can't change it. A car without a `Data_Car_Buckets` row isn't in it, and the log says so ("car packs' cars are in the Modded category too (bucket 41); not ...").

FH2 has one category per car, and a second `Data_Car_Buckets` row for a car has the Autoshow list it twice, so the platform leaves that table as it is. Modded is a `CarBuckets` row of its own: the next free Id, and its own parent, which keeps it off the championships' category pages. Its name is `CarBuckets.str`'s key `0xFF00`, in each language's words. The cars in each category are in a table of the platform's, `PlatformCarBuckets`: every `Data_Car_Buckets` row, and a row in Modded for each pack car.

The Autoshow's and garages' CAR TYPE filter works on the cars a list has loaded, by their `CarBucket`, which for a pack car is its own category. So the platform hooks it twice: where it hides a category that no car in the list is in, and where it tests a car against the categories picked, where a pack car counts as Modded's too ([game-notes.md](game-notes.md#sites-the-platform-hooks)). Pages that open on one category (Horizon Recommends and the like) ask the database instead, and the platform has them ask `PlatformCarBuckets`, which gives the same cars for every category but Modded. So every other category lists the same cars as before, and no car is listed twice. If the filter couldn't be hooked (its code doesn't match the exe, say), Modded isn't in it, and `platform.log` says why ("[Modded cars] off: ...").

Each pack car is also in the category of the game it came from, listed after Modded: Forza Horizon 6, Forza Horizon 5, Forza Motorsport, each one only when a car comes from it. A car's game is the first word of its `[car]` section's `source`, `fh5` or `fm` (`source = fh5 mod` for an FH5 mod's car), else Forza Horizon 6 when it has an `fh6 =` line (the importer's FH6 cars, which have no `source`, or an FH6 mod's, whose `source` is the mod's name). A car with neither, a pack made by hand, is only in Modded. The games' names are their titles, `CarBuckets.str`'s keys `0xFF01` to `0xFF03`, the same in every language. The filter's picks are one list of categories, so picking Modded or a game with another category gives the cars of either, not the cars in both; a class or drive filter does narrow them.

### The model

`media\cars\<car>.zip` is laid out as the game's own car zips ([game-notes.md](game-notes.md#cars)). The platform reads its directory and adds its line to the game's `zipmanifest.xml`, so it can be any size. While it writes that merged `zipmanifest.xml`, a mod can't replace it with `set_file`, which would take the packs' zips out. The car's files name it in their paths, `game:\media\cars\<car in lower case>\...`, so a copy of a stock car has to have those changed too. A zip with the name of one of the game's replaces it for that Azimuth folder.

A carbin names the models of the car's upgradeable parts (rear wing, bumpers, side skirts, hood, roll cage) by the Ids of their database rows. The bumpers', side skirts', hood's and roll cage's are its body's rows, so a car sharing a stock car's body names them as that car does. The rear wing's rows are the car's own, `{car:X} * 1000 + n`, so its carbin can only name them once the car has its Id: `<car>.part-ids.txt` says where they are, and at each start the platform sets them in its copy of the zip on the temporary drive.

```
zip cars\<car>.zip        the zip, under media
entry <offset>            where the carbin's local header is in it
at <offset> <n>           a 4-byte Id there is set to <car Id> * 1000 + n (a line for each)
```

The carbin has to be stored in the zip so its bytes stay where the list says: stored, or deflated in stored blocks only. The platform makes the entry's CRC right after setting them.

### The thumbnail

With `Thumbnail` set to `game:\Media\Stripped\RC1\Thumbnail_<car>.png`, the game reads `Stripped\RC1\Thumbnail_<car>_Big.swatchbin` (816 x 459, the Autoshow's large picture) and `_Small.swatchbin` (192 x 108, the car lists) from the pack, where it would read them in `RC1.zip`. The format is in [game-notes.md](game-notes.md#thumbnails). Keep the large one's top left empty, as the game's are: the Autoshow writes the make and model over it. The colours are premultiplied by the alpha, as in the game's own thumbnails and maker logos: the game adds a pixel's colour in full and lets the ground through by one less its alpha, so a picture written with straight alpha gets a bright ragged edge.

### The garage shots

The pictures of a car in MY CARS aren't the thumbnail: the game renders them itself when the car joins the garage, a big one (816 x 459) and a small one (192 x 108), and keeps them in the save. Their cameras are in the game's `media\ThumbnailCamSettings.xml`, a line for a car's Id and each picture:

```xml
<Thumb ordinal="414" size="big" posx="14.060672" posy="1.670001" posz="-15.410594" facex="-0.649602" facey="0.028570" facez="0.759737" fov="18.681919" roll="0.000000"/>
```

A car with no line gets the one for `ordinal="-1"`, which is placed for a car about 4.5 m long. The game has lines of its own for 394 of its cars (the bus above is moved 12 m back), but a pack's car has none, so a truck or a bus shows its cab and a wheel. A pack can't bring the file itself: there is one for all cars, and a car's Id is only known on the install.

So a pack gives a car's cameras in `pack.ini`, as the eight numbers of a line in its order (`posx posy posz facex facey facez fov roll`), with spaces or commas between:

```ini
[car MER_Unimog17]
garage_camera_big = 8.520548 1.213333 -10.089935 -0.649602 0.028570 0.759737 18.681919 0.000000
garage_camera_small = 18.296339 0.873712 6.145528 -0.945910 0.041978 -0.321702 11.680755 -0.217202
```

Once the cars have their Ids, the platform adds the lines to the list the game would read (mediaoverride's, mediapc's or the game's own) and writes the result to this Azimuth folder's own layer, or with Extra Options to `eo-media`, where the game reads it first. It's written before the game is given its database, which the game opens before it reads the cameras, so a new car has its cameras from the first start. Either key can be left out: that picture keeps the game's usual camera, as it does when the numbers aren't a camera (not eight numbers, no direction, an angle outside 1 to 120 degrees); the log says which. A platform before this one ignores the keys.

The scene the cameras look at: the car's front points to +x and up is +y, in metres; the car stands with its centre of mass over the origin (not the middle of its body), lifted by its ride height. `pos` is where the camera is, `face` the way it looks, `fov` the picture's vertical angle in degrees, `roll` in degrees; the picture is 16:9. The game's usual cameras are `5.691259 0.714395 -6.314502 -0.649602 0.028570 0.759737 18.681919 0` (big) and `10.195738 0.446348 3.172843 -0.945910 0.041978 -0.321702 11.680755 -0.217202` (small): moving a camera back along its `face` and sideways until the car is in the middle is what the game's own lines do.

A picture the game has already rendered for a car in the garage stays as it is in the save. If a mod sets `ThumbnailCamSettings.xml` itself (`set_file`), the platform leaves that file alone and says so in the log. With Extra Options, a mod of Extra Options' with the file of its own keeps it, and the packs' cars get the game's usual camera.

### Other files

Any file under the pack's `media` is read where the game would read the same path, as with `mediaoverride`: `media\X\path\file` stands for `media\X.zip`'s `path\file`. Where two packs have the same file, the first pack by folder name wins, for zips and their manifest lines too.

### An engine sound of its own

A pack can bring a sound bank of its own for a car's engine: `media\audio\fmodanthem\durango\PG_<name>.bank`, with `<name>` as the car's `Data_Engine.MediaName`. The game loads the bank by that name, but it finds a sound's events only by the paths in its master list, `MasterBank.strings.bank`, never in the bank's own list. So from 2.9.2 the platform reads the string table (the `STDT` chunk) of every `PG_*.bank` a pack has, adds its paths to a copy of the game's `MasterBank.strings.bank`, and puts the copy where the game reads it first: the folder's own layer, or `eo-media` with Extra Options. The game's own file isn't touched, and the copy goes when no pack needs it.

What the bank needs:

- **A string table of its own** with its event paths, such as `event:/Master/PG_Cars/PG_<name>/PG_<name>_Engine`, each with the event's GUID. The game's own car banks have an empty one.
- **GUIDs of its own.** A path the game already has with another GUID, or a GUID it has under another path, is left out, and `platform.log` and the pack's row on the MODS tab say so.
- **FMOD Studio 1.x**, as the game's banks are.

`platform.log` says how many paths each bank added ("car packs: <pack>: PG_<name>.bank: 4 sound path(s) added"). A bank at a stock car's name with that car's own events adds nothing and simply replaces the game's. With Extra Options, a mod of Extra Options' with a `MasterBank.strings.bank` of its own stops this: the packs' sounds aren't added that session, and the log says which mod.

## How it works

At each start, before the game runs, the platform links each pack's `media` folder into `data\titles\1A96545B\tmp\fh2-platform\packs\<pack>` (hard links, so no space is used; copies when the pack is on another drive), writes the merged `zipmanifest.xml` into its layer, and builds the database with the packs' and the mods' statements. A car zip with a `part-ids.txt` is a copy there, with the car's Ids set in its carbin; it's copied again only when the pack's zip changes. When the game first looks up a file, it mounts its layer and then each pack's folder ahead of `mediaoverride`. The game reads only through Azimuth's drives, so that's where its folders have to be ([game-notes.md](game-notes.md#azimuths-drives-and-this-folders-layer)).
