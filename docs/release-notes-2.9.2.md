# FH2 Mod Platform 2.9.2: release notes

A fix release on top of 2.9.1, for players with car packs and Extra Options. Nothing changes for mod makers: the API is still 11.

## For players

### Fixed

- **Free roam no longer stutters with car packs installed.** With Extra Options loaded, every car pack in `fh2-cars` is a folder of its own that the game looks in. Each time a Drivatar's car loaded in free roam, the game asked every one of those folders whether each of the car's files was there, and every question went to the disk: about 4,000 of them in a single frame with four packs, a stutter of 50 to 200 ms every few seconds. Each pack now makes a list of its files when the game starts and answers "not here" from it, so only the files a pack really has are looked for on the disk. In a test with four packs, the share of seconds with a frame over 40 ms went from about one in ten to one in two hundred and fifty, and the pack cars load as before.

### What to do

Install as always: extract the zip into your Azimuth folder, with Azimuth closed. Every mod's zip ships the platform it was built with, so if you use several mods, extract the one with the newest platform last.

If you also use Extra Options' own car mods, update Extra Options to 0.6.1 or later: it does the same for its mod folders.

### If something looks wrong

The fix checks itself: each pack's first 500 answers are also looked up on the disk, and if any disagrees, that pack goes back to the disk for the rest of the session. `fh2-mods\platform.log` then has a line saying "...'s list of files disagreed with the disk" and the file it was about. A minute and two minutes into a session it also says, for each pack, how many questions its list answered without the disk.

## For mod makers

Nothing to change: no new API, no header changes. Car packs without Extra Options (the platform's own media layer on Azimuth 1.0 or later) are unchanged; the stutter there was not measured.

## Known limitations

- **Only car packs read with Extra Options have the lists.** eo-media (the packs' merged zip list and database) and the platform's own layer still look on the disk.
- **A pack changed while the game runs isn't seen** until the next start, as before: packs are copied to the temp drive at start.
- Everything in [2.9.1's known limitations](release-notes-2.9.1.md#known-limitations) still holds.
