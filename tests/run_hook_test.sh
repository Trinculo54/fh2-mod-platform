#!/usr/bin/env bash
# Runs the hook test under Wine against the real game exe. Needs a build
# with -DFH2MOD_TESTS=ON in build-test/:
#   tests/run_hook_test.sh <forza_durango_release_final.exe> [another game's exe]
# With another Forza game's exe (Forza Motorsport 5's, say), two more launches
# check that the platform leaves that game alone (Azimuth 1.0.1 runs both).
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
b=$root/build-test
exe=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
other=
[ -n "${2:-}" ] && other=$(cd "$(dirname "$2")" && pwd)/$(basename "$2")
phases="plain eo eo-hidden eo-packs eo-packs-slow eo-packs-refused eo-packs-late eo-packs-changed spacers wine-builtin changed-code crash ff"
[ -n "$other" ] && phases="$phases other-game skip-launcher"
status=0
for phase in $phases; do
    dir=$(mktemp -d)
    mkdir -p "$dir/fh2-mods" "$dir/FH2/Mount/media/Stripped/StringTables" "$dir/fh2ff-mods"
    cp "$b/hook_test.exe" "$dir/azimuth.exe"
    cp "$b/d3dcompiler_47.dll" "$dir/"
    # The car packs with Extra Options phases have no mods: only what the platform does to the game's file lookup.
    # eo-packs-slow has GateMod, whose start takes 3 s, so the platform's first write comes after the game's first
    # lookup of its database.
    case $phase in
    eo-packs-slow) cp "$b/GateMod.dll" "$dir/fh2-mods/" ;;
    eo-packs* | spacers) ;;
    # Fast & Furious (the game mapped is FH2's with its header): a mod that asks which game runs, and one that doesn't
    ff) cp "$b/AskMod.dll" "$b/OldMod.dll" "$dir/fh2ff-mods/"
        mkdir -p "$dir/data"
        printf '[launcher]\r\ngame=5a9771a4\r\n[title-5a9771a4]\r\nfolder=FF\r\nname=Forza Horizon 2 Presents Fast & Furious\r\n' > "$dir/data/azimuth.ini" ;;
    *) cp "$b/HookMod.dll" "$b/Legacy.dll" "$dir/fh2-mods/" ;;
    esac
    ln -s "$exe" "$dir/FH2/Mount/forza_durango_release_final.exe"
    mapped=$exe
    args=()
    if [ "$phase" = other-game ] || [ "$phase" = skip-launcher ]; then
        # Azimuth 1.0.1's settings, with Forza Motorsport 5 next to FH2.
        mkdir -p "$dir/data" "$dir/FM5/Mount"
        ln -s "$other" "$dir/FM5/Mount/forza_durango_release_final.exe"
        printf '[launcher]\r\ngame=%s\r\n[title-1a96545b]\r\nfolder=FH2\r\nname=Forza Horizon 2\r\n[title-7b35d917]\r\nfolder=FM5\r\nname=Forza Motorsport 5\r\n' \
            "$([ "$phase" = skip-launcher ] && echo 7b35d917 || echo 1a96545b)" > "$dir/data/azimuth.ini"
        mapped=$other
        [ "$phase" = skip-launcher ] && args=(--skip-launcher)
    fi
    if [ "$phase" = plain ]; then
        # Another mod's game database in mediaoverride (no mod has SQL, so the platform leaves it alone): the database
        # guards go in. In "eo" the game reads its own, and they stay out.
        mkdir -p "$dir/FH2/Mount/mediaoverride/Stripped"
        printf "another mod's database" > "$dir/FH2/Mount/mediaoverride/Stripped/gamedbRC.slt"
    fi
    if [ "$phase" = spacers ]; then
        # A database in mediaoverride with car packs' wheel spacers as the platform makes them (two options for car
        # 3000), and no mod: the platform leaves the file alone, reads the options, and puts its hooks for them in.
        mkdir -p "$dir/FH2/Mount/mediaoverride/Stripped"
        wine "$b/spacers_test.exe" --parts-db "$(winepath -w "$dir/FH2/Mount/mediaoverride/Stripped/gamedbRC.slt" 2>/dev/null)"
    fi
    overrides=
    case $phase in eo-packs*)
        # Extra Options (the stand-in) with its media overrides on, the game's T:\ drive as Azimuth keeps it, and a
        # car pack with one (empty) zip, next to the game's own list of zips.
        cp "$b/winmm.dll" "$dir/"
        overrides="winmm=n,b"
        printf '[Global]\r\nEnabled=1\r\n[Files]\r\nEnableMediaOverrides=1\r\n' > "$dir/FH2_ExtraOptions.ini"
        mkdir -p "$dir/data/titles/1A96545B/tmp/Turn10Temp.scratch" "$dir/fh2-cars/TestPack/media/cars"
        printf 'PK\005\006\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0' > "$dir/fh2-cars/TestPack/media/cars/TEST_Car.zip"
        printf '<ZipFiles>\r\n</ZipFiles>\r\n' > "$dir/FH2/Mount/media/zipmanifest.xml"
        ;;
    esac
    if [ "$phase" = eo ] || [ "$phase" = eo-hidden ] || [ "$phase" = wine-builtin ]; then
        cp "$b/winmm.dll" "$dir/"
        # As on Linux: Extra Options' winmm.dll loads only with this override. Without it (the
        # wine-builtin phase), Wine uses its own winmm.dll and reports the game folder's path for it.
        [ "$phase" != wine-builtin ] && overrides="winmm=n,b"
        # Last launch's log says it's done; this launch's mustn't be taken from it.
        printf 'AZIMUTH: winmm proxy initialized; original TLS helper retained.\r\n' > "$dir/FH2_ExtraOptions.log"
        touch -d '1 hour ago' "$dir/FH2_ExtraOptions.log"
    fi
    echo "==== $phase"
    (cd "$dir" && GATEMOD_INIT_MS=3000 WINEDLLOVERRIDES="$overrides" wine azimuth.exe "$phase" "$(winepath -w "$mapped" 2>/dev/null)" "${args[@]}") || status=1
    rm -rf "$dir"
done
exit $status
