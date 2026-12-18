/*
 * fh2game.h -- names for the places in Forza Horizon 2's code and data that mods use
 * (MIT licensed, see LICENSE).
 *
 * Azimuth runs one build of the game: forza_durango_release_final.exe of 24 November 2015
 * (TimeDateStamp 0x565501ED, SizeOfImage 0x3A18000), mapped at 0x140000000. Every FH2_GAME_...
 * below is an offset from the game's base, the address wait_for_code() returns, and logs and
 * crash reports write it as game+offset. FH2_GAME_..._BYTES, where there is one, is what the
 * game has there on disk, as a string, for a check before you hook or call it:
 *
 *     char* game = (char*)api->wait_for_code(30000);
 *     if (game && memcmp(game + FH2_GAME_FORZACAR_KIND, FH2_GAME_FORZACAR_KIND_BYTES,
 *                        sizeof FH2_GAME_FORZACAR_KIND_BYTES - 1) == 0)
 *         api->hook_function(mod, "car kind", game + FH2_GAME_FORZACAR_KIND, detour, &original);
 *
 * The platform checks hooks against the exe on disk too, but a check of your own lets you turn
 * off just the feature that needs it, and say so in your log. Names ending in _AT are an
 * instruction inside a function (for hook_instruction or patch_bytes), _CALL a call instruction
 * (for hook_call), _VTABLE a vtable (its bytes are slot 0, as mapped at 0x140000000); the rest are
 * functions, and data without bytes. Each entry says what it is and which released mods use it.
 *
 * To add one: a pull request with the offset, what it is, what the game has there (read it from
 * the exe on disk), and the mod that uses it. Names follow the game's own class and function
 * names, from its RTTI and strings, where there are some.
 *
 * The platform's own sites are at the end. Don't hook those.
 *
 * Forza Horizon 2 Presents Fast & Furious (the 27 Jul 2015 exe, mods in fh2ff-mods) has most of these at other
 * offsets: api->game_offset(FH2_GAME_...) gives its own (API 14, platform 2.10.0), or 0. The _BYTES below are FH2's:
 * there, the addresses the instructions reach differ, so read what to expect from its exe.
 */
#ifndef FH2GAME_H
#define FH2GAME_H

/* ---- Cars ---------------------------------------------------------------------------------------- */

/* ForzaCar's vtable (RTTI .?AVForzaCar@@); slot 0 is its deleting destructor, 0x14028B380. */
#define FH2_GAME_FORZACAR_VTABLE 0x2C5CB80
#define FH2_GAME_FORZACAR_VTABLE_BYTES "\x80\xB3\x28\x40\x01\x00\x00\x00"

/* int(car): the car's kind (car+0x4D08): 0 the local player's, 1 a Drivatar, 2 traffic, 3 to 5
 * the same in another player's game. */
#define FH2_GAME_FORZACAR_KIND 0xF62280
#define FH2_GAME_FORZACAR_KIND_BYTES "\x8B\x81\x08\x4D\x00\x00\xC3"

/* void*(car): the car's collidable request set (car+0x4C58). */
#define FH2_GAME_FORZACAR_REQUESTS 0xF60510
#define FH2_GAME_FORZACAR_REQUESTS_BYTES "\x48\x8D\x81\x58\x4C\x00\x00\xC3"

/* ~ForzaCar(car), from the deleting destructor, before the car's memory is freed. */
#define FH2_GAME_FORZACAR_DTOR 0x289320
#define FH2_GAME_FORZACAR_DTOR_BYTES "\x48\x89\x4C\x24\x08\x56\x57\x41\x54\x41\x56\x41"

/* ForzaCar vtable slot 0x80: the per-frame update. */
#define FH2_GAME_FORZACAR_UPDATE 0x2A9400
#define FH2_GAME_FORZACAR_UPDATE_BYTES "\x48\x8B\xC4\x48\x89\x58\x18\x57\x48\x81\xEC\xA0"

/* ForzaCar vtable slot 0x130: works out the car's alpha and hands it to its presentation. */
#define FH2_GAME_FORZACAR_APPLY_COLLIDABLE 0x28D930
#define FH2_GAME_FORZACAR_APPLY_COLLIDABLE_BYTES "\x40\x53\x48\x83\xEC\x20\x8B\x05\x8C\x1E\x22\x03"

