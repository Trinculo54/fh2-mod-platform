# FH2 Mod Platform 2.10.1: release notes

A fix release on top of 2.10.0, for players with Extra Options 0.7. Nothing changes for mod makers: the API is still 14, and every mod built for 2.10.0 or older works as it did.

## For players

### Fixed

- **The MODS tab and Exit Game have their text again with Extra Options 0.7.** The platform waits for Extra Options to finish before it or any mod changes the game's code. It knew that from the second line of Extra Options' log, and from 0.7 that line is something else. So the platform waited its full 20 seconds every time. By then the game had built its pause menu, and the MODS tab's tiles and the Exit Game tile showed their icons with no text. Mods' own changes to the game came in 20 seconds late too. The platform now asks Extra Options for its status and looks for it anywhere in the log, so it goes ahead as soon as Extra Options is done.

Extra Options 0.6 and older, and installs without Extra Options, never had this.

### What to do

Install as always: extract the zip into your Azimuth folder, with Azimuth closed. Every mod's zip ships the platform it was built with, so if you use several mods, extract the one with the newest platform last. An older platform put back by a mod's zip brings the problem back.

### If something looks wrong

`fh2-mods\platform.log` has one of these lines soon after the game starts:

- "hooks: game code is ready (Extra Options has applied its patches)": all is well.
- "hooks: game code is ready (Extra Options didn't say it had finished within 20 seconds of the game being mapped; going ahead)": the problem above. If the first line of the log says 2.10.1 or newer, please report it with this log and `FH2_ExtraOptions.log`.

## For mod makers

Nothing to change. `wait_for_code` returns as soon as Extra Options 0.7 is done, as it did with older ones, instead of after 20 seconds ([api.md](api.md)).

Extra Options starts in Fast & Furious too from 0.7. The platform still goes as without it there: Extra Options adds its own folders below the platform's ([fast-and-furious.md](fast-and-furious.md)).
