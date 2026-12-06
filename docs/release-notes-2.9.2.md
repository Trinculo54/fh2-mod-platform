# FH2 Mod Platform 2.9.2: release notes

A fix release on top of 2.9.1, for players with car packs and Extra Options, and one addition for car pack makers: a pack car can have an engine sound bank of its own. Nothing changes for mod makers: the API is still 11.

## For players

### Fixed

- **Free roam no longer stutters with car packs installed.** With Extra Options loaded, every car pack in `fh2-cars` is a folder of its own that the game looks in. Each time a Drivatar's car loaded in free roam, the game asked every one of those folders whether each of the car's files was there, and every question went to the disk: about 4,000 of them in a single frame with four packs, a stutter of 50 to 200 ms every few seconds. Each pack now makes a list of its files when the game starts and answers "not here" from it, so only the files a pack really has are looked for on the disk. In a test with four packs, the share of seconds with a frame over 40 ms went from about one in ten to one in two hundred and fifty, and the pack cars load as before.
- **Car packs are no longer lost when a mod is slow to start.** With Extra Options, the packs' cars are in a database the platform writes once every mod has started. A mod with a slow start, or packs whose files had just changed, could let the game ask for its database first, and the packs were then missing for that session ("The game asked for its database before the car packs' was ready" in `fh2-mods\platform.log`). The game now waits for the platform's database, for up to two minutes, and the log says how long it waited.

### New

- **A car pack's own engine sound is heard.** A pack can bring a sound bank of its own for a car's engine (`PG_<name>.bank`), but the game only finds a sound whose name is in its master list of sound names, so such a car was silent. The platform now adds the names in each pack's bank to a copy of that list as the game starts; the game's own file isn't changed. `fh2-mods\platform.log` says how many names each bank added.

### What to do

Install as always: extract the zip into your Azimuth folder, with Azimuth closed. Every mod's zip ships the platform it was built with, so if you use several mods, extract the one with the newest platform last.

If you also use Extra Options' own car mods, update Extra Options to 0.6.1 or later: it does the same for its mod folders.

### If something looks wrong

The fix checks itself: each pack's first 500 answers are also looked up on the disk, and if any disagrees, that pack goes back to the disk for the rest of the session. `fh2-mods\platform.log` then has a line saying "...'s list of files disagreed with the disk" and the file it was about. A minute and two minutes into a session it also says, for each pack, how many questions its list answered without the disk.

## For mod makers

Nothing to change: no new API, no header changes. For car pack makers, [car-packs.md](car-packs.md#an-engine-sound-of-its-own) says what a pack's own engine sound bank needs. Car packs without Extra Options (the platform's own media layer on Azimuth 1.0 or later) are unchanged; the stutter there was not measured.

## Known limitations

- **Only car packs read with Extra Options have the lists.** eo-media (the packs' merged zip list and database) and the platform's own layer still look on the disk.
- **A pack's engine sound bank has to be FMOD Studio 1.x with its own GUIDs and string table.** A path or GUID that clashes with the game's or another pack's is left out, and the log says so.
- **A pack changed while the game runs isn't seen** until the next start, as before: packs are copied to the temp drive at start.
- Everything in [2.9.1's known limitations](release-notes-2.9.1.md#known-limitations) still holds.