/* float(self, ForzaCar**): the car's alpha, from the newest request in its set (or a distance
 * fade). */
#define FH2_GAME_FORZACAR_ALPHA 0x28C590
#define FH2_GAME_FORZACAR_ALPHA_BYTES "\x48\x8B\xC4\x57\x48\x81\xEC\xC0\x00\x00\x00\x48"

/* bool(car, float abs_dt): online anti-griefing's rule for the local player's car, which ghosts
 * it. */
#define FH2_GAME_FORZACAR_SHOULD_START_GRIEFING 0x28D350
#define FH2_GAME_FORZACAR_SHOULD_START_GRIEFING_BYTES "\x48\x8B\xC4\x57\x48\x81\xEC\x90\x00\x00\x00\x48"

/* shared_ptr*(set, shared_ptr* out, const std::string* preset): a request handle for a collidable
 * preset, by name. */
#define FH2_GAME_COLLIDABLE_REQUESTS_MAKE 0xF5B420
#define FH2_GAME_COLLIDABLE_REQUESTS_MAKE_BYTES "\x48\x89\x54\x24\x10\x57\x48\x83\xEC\x50\x48\xC7"

/* uint8_t(set, shared_ptr handle): registers a request (and takes the handle over). */
#define FH2_GAME_COLLIDABLE_REQUESTS_ADD 0xF73080
#define FH2_GAME_COLLIDABLE_REQUESTS_ADD_BYTES "\x48\x89\x54\x24\x10\x56\x57\x41\x56\x48\x83\xEC"

/* uint8_t(set, const std::string* preset): removes the request with that preset. */
#define FH2_GAME_COLLIDABLE_REQUESTS_REMOVE 0xF5B890
#define FH2_GAME_COLLIDABLE_REQUESTS_REMOVE_BYTES "\x40\x53\x48\x83\xEC\x30\x4C\x8B\xCA\x48\x8B\x51"

/* void(car): hides a car (its presentation's HideCar). Only the request set's update calls it,
 * when the newest request's alpha drops to 0. */
#define FH2_GAME_CAR_HIDE 0xF649F0
#define FH2_GAME_CAR_HIDE_BYTES "\x40\x53\x48\x83\xEC\x20\x48\x8B\xD9\xC6\x81\xF1"

/* ---- Entity events ------------------------------------------------------------------------------- */

/* void*(entity, const void* symbol): queues an event for an entity. */
#define FH2_GAME_ENTITY_SEND_EVENT 0x190BF90
#define FH2_GAME_ENTITY_SEND_EVENT_BYTES "\x48\x83\xEC\x48\x48\x8D\x05\xBD\x41\x65\x01\x48"

/* void*(entity, const void* symbol, void* data): the same with data. */
#define FH2_GAME_ENTITY_SEND_EVENT_DATA 0x190BFD0
#define FH2_GAME_ENTITY_SEND_EVENT_DATA_BYTES "\x40\x53\x48\x83\xEC\x40\x48\x8B\xD9\xB9\x20\x00"

/* The event's symbol, a global its static initialiser makes. ARSpeedCamera sends it with data at
 * 0x1406B965E. */
#define FH2_GAME_EVENT_SPEED_ZONE_ACTIVATED 0x34BFF20

/* Sent at 0x1406B8EA8. */
#define FH2_GAME_EVENT_SPEED_ZONE_COMPLETED 0x34BFB10

/* Sent at 0x1406A2AF7. */
#define FH2_GAME_EVENT_SPEED_ZONE_ABORTED 0x34BFDB8

/* Sent with data at 0x1406B8A87, once the trap has been passed. */
#define FH2_GAME_EVENT_SPEED_TRAP_ACTIVATED 0x34BFDD8

/* ---- Collision and the world --------------------------------------------------------------------- */

/* CollisionWorld::GetPolys: the triangles a collision query's box touches. WreckingBall (solid
 * pylons). */
#define FH2_GAME_COLLISIONWORLD_GETPOLYS 0x12CC730
#define FH2_GAME_COLLISIONWORLD_GETPOLYS_BYTES "\x48\x8B\xC4\x44\x89\x40\x18\x48\x89\x48\x08\x55"

