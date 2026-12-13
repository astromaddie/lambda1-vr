#!/usr/bin/env python3
"""Install the Frame release from an extracted ZIP. All user data stays outside the program."""
import argparse
import hashlib
import os
from pathlib import Path
import platform
import shutil
import subprocess
import sys
import tempfile
import time

from steam import register, stopped

ROOT = Path(__file__).resolve().parent
HOME = Path.home()
STEAM = HOME / ".local/share/Steam"
TARGET = HOME / "Games" / "Lambda1VR"
TITLE = "Lambda1VR"
RUNTIME = "SteamLinuxRuntime_4-arm64"


def require(ok, message):
    if not ok:
        raise ValueError(message)


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def verify():
    found = set()
    for line in (ROOT / "files.sha256").read_text().splitlines():
        sha, name = line.split("  ", 1)
        path = ROOT / name
        require(path.resolve().is_relative_to(ROOT) and path.is_file() and not path.is_symlink()
                and digest(path) == sha, f"Damaged or missing file: {name}")
        found.add(name)
    payload = ROOT / "package"
    for path in payload.rglob("*"):
        require(not path.is_symlink() and (path.is_dir() or str(path.relative_to(ROOT)) in found),
                f"Unexpected file in package: {path}")


def prepare(args, stage):
    from urllib.request import urlopen
    # Use the launcher's own Steam library and opening-map checks for every entry.
    import runpy
    import sys
    launcher = runpy.run_path(str(stage / "launch.py"), run_name="campaigns")
    entries = []
    for folder, title in (("valve", "Half-Life VR"), ("bshift", "Half-Life: Blue Shift VR"),
                          ("gearbox", "Half-Life: Opposing Force VR")):
        try:
            launcher["game_directory"](folder)
        except SystemExit as error:
            if folder == "valve":
                raise
            print("Skipping", title, "-", error)
            continue
        path = folder + ".sh"
        (stage / path).write_text('#!/bin/bash\ncd "$(dirname "$0")" || exit 1\nexec ./launch.py -game ' + folder + ' "$@"\n')
        entries.append((title, path, RUNTIME))
    (stage / "Lambda1VR").chmod(0o755)
    (stage / "launch.py").chmod(0o755)
    apk = stage / "models.apk"
    expected = "23e0d2ecb230ca49a4e23bead213735c3ac6097cf46aa741fac76b184adece48"
    if args.assets:
        shutil.copyfile(args.assets, apk)
    elif (TARGET / "models.apk").is_file() and digest(TARGET / "models.apk") == expected:
        shutil.copyfile(TARGET / "models.apk", apk)
    else:
        print("Downloading Team Beef's Lambda1VR 1.7.4 for the VR models")
        url = "https://github.com/Team-Beef-Studios/Lambda1VR/releases/download/v1.7.4/lambda1vr-v1.7.4.apk"
        with urlopen(url, timeout=90) as response, apk.open("wb") as out:
            shutil.copyfileobj(response, out)
    require(digest(apk) == expected, "Wrong model archive. Use Team Beef's v1.7.4 APK.")
    return entries


def install(args):
    verify()
    if args.check:
        print("Verified installer files for", TITLE)
        return
    require(platform.system() == "Linux" and platform.machine() == "aarch64",
            "Run this in a terminal on Steam Frame.")
    if not args.no_shortcut:
        stopped()
    require(subprocess.run(["pgrep", "-f", "[r]eaper SteamLaunch"], stdout=subprocess.DEVNULL).returncode == 1,
            "Close running games first.")
    require(not TARGET.is_symlink(), f"Refusing to replace a link at {TARGET}")
    marker = TARGET / ".frame-install"
    if TARGET.exists():
        require(marker.is_file() and marker.read_text() == TITLE,
                f"Back up the existing folder {TARGET} before installing.")
    TARGET.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=TARGET.parent) as work:
        stage = Path(work) / "install"
        stage.mkdir()
        if (ROOT / "package").is_dir():
            shutil.copytree(ROOT / "package", stage, dirs_exist_ok=True)
        entries = prepare(args, stage)
        (stage / ".frame-install").write_text(TITLE)
        for _, path, _ in entries:
            (stage / path).chmod(0o755)
        previous = TARGET.with_name(TARGET.name + ".previous-" + str(time.time_ns()))
        if TARGET.exists():
            TARGET.rename(previous)
        try:
            stage.rename(TARGET)
            if not args.no_shortcut:
                register([(name, TARGET / path, tool) for name, path, tool in entries], STEAM)
        except BaseException:
            if TARGET.exists():
                TARGET.rename(stage)
            if previous.exists():
                previous.rename(TARGET)
            raise
        if previous.exists():
            print("Previous version saved in", previous)
    for name, path, tool in entries:
        print(name, TARGET / path, tool, sep="  ")
    print("Start Steam and open the game from your library." if not args.no_shortcut else
          "Add the paths above as non-Steam games, enable VR and select the indicated compatibility tool.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true", help="verify the download without installing")
    parser.add_argument("--no-shortcut", action="store_true", help="leave Steam files alone")
    parser.add_argument("--assets", type=Path, help="local Team Beef 1.7.4 APK")
    try:
        install(parser.parse_args())
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        sys.exit(str(error))
