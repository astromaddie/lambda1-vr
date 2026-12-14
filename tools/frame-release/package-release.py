#!/usr/bin/env python3
"""Pack only the release files listed below. Run with PROGRAM_DIRECTORY OUTPUT_DIRECTORY."""
from pathlib import Path
import hashlib
import sys
from zipfile import ZipFile, ZipInfo, ZIP_DEFLATED

NAME = "Lambda1VR-v0.2.1-rc3-SteamFrame"
HERE = Path(__file__).resolve().parent
INSTALLER = ['install-lambda1vr.sh',
 'install.py',
 'README.md',
 'steam.py',
 'notices/GPL.txt',
 'notices/Half-Life-SDK.txt',
 'notices/OpenXR.txt',
 'notices/Opposing-Force-SDK.txt',
 'notices/Xash3D.txt']
PROGRAM = ['Lambda1VR',
 'defaults/commands.lst',
 'defaults/config.cfg',
 'defaults/resource/background/800_1_a_loading.tga',
 'defaults/sprites/pointer.tga',
 'defaults/sprites/s_stealth.spr',
 'defaults/sprites/scope.tga',
 'defaults/sprites/vignette.tga',
 'extras.pak',
 'launch.py',
 'lib/bshift/libclient.so',
 'lib/bshift/libserver.so',
 'lib/gearbox/libclient.so',
 'lib/gearbox/libserver.so',
 'lib/libclient.so',
 'lib/libmenu.so',
 'lib/libopenxr_loader.so.1',
 'lib/libserver.so']


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    program, output = map(Path, sys.argv[1:])
    output.mkdir(parents=True, exist_ok=True)
    target = output / (NAME + "-install.zip")
    listing = []
    with ZipFile(target, "w") as archive:
        def add(name, data):
            item = ZipInfo(NAME + "/" + name)
            item.create_system = 3
            item.external_attr = (0o100755 if name.endswith((".sh", ".py")) else 0o100644) << 16
            archive.writestr(item, data, compress_type=ZIP_DEFLATED)
            listing.append(hashlib.sha256(data).hexdigest() + "  " + name + "\n")
        for path in INSTALLER:
            if path == "README.md":
                base = HERE.parent.parent if HERE.name == "frame-release" else HERE.parent
            elif path in ("changes.json", "prepare-source.py"):
                base = HERE.parent
            else:
                base = HERE
            add(path, (base / path).read_bytes())
        for path in PROGRAM:
            src = program / path
            if not src.is_file() or src.is_symlink() or not src.resolve().is_relative_to(program.resolve()):
                sys.exit(f"Missing or unsafe program component {path}")
            data = src.read_bytes()
            if (".so" in src.name or src.name in ("ironwail", "Doom3Frame", "Lambda1VR", "mw3", "mw3pm")) and (
                    data[:6] != b"\x7fELF\x02\x01" or data[18:20] != b"\xb7\x00"):
                sys.exit(f"Expected a Linux ARM64 binary for {path}")
            add("package/" + path, data)
        add("files.sha256", "".join(listing).encode())
    with target.open("rb") as stream:
        sha = hashlib.file_digest(stream, "sha256").hexdigest()
    (output / "SHA256SUMS").write_text(sha + "  " + target.name + "\n")
    print(target, sha)


if __name__ == "__main__":
    main()