/* A collision template's grid query (template, box, max, triangles out, vertices out, flag).
 * WreckingBall. */
#define FH2_GAME_COLLISION_TEMPLATE_QUERY 0x12CC1A0
#define FH2_GAME_COLLISION_TEMPLATE_QUERY_BYTES "\x48\x89\x5C\x24\x20\x57\x41\x54\x41\x55\x41\x56"

/* Makes a collision instance's template available. WreckingBall. */
#define FH2_GAME_COLLISION_INSTANCE_TEMPLATE_LOAD 0x12B2500
#define FH2_GAME_COLLISION_INSTANCE_TEMPLATE_LOAD_BYTES "\x40\x57\x48\x83\xEC\x40\x48\xC7\x44\x24\x20\xFE"

/* A definition, by index (a leaf function: no unwind data). WreckingBall. */
#define FH2_GAME_COLLISION_DEFINITION 0x12CC010
#define FH2_GAME_COLLISION_DEFINITION_BYTES "\x48\x8B\x41\x08\x44\x0F\xB7\xC2\xC1\xEA\x10\x4A"

/* A definition's model, by index (a leaf function). WreckingBall. */
#define FH2_GAME_COLLISION_DEFINITION_MODEL 0x12CD300
#define FH2_GAME_COLLISION_DEFINITION_MODEL_BYTES "\x48\x8B\x41\x08\x44\x0F\xB7\xC2\xC1\xEA\x10\x4E"

/* StreamedPhysics::CollisionTemplateResource's vtable. WreckingBall. */
#define FH2_GAME_COLLISIONTEMPLATERESOURCE_VTABLE 0x2EB43C0
#define FH2_GAME_COLLISIONTEMPLATERESOURCE_VTABLE_BYTES "\x50\xF6\x2A\x41\x01\x00\x00\x00"

/* CWorldCollObjMan::AddCell(mgr, msg). WreckingBall. */
#define FH2_GAME_WORLDCOLLOBJMAN_ADD_CELL 0x36A330
#define FH2_GAME_WORLDCOLLOBJMAN_ADD_CELL_BYTES "\x48\x89\x5C\x24\x08\x57\x48\x81\xEC\x80\x00\x00"

/* CWorldCollObjMan::SpawnCell(mgr, cell). WreckingBall. */
#define FH2_GAME_WORLDCOLLOBJMAN_SPAWN_CELL 0x368D90
#define FH2_GAME_WORLDCOLLOBJMAN_SPAWN_CELL_BYTES "\x48\x89\x54\x24\x10\x55\x56\x57\x41\x54\x41\x55"

/* CWorldCollObjMan::MakeDynamic(mgr, obj). WreckingBall. */
#define FH2_GAME_WORLDCOLLOBJMAN_MAKE_DYNAMIC 0x368C60
#define FH2_GAME_WORLDCOLLOBJMAN_MAKE_DYNAMIC_BYTES "\x48\x89\x5C\x24\x10\x48\x89\x6C\x24\x18\x48\x89"

/* CWorldCollObjMan::BreakIntoPieces. WreckingBall. */
#define FH2_GAME_WORLDCOLLOBJMAN_BREAK_INTO_PIECES 0x36AC80
#define FH2_GAME_WORLDCOLLOBJMAN_BREAK_INTO_PIECES_BYTES "\x48\x8B\xC4\x48\x89\x50\x10\x48\x89\x48\x08\x55"

/* An instruction in BreakIntoPieces, where the loose copy's model is picked. WreckingBall. */
#define FH2_GAME_WORLDCOLLOBJMAN_BREAK_MODEL_AT 0x36AEAC
#define FH2_GAME_WORLDCOLLOBJMAN_BREAK_MODEL_AT_BYTES "\x48\x8D\x4D\xC0\x48\x89\x4C\x24\x20"

/* CWorldCollObjMan's update. WreckingBall. */
#define FH2_GAME_WORLDCOLLOBJMAN_UPDATE 0x384C00
#define FH2_GAME_WORLDCOLLOBJMAN_UPDATE_BYTES "\x48\x8B\xC4\x55\x56\x57\x41\x54\x41\x55\x41\x56"

