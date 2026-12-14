# Lambda1VR for Steam Frame

I ported [Team Beef’s Lambda1VR](https://github.com/Team-Beef-Studios/Lambda1VR) to run directly on SteamOS through OpenXR. One native ARM64 install covers Half-Life and both expansions. Each campaign has its own Steam shortcut, settings and saves.

## Install

1. Install the original [Half-Life](https://store.steampowered.com/app/70/) on your Frame. Half-Life: Source uses a different engine.
2. Install any expansions you own in the same Steam library. Exit Steam fully.
3. Download the [Steam Frame installer ZIP](https://github.com/astromaddie/lambda1-vr/releases), extract it and open a terminal in the extracted folder. Run `bash install-lambda1vr.sh`.
4. Open Steam and launch a campaign from the library. To add an expansion later, install it in Steam, exit Steam and run the installer again.

| Library entry | Steam game | Opening map |
| --- | --- | --- |
| Half-Life VR | Half-Life (70) | `c0a0` |
| Half-Life: Blue Shift VR | [Blue Shift](https://store.steampowered.com/app/130/) | `ba_tram1` |
| Half-Life: Opposing Force VR | [Opposing Force](https://store.steampowered.com/app/50/) | `of0a0` |

The installer uses Python 3.11 or newer. It downloads [Team Beef’s 1.7.4 APK](https://github.com/Team-Beef-Studios/Lambda1VR/releases/tag/v1.7.4) and checks its SHA-256 before using its replacement models, menu background and sounds. Steam runs the Linux executable. For an offline install, add `--assets /path/to/lambda1vr-v1.7.4.apk`.

The library entries use Steam Linux Runtime 4 ARM64. I use 120 Hz and get 2160 × 2160 per eye at the default eye scale on my Frame. In a six-second stationary sample on each expansion’s first map I recorded 723 frames with no drops or reprojection. That sample covers only the start of each campaign.

## Turning

Open **Configuration → Controls** and tick **Smooth Turn**. Push the turn stick a little for small adjustments or all the way for full speed. The speed slider runs from 30 to 360 degrees per second and starts at 120.

Untick **Smooth Turn** to set the snap angle. It starts at 45 degrees. Choose **OK** to save. Each campaign remembers the angle and speed separately.

## Upgrades and saves

The installer puts the program in `~/Games/Lambda1VR`. Settings and saves live in `~/.local/share/Lambda1VR` under `valve`, `bshift` and `gearbox`. The first native launch copies a previous Android Half-Life profile if it finds one. Keep that folder until you’ve checked your saves. Rename an old shortcut if it already uses one of the names above.

Use `--check` to verify the extracted download or `--no-shortcut` to leave Steam alone. In the latter case add the printed scripts to Steam as VR games. The installer backs up changed Steam files beside the originals. Remove the shortcuts and program folder to uninstall. Keep the profile for your saves.

## Source and credits

See the [controls](docs/STEAM_FRAME_VR.md#controls), [native build and measurements](docs/NATIVE_FRAME.md) and [original README](docs/README_PRE_PR0.md). The [0.1 APK](https://github.com/astromaddie/lambda1-vr/releases/tag/v0.1.0) is still available for the older Lepton build.

I built on Team Beef’s Xash3D port and the Half-Life SDK forks pinned in this repo. See [GPLv3](LICENSE), the component notices and [OpenXR](https://github.com/KhronosGroup/OpenXR-SDK). You supply the commercial game files.
