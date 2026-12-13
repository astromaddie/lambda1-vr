#!/usr/bin/env python3
"""Start Lambda1VR with the original Steam files and per-user saves."""
import os
from pathlib import Path
import re
import shutil
import sys
import tempfile
from zipfile import ZipFile


GAMES = {
    "valve": ("Half-Life", 70, "c0a0"),
    "bshift": ("Blue Shift", 130, "ba_tram1"),
    "gearbox": ("Opposing Force", 50, "of0a0"),
}


def vdf_values(path, key):
    if not path.is_file():
        return []
    contents = path.read_text(errors="replace")
    return [value.replace(r"\\", "\\") for value in
            re.findall(r'"' + key + r'"\s*"((?:\\.|[^"\\])*)"', contents, re.I)]


def game_directory(folder):
    title, appid, start = GAMES[folder]
    steam = Path.home() / ".local/share/Steam"
    for root in [steam, *map(Path, vdf_values(steam / "steamapps/libraryfolders.vdf", "path"))]:
        apps = root / "steamapps"
        for name in vdf_values(apps / "appmanifest_70.acf", "installdir"):
            game = apps / "common" / name
            if ((game / "valve/maps/c0a0.bsp").is_file()
                    and (game / folder / "maps" / f"{start}.bsp").is_file()):
                return game
    sys.exit(f"Install {title} (Steam app {appid}) alongside Half-Life before launching Lambda1VR.")


def copy_missing(src, dst):
    if not Path(dst).exists():
        shutil.copy2(src, dst)
    return dst


def profile(here):
    user = Path(os.getenv("XDG_DATA_HOME") or Path.home() / ".local/share") / "Lambda1VR"
    user.mkdir(parents=True, exist_ok=True)
    valve = user / "valve"
    if not valve.exists():
        old = Path.home() / "Documents/Lambda1VR/valve"
        with tempfile.TemporaryDirectory(dir=user) as tmp:
            staging = Path(tmp) / "valve"
            if old.is_dir():
                shutil.copytree(old, staging, ignore=shutil.ignore_patterns(
                    "*.so", "*.dll", "opengl.cfg*", "video.cfg*", "demoheader.tmp"))
                # Ignore the Android renderer's archived VBO default on import.
                config = staging / "config.cfg"
                if config.is_file():
                    config.write_bytes(re.sub(rb'(?m)^r_vbo[ \t]+"0"[ \t]*\r?$\n?', b"", config.read_bytes()))
            shutil.copytree(here / "defaults", staging, dirs_exist_ok=True,
                            copy_function=copy_missing)
            # The old Android profile can contain Quest instructions on this tile.
            tile = Path("resource/background/800_1_a_loading.tga")
            if (here / "defaults" / tile).is_file():
                shutil.copy2(here / "defaults" / tile, staging / tile)
            staging.rename(valve)
    return user


def import_background(user, archive):
    # Steam's 800x600 tiles can be black. Use the same background as the APK,
    # with Frame controls on the first tile. Fill gaps on older profiles too.
    rel = Path("resource/background")
    dest = user / "valve" / rel
    first = "800_1_a_loading.tga"
    help_tile = Path(__file__).resolve().parent / "defaults" / rel / first
    if help_tile.is_file():
        dest.mkdir(parents=True, exist_ok=True)
        copy_missing(help_tile, dest / first)
    for entry in archive.namelist():
        if not re.fullmatch(r"assets/background/800_[123]_[abcd]_loading\.tga", entry):
            continue
        name = Path(entry).name
        if name != first and not (dest / name).exists():
            dest.mkdir(parents=True, exist_ok=True)
            (dest / name).write_bytes(archive.read(entry))


def import_models(user, folder):
    # Xash may already have created an empty directory or gameinfo.txt.
    dest = user / folder
    dest.mkdir(exist_ok=True)
    for name in (("config.cfg", "commands.lst", "keyboard.cfg") if folder != "valve" else ()):
        src = user / "valve" / name
        if src.is_file():
            copy_missing(src, dest / name)

    # The two campaigns override different models. Only import the VR assets
    # from the local Android build. Steam supplies the rest through XASH3D_RODIR.
    apk = Path(__file__).resolve().parent / "models.apk"
    if not apk.is_file():
        apk = Path.home() / "devkit-game/Lambda1VR/Lambda1VR.apk"
    if not apk.is_file():
        return
    with ZipFile(apk) as archive:
        import_background(user, archive)
        if (dest / "models/no_copy").exists():
            return
        # Expansion maps can shadow the base VR models with desktop ones.
        # Prefer the campaign replacements (e.g. Barney's hand) over shared assets.
        for prefix in (Path("assets", folder), Path("assets")):
            for name in archive.namelist():
                path = Path(name)
                if not path.is_relative_to(prefix) or ".." in path.parts:
                    continue
                rel = path.relative_to(prefix)
                if (not rel.parts or rel.parts[0] not in ("models", "sound", "sprites")
                        or rel.suffix not in (".mdl", ".wav", ".spr", ".tga")):
                    continue
                target = dest / rel
                if not target.exists():
                    target.parent.mkdir(parents=True, exist_ok=True)
                    target.write_bytes(archive.read(name))


def main(args):
    here = Path(__file__).resolve().parent
    folder = "valve"
    if "-game" in args:
        i = args.index("-game")
        if args.count("-game") != 1 or i + 1 == len(args) or args[i + 1] not in GAMES:
            sys.exit("Use -game valve, -game bshift or -game gearbox.")
        folder = args[i + 1]
        del args[i:i + 2]

    game = game_directory(folder)
    user = profile(here)
    if folder != "valve":
        modules = here / "lib" / folder
        for name in ("libclient.so", "libserver.so"):
            if not (modules / name).is_file():
                sys.exit(f"Missing native game module {modules / name}")
        # Override the engine's lib/ RUNPATH for the two game libraries only.
        old = os.getenv("LD_LIBRARY_PATH")
        os.environ["LD_LIBRARY_PATH"] = str(modules) + (os.pathsep + old if old else "")
    import_models(user, folder)
    os.environ.update(XASH3D_BASEDIR=str(user), XASH3D_RODIR=str(game),
                      XASH3D_GAMEDIR=folder, SDL_VIDEODRIVER="x11")
    # Turnip can lose moving geometry on the Frame's tiled render path.
    # Use system memory for this game only. Leave explicit GMEM overrides alone.
    flags = os.getenv("TU_DEBUG", "")
    if not {"sysmem", "gmem"}.intersection(re.split(r"[,\s]+", flags)):
        os.environ["TU_DEBUG"] = flags + ",sysmem" if flags else "sysmem"
    os.chdir(user)
    binary = str(here / "Lambda1VR")
    os.execv(binary, [binary, "-game", folder, *args])


if __name__ == "__main__":
    main(sys.argv[1:])