/* CWorldCollObjMan's shutdown (vtable slot 1, and from its destructor). WreckingBall. */
#define FH2_GAME_WORLDCOLLOBJMAN_SHUTDOWN 0x382F20
#define FH2_GAME_WORLDCOLLOBJMAN_SHUTDOWN_BYTES "\x48\x89\x5C\x24\x08\x48\x89\x74\x24\x10\x57\x48"

/* Takes a slot for a new loose object, recycling the farthest loose piece. WreckingBall. */
#define FH2_GAME_WORLDCOLLOBJMAN_RECYCLE_SLOT 0x37A7D0
#define FH2_GAME_WORLDCOLLOBJMAN_RECYCLE_SLOT_BYTES "\x48\x89\x5C\x24\x08\x48\x89\x74\x24\x10\x57\x48"

/* CWorldCollObj's vtable; slot 0 is OnCollision. WreckingBall. */
#define FH2_GAME_WORLDCOLLOBJ_VTABLE 0x2C6A208
#define FH2_GAME_WORLDCOLLOBJ_VTABLE_BYTES "\x30\x82\x37\x40\x01\x00\x00\x00"

/* TrackPresentation11's destructor: the world (track) going away. WreckingBall. */
#define FH2_GAME_TRACKPRESENTATION11_DTOR 0x1377B50
#define FH2_GAME_TRACKPRESENTATION11_DTOR_BYTES "\x48\x89\x4C\x24\x08\x57\x48\x83\xEC\x30\x48\xC7"

/* Presentation11's render node update. WreckingBall. */
#define FH2_GAME_PRESENTATION11_RENDER_NODE_UPDATE 0x13A41E0
#define FH2_GAME_PRESENTATION11_RENDER_NODE_UPDATE_BYTES "\x48\x8B\xC4\x44\x89\x48\x20\x4C\x89\x40\x18\x48"

/* ---- Procedural models (trees and bushes) -------------------------------------------------------- */

/* ProceduralModelsData::Serialize(data, archive). WreckingBall. */
#define FH2_GAME_PROCEDURALMODELSDATA_SERIALIZE 0x1871B90
#define FH2_GAME_PROCEDURALMODELSDATA_SERIALIZE_BYTES "\x40\x57\x48\x83\xEC\x50\x48\xC7\x44\x24\x20\xFE"

/* vector<Group>::resize(vec, n). WreckingBall. */
#define FH2_GAME_PROCEDURAL_GROUPS_RESIZE 0x1881EC0
#define FH2_GAME_PROCEDURAL_GROUPS_RESIZE_BYTES "\x48\x89\x4C\x24\x08\x57\x48\x83\xEC\x40\x48\xC7"

/* Decodes one procedural instance. WreckingBall. */
#define FH2_GAME_PROCEDURAL_DECODE_INSTANCE 0x1874600
#define FH2_GAME_PROCEDURAL_DECODE_INSTANCE_BYTES "\x48\x83\xEC\x48\xC4\xC1\x7B\x12\x00\xC5\x78\x29"

/* Procedural::ProceduralModels' vtable. WreckingBall. */
#define FH2_GAME_PROCEDURALMODELS_VTABLE 0x2F5A300
#define FH2_GAME_PROCEDURALMODELS_VTABLE_BYTES "\xC0\x4E\x88\x41\x01\x00\x00\x00"

/* ---- Skills -------------------------------------------------------------------------------------- */

/* The Destruction skill's vtable (WreckingBall hooks its Load slot). */
#define FH2_GAME_SKILL_DESTRUCTION_VTABLE 0x2D4BBF0
#define FH2_GAME_SKILL_DESTRUCTION_VTABLE_BYTES "\xA0\x98\xA7\x40\x01\x00\x00\x00"

/* The Lumberjack skill's vtable. WreckingBall. */
#define FH2_GAME_SKILL_LUMBERJACK_VTABLE 0x2D4BA28
#define FH2_GAME_SKILL_LUMBERJACK_VTABLE_BYTES "\xA0\x98\xA7\x40\x01\x00\x00\x00"

/* The Sideswipe skill's vtable. WreckingBall. */
#define FH2_GAME_SKILL_SIDESWIPE_VTABLE 0x2D4B270
#define FH2_GAME_SKILL_SIDESWIPE_VTABLE_BYTES "\xA0\x96\xA7\x40\x01\x00\x00\x00"

