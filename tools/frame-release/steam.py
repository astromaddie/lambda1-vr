"""Register ordinary VR shortcuts while Steam is closed. Keep other entries intact."""
import binascii
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import tempfile
import time


def stopped():
    if subprocess.run(["pgrep", "-x", "steam"], stdout=subprocess.DEVNULL).returncode == 0:
        raise SystemExit("Exit Steam fully before installing, or use --no-shortcut.")


def record_end(data, pos):
    while data[pos] != 8:
        kind = data[pos]
        pos = data.index(b"\0", pos + 1) + 1
        if kind == 0:
            pos = record_end(data, pos)
        elif kind == 1:
            pos = data.index(b"\0", pos) + 1
        elif kind in (2, 3, 4, 6):
            pos += 4
        elif kind == 7:
            pos += 8
        else:
            raise ValueError("Unknown shortcut data type. Steam files left alone.")
    return pos + 1


def add_entry(data, name, exe, tool, config):
    quote = '"' + str(exe) + '"'
    app = (binascii.crc32((quote + name).encode()) | 0x80000000)
    if not data.startswith(b"\0shortcuts\0") or not data.endswith(b"\x08\x08"):
        raise ValueError("Unrecognized shortcuts file")
    pos, index = len(b"\0shortcuts\0"), 0
    while data[pos] == 0:
        start = data.index(b"\0", pos + 1) + 1
        index = max(index, int(data[pos+1:start-1]) + 1)
        pos = record_end(data, start)
        entry = data[start:pos].lower()
        if b"\x01appname\0" + name.encode().lower() + b"\0" in entry:
            if b"\x01exe\0" + quote.encode().lower() + b"\0" not in entry:
                raise ValueError(f"Steam already has a different {name} shortcut. Rename it first.")
            return data, config
    if pos != len(data) - 2:
        raise ValueError("Unexpected trailing shortcut data")
    def string(value):
        return str(value).encode() + b"\0"
    new = b"\0" + string(index)
    for key, value in [("appid", app), ("AppName", name), ("Exe", quote),
                       ("StartDir", '"' + str(exe.parent) + '"'), ("icon", ""),
                       ("ShortcutPath", ""), ("LaunchOptions", ""), ("IsHidden", 0),
                       ("AllowDesktopConfig", 1), ("AllowOverlay", 1), ("OpenVR", 1),
                       ("Devkit", 0), ("DevkitGameID", ""), ("LastPlayTime", 0)]:
        if isinstance(value, int):
            new += b"\x02" + string(key) + struct.pack("<I", value)
        else:
            new += b"\x01" + string(key) + string(value)
    new += b"\0tags\0\x08\x08"
    match = re.search(rb'(?mi)^([ \t]*)"CompatToolMapping"\s*\{\r?\n', config)
    if not match:
        raise ValueError("Missing Steam compatibility settings. Enable Steam Play or use --no-shortcut.")
    tail = config[match.end():]
    tabs = match[1] + b"\t"
    mapping = tail.split(b'\n' + match[1] + b'}', 1)[0]
    if b'"%d"' % app not in mapping:
        lines = [f'"{app}"', '{', f'\t"name"\t\t"{tool}"', '\t"config"\t\t""', '\t"priority"\t\t"250"', '}']
        config = config[:match.end()] + b''.join(tabs + line.encode() + b'\n' for line in lines) + tail
    return data[:pos] + new + data[pos:], config


def register(entries, root):
    stopped()
    cfg = root / "config/config.vdf"
    original = cfg.read_bytes()
    config = original
    targets = [p for p in (root / "userdata").glob("*/config") if p.parent.name.isdigit() and p.parent.name != "0"]
    if not targets:
        raise ValueError("Sign in to Steam once and exit before adding shortcuts.")
    changes = []
    for folder in targets:
        path = folder / "shortcuts.vdf"
        old = path.read_bytes() if path.exists() else None
        data = old if old is not None else b"\0shortcuts\0\x08\x08"
        for title, launcher, tool in entries:
            data, config = add_entry(data, title, launcher, tool, config)
        if data != old:
            changes.append((path, old, data))
    if original != config:
        changes.append((cfg, original, config))
    suffix = ".frame-backup-" + str(time.time_ns())
    replaced = []
    try:
        for path, old, data in changes:
            stopped()
            if path.is_symlink() or (path.read_bytes() if path.exists() else None) != old:
                raise ValueError(f"{path} changed during installation")
            if old is not None:
                shutil.copy2(path, str(path) + suffix)
            with tempfile.TemporaryDirectory(dir=path.parent) as temp:
                file = Path(temp) / "staged"
                file.write_bytes(data)
                file.chmod(0o600)
                os.replace(file, path)
                replaced.append((path, old))
    except BaseException:
        for path, old in reversed(replaced):
            if old is None:
                path.unlink()
            else:
                shutil.copy2(str(path) + suffix, path)
        raise
