# FH2 Mod Platform 2.9.3: release notes

A release for mod makers, made for EventLab's route creator. API 12 lets a page send the player straight back to driving, and a page of your own design gets the View button, 128 slots and message boxes without a Back item. The HUD canvas takes far more numbers, texts and switches. A mod's page can now take over the FORZA HUB tile. Nothing changes for players who don't use a mod that needs these, and every mod built for 2.9.2 or older works as it did.

## For players

### New

- **The FORZA HUB tile can open a mod's page.** On PC, the COMMUNITY tab's FORZA HUB tile did nothing (on the Xbox it opened the Forza Hub app). A mod can now put its own page there, as it already could with ACHIEVEMENTS; EventLab is the first. The PORSCHE tab's FORZA HUB tile is left as the game has it. Without a mod that uses the tile, nothing changes.

### Fixed

- **The HUD layer was missing after a quick start.** If you pressed A at the title screen straight away, the game could build its HUD before the platform was ready for it: with many mods installed, the platform's hook that hands pages its values went in seconds after the game started, behind every mod's hooks, and the HUD layer's own code checks took several seconds more. The HUD was then built without the layer for the whole session, so mods that draw on it (EventLab's screens, NitroSystem's effects) showed nothing until a restart. That hook now goes in first, as the game's code becomes ready and before any mod's hooks, and a page the game builds before the platform's checks are done waits for them on its loading screen (a second or two, at most 15). The HUD layer is always there now, and so are mods' texts on pages the game builds that early.

### What to do

Install as always: extract the zip into your Azimuth folder, with Azimuth closed. Every mod's zip ships the platform it was built with, so if you use several mods, extract the one with the newest platform last.

## For mod makers

Everything below is added: nothing you use changes. Check `api_version >= 12` (or `api->size`) before using the new members.

### API 12

- **`close_menus`.** From a tile page's `on_button`, or the `on_choose` of a message box shown over it: once the callback returns, the page closes, the pause menu goes with it and the game unpauses, as the pause menu's own B does it. For a page whose action starts something in the world (a mode, an editor, a drive), so the player doesn't back out page by page. No presses are faked: the page's `back` goes through a check in the platform's `pause.xml` that takes the stateflow's `unpause_and_exit_to_hud` path. See [Closing the menus](api.md#closing-the-menus-api-12).
- **`open_map` and `fast_travel`.** The game's map, as its map button opens it, and the game's own fast travel to a point, over its loading screen, from free roam. See [The map and fast travel](api.md#the-map-and-fast-travel-api-12).
- **`set_page_tile_icon`.** The icon on your page's tile, in place of the game's: a texture path, one of the game's or your own. Only your tile changes. From `fh2mod_init`. See [A tile's icon](api.md#a-tiles-icon-api-12).
- **`FH2MessageBox.no_back`.** Nonzero leaves the Back item out of a box whose choices fit one page, for a box that only tells the player something (its one choice "OK"). B still closes it, and `on_choose` gets `FH2_BOX_BACK`. The member is new at the end of the struct; an older platform ignores it.
- **The View button** reaches a page of your own design's `on_button` as `FH2_BUTTON_VIEW`.
- **128 slots a page** (`FH2_PAGE_SLOTS`), up from 16.

### Pages

- **`set_page_slot` from a box's `on_choose`** over your page now shows on the page at once, as it does from `on_button` (before, it was only stored).
- **`set_page_slot` and `focus_page_element` from a thread of your own** (a keyboard's answer, a file watcher) while the page is up now show at the game's next tick, as `page_text_changed` does. Before, they were only stored until the page's next button press, so a mod had to wait for the player.
- **`focus_page_element` from a box's `on_choose`, or from the page's `on_open`,** is kept and applied by the page's next button press, which goes no further: the box is gone by then, and on `on_open` the page isn't up yet. It returns 1 when it's kept.
- **`"ForzaHub"`** is a new value for `FH2Page.tile`: the COMMUNITY tab's FORZA HUB tile. One mod per tile, as for `"Achievements"`. A page on it gets the row hint "Open it from Pause > COMMUNITY > FORZA HUB." (in English until translations have it).

### The HUD canvas (preview)

A canvas can show pictures: a `local:FZMaterial`'s `ImageSource`, a texture path written out or bound to one of its texts (`{Binding T<i>}`), so the picture changes with the text.

The canvas's limits are much higher: 512 numbers (`N0` to `N511`), 96 texts (`T0` to `T95`) of 256 characters each, 32 switches (`B0` to `B31`) and 1024 bindings in its XAML. The HUD page as a whole takes 4096 bindings, up from 640. The interface is still version 3. On 2.9.1 and 2.9.2 the limits were 32 numbers, 16 texts of 64 characters, 16 switches and 64 bindings, and a canvas over them is left out of the HUD page, so a mod that needs the new limits should check `api->platform_version` for 2.9.3 or later. A frame that changes many values still costs about 0.04 ms for each one told ([cost](hud-layer-preview.md)), so keep the numbers that move every frame few.

### Building against the 2.9.3 headers

- `FH2_PAGE_SLOTS` is now 128. A mod that uses slots 16 to 127 gets 0 from `set_page_slot` and `get_page_slot` for them on an older platform, and the page's bindings to them find nothing.
- `FH2_HUD_CANVAS_NUMBERS`, `_TEXTS`, `_SWITCHES` and `_BINDINGS` are the new limits: on an older platform the old ones hold (above).

## Known limitations

- **`close_menus` uses one of the game's own sticky flags,** `CarMeetEnteredViaQuitShowdownForSolo`, which only the car meet otherwise sets. It is set only for the moment the page takes to go back, and cleared on the way, but a mod that also changes the car meet's flow should know it's there. It returns 0 in a session where the platform couldn't put the check in its `pause.xml`, and the page then stays.
- Everything in [2.9.2's known limitations](release-notes-2.9.2.md#known-limitations) still holds.