/* ---- Achievements and HUD notifications ---------------------------------------------------------- */

/* The EtxEventWrite import slot (telemetry events). Azimuth fills it, so there are no bytes to
 * check. Achievements. */
#define FH2_GAME_IMPORT_ETXEVENTWRITE 0x1DD0060

/* An instruction in SetStat, with the stat's new value in registers. Achievements. */
#define FH2_GAME_SETSTAT_AT 0x2F7977
#define FH2_GAME_SETSTAT_AT_BYTES "\x45\x33\xC9\x45\x8D\x41\x20"

/* An instruction in the HUD notification's constructor. Shared, chained by the platform (its pop-ups, API 10)
 * and Achievements; new mods use show_toast. */
#define FH2_GAME_HUD_NOTIFICATION_CTOR_AT 0x73E0B1
#define FH2_GAME_HUD_NOTIFICATION_CTOR_AT_BYTES "\x48\x8D\x8B\xA0\x01\x00\x00"

/* An instruction in the HUD notification's destructor. Shared, chained by the platform (its pop-ups, API 10)
 * and Achievements; new mods use show_toast. */
#define FH2_GAME_HUD_NOTIFICATION_DTOR_AT 0x73F046
#define FH2_GAME_HUD_NOTIFICATION_DTOR_AT_BYTES "\x48\x89\x41\x28\x48\x81\xC1\xA0\x01\x00\x00"

/* An instruction in the AchievementsModule's tick. Shared, chained by the platform (its pop-ups' tick, API 10,
 * and the HUD layer's pump) and Achievements: instruction hooks there chain. */
#define FH2_GAME_ACHIEVEMENTSMODULE_TICK_AT 0x3FCD84
#define FH2_GAME_ACHIEVEMENTSMODULE_TICK_AT_BYTES "\x8B\x81\xA8\x00\x00\x00"

/* MakeDisplayString. Achievements, FH2MP; new mods use show_toast. Its first 16 bytes must stay unpatched:
 * Achievements 1.0.x checks 15 of them in memory, FH2MP 1.2.0 all 16. */
#define FH2_GAME_MAKE_DISPLAY_STRING 0x323310
#define FH2_GAME_MAKE_DISPLAY_STRING_BYTES "\x40\x57\x48\x83\xEC\x30\x48\xC7\x44\x24\x28\xFE"

/* Shows a HUD notification. Achievements; new mods use show_toast, which shares the game's notification with
 * every mod and paces it with the game's own. Its first 16 bytes must stay unpatched: Achievements 1.0.x checks 15
 * of them in memory. */
#define FH2_GAME_SHOW_NOTIFICATION 0x755330
#define FH2_GAME_SHOW_NOTIFICATION_BYTES "\x4C\x89\x4C\x24\x20\x4C\x89\x44\x24\x18\x48\x89"

/* ---- Radio (FMOD) -------------------------------------------------------------------------------- */

/* The call to System::createSound in RadioStreamFmod::load (for hook_call). FH2 Universal Radio. */
#define FH2_GAME_RADIOSTREAMFMOD_LOAD_CREATESOUND_CALL 0x1018A13
#define FH2_GAME_RADIOSTREAMFMOD_LOAD_CREATESOUND_CALL_BYTES "\xE8\x28\xED\x97\x00"

/* The call to Sound::getSubSound in RadioStreamFmod::start (for hook_call). FH2 Universal Radio. */
#define FH2_GAME_RADIOSTREAMFMOD_START_GETSUBSOUND_CALL 0x10221F2
#define FH2_GAME_RADIOSTREAMFMOD_START_GETSUBSOUND_CALL_BYTES "\xE8\x19\xD3\x97\x00"

/* ---- The game's runtime -------------------------------------------------------------------------- */

/* The game's operator new (its own heap, through its own TLS: only the game's threads have it set
 * up). */
#define FH2_GAME_OPERATOR_NEW 0x3229C0
#define FH2_GAME_OPERATOR_NEW_BYTES "\x48\x89\x5C\x24\x08\x57\x48\x83\xEC\x20\x8B\x15"

/* The game's operator delete. */
#define FH2_GAME_OPERATOR_DELETE 0x31C7B0
#define FH2_GAME_OPERATOR_DELETE_BYTES "\x48\x85\xC9\x74\x1D\x53\x48\x83\xEC\x20\x48\x8B"

/* Calls MSVCR110's rand (import slot 0x141DD0A90). */
#define FH2_GAME_RAND 0x1259200
#define FH2_GAME_RAND_BYTES "\x48\x83\xEC\x28\xFF\x15\x86\x78\xB7\x00"

/* ---- The free-roam HUD (the platform's HUD layer preview) ---------------------------------------- */

/* The free-roam HUD page's vtable (the Hud class); slot 0 is its deleting destructor, 0x140D244C0, +0x488
 * runs each time the page is shown and +0x4F8 when it's hidden. Used by the platform's HUD layer
 * (preview). */
#define FH2_GAME_HUD_VTABLE 0x2DEF9C8
#define FH2_GAME_HUD_VTABLE_BYTES "\xC0\x44\xD2\x40\x01\x00\x00\x00"

/* The free-roam HUD page shown (its vtable +0x488): sets page+0x410 = 1. Used by the platform's HUD layer
 * (preview). */
#define FH2_GAME_HUD_SHOWN 0xD38DD0
#define FH2_GAME_HUD_SHOWN_BYTES "\x40\x55\x53\x56\x57\x41\x54\x41\x56\x41\x57\x48"

/* The free-roam HUD page hidden (its vtable +0x4F8): sets page+0x410 = 0. Used by the platform's HUD layer
 * (preview). */
#define FH2_GAME_HUD_HIDDEN 0xD41540
#define FH2_GAME_HUD_HIDDEN_BYTES "\x48\x8B\xC4\x55\x48\x8D\x68\xA1\x48\x81\xEC\xF0"

/* void(HUDModule*): suspends the game's own HUD (its HUDStatusPrioritiserModule's +0xA8 = 1). Used by
 * the platform's HUD layer (preview) for hold_game_hud. */
#define FH2_GAME_HUD_SUSPEND 0x78B0F0
#define FH2_GAME_HUD_SUSPEND_BYTES "\x40\x57\x48\x83\xEC\x50\x48\xC7\x44\x24\x20\xFE"

/* void(HUDModuleAR*): the same for the game's other HUD module. Used by the platform's HUD layer
 * (preview). */
#define FH2_GAME_HUD_SUSPEND_AR 0x78B1A0
#define FH2_GAME_HUD_SUSPEND_AR_BYTES "\x40\x57\x48\x83\xEC\x50\x48\xC7\x44\x24\x20\xFE"

/* void(module): resumes either HUD module (clears the prioritiser's +0xA8). Used by the platform's HUD
 * layer (preview). */
#define FH2_GAME_HUD_RESUME 0x785CD0
#define FH2_GAME_HUD_RESUME_BYTES "\x40\x53\x48\x83\xEC\x30\x48\x8D\x54\x24\x20\x48"

/* void*(size, type): allocates an AVUI object (the game's UI framework). Used by the platform's HUD layer
 * (preview) for its Strings. */
#define FH2_GAME_AVUI_ALLOC 0x14424E0
#define FH2_GAME_AVUI_ALLOC_BYTES "\x48\x89\x5C\x24\x08\x57\x48\x83\xEC\x20\x48\x8B"

/* String(obj, const wchar_t*, length): makes an AVUI String, with one reference. Used by the platform's
 * HUD layer (preview). */
#define FH2_GAME_AVUI_STRING_WIDE 0x1663340
#define FH2_GAME_AVUI_STRING_WIDE_BYTES "\x48\x89\x4C\x24\x08\x57\x41\x56\x41\x57\x48\x83"

/* void(obj, descriptor): raises PropertyChanged, so a page's bindings read the property again. Used by
 * the platform's Mods page and its HUD layer (preview). */
#define FH2_GAME_AVUI_PROPERTY_CHANGED 0xCF9C60
#define FH2_GAME_AVUI_PROPERTY_CHANGED_BYTES "\x40\x57\x48\x83\xEC\x60\x48\xC7\x44\x24\x20\xFE"

/* ---- Text ---------------------------------------------------------------------------------------- */

/* A pointer to the string tables' manager. At its +0x30, the text language's code, an MSVC
 * std::string ("EN", "CHT", "br"...: short, so in place, its length at +0x40), set once the game
 * has read its language option. The platform's game_language() (API 10) reads it for you.
 * Extra Options, FH2 ANNA. */
#define FH2_GAME_STRING_TABLES 0x3662990

/* ---- The platform's own ----------------------------------------------------------------------- */

/* Hooked, patched or called by the platform. Don't hook these, patch them or check their bytes in
 * memory: use the platform's settings, pages, title-screen entries, pop-ups and HUD and pad layers
 * instead. docs/game-notes.md ("Sites the platform hooks") says when each goes in.
 *
 * The menus, every session their code matches: AVUI::Type::FindProperty game+0x157FF60; the Settings
 * page's tile wiring 0xDC8A60 (which calls 0xD9FC10, and its HUD tile 0xDC6C40); the HUD options
 * page's scene record 0xB3A3E0 (its factory 0xB0B990 makes the page from it) and its vtable slots
 * game+0x2DF06C0 (+0x488) and 0x2DF07B0 (+0x578); the pause menu's tile wiring 0xDC6E30 (which calls
 * 0xD9F9F0); the Marketplace handlers 0xDBD720, 0xDBDD00, 0xDBDD60 and 0xDBFE40; and the Marketplace
 * tab's five byte patches at 0xDDACAD, 0xDDAE1F, 0xDDB2F5, 0xDDB910 and 0xDDBB3E.
 *
 * When something needs them: the Achievements tile's calls 0xDBD635 and 0xDBF185 (a mod's page takes
 * the tile); the title screen's buttons, Splash vtable +0x578 at game+0x2E53940 (a mod added an
 * entry); the free-roam HUD's +0x488 slot game+0x2DEFE50 (the platform's notices on the HUD); and the
 * media resolver's slot game+0x2E6EF28 (without Extra Options).
 *
 * New in 2.9.0, each only in a session that needs it: for pop-ups and tips (API 10, when a mod
 * declared them with ui_uses, or with Developer=1), FH2_GAME_ACHIEVEMENTSMODULE_TICK_AT,
 * FH2_GAME_HUD_NOTIFICATION_CTOR_AT and _DTOR_AT (shared with Achievements: instruction hooks there
 * chain), the three calls of the minor-notification gate game+0x754920 at game+0x75542C, 0x7555A5 and
 * 0x750FB1, and the free-roam HUD's vtable slots +0x488, +0x4F8 and 0 (game+0x2DEFE50, 0x2DEFEC0 and
 * 0x2DEF9C8); for play_ui_sound from outside a mod's callbacks, the tick; for the HUD layer (preview,
 * when a mod adds a layer), the tick and the same three HUD slots; for the pad layer (preview, when a
 * mod adds one), game+0x10768D0; and for the database guard (when the game reads a database a car
 * pack or mod changed), DriveTrainConverter's two type checks at game+0xB99CA0 and 0xB99D74; and for
 * the pause menu's Exit Game tile, the call that makes the menu's navigation grid at game+0xDC6F29
 * and the constructor of a grid's cell at game+0x1400030.
 *
 * New in 2.9.3: the COMMUNITY tab's FORZA HUB tile handler game+0xDBE2D0 (a mod's page takes the
 * tile), and the free-roam stateflow's States::WaitForPause update, the vtable slot
 * game+0x2D2F6F8 +0x70 (open_map, fast_travel and close_menus, every session the map button's code
 * matches).
 *
 * New in 2.9.4, for the Modded category (when the game reads a database with it), the four sites that format the
 * category filter of pages opened on one category, at game+0x910F82, 0xCA57E3, 0xCCA885 and 0xCCA961, and
 * the CAR TYPE filter's check of its entries at game+0xC967DB and its test of a car at game+0xDB115D;
 * and for car packs' wheel spacers (when the game reads a database with them), the game's SQLite
 * sqlite3Prepare at game+0x3CDC0 and two places in the car build, game+0x10567FB and 0x1058645; and for
 * player_car_id (API 13), every session its code matches, an instruction hook in ForzaCar's update at
 * game+0x2A9436 (it only reads: others there chain). */

#endif /* FH2GAME_H */
