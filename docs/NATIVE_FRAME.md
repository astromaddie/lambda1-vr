# Lambda1VR on ARM64 SteamOS

I use the original Half-Life install from Steam (app 70). The executable, client, server and menu are Linux ARM64 builds. The game talks to SteamVR over OpenXR with a desktop GLX context. Steam runs it with `SteamLinuxRuntime_4-arm64`. It doesn't need Lepton, gl4es or an APK to launch.

I build the game libraries for Half-Life, Blue Shift and Opposing Force. They share one engine and menu.

## Build

I use a Linux checkout and GCC's AArch64 cross compiler. My SDK directory has ARM64 headers in `inc` (SDL2, GL, GLES3 for the shared declarations, and X11) and libraries in `lib` (SDL2, GL, GLX, X11, zlib and the OpenXR loader, including `libopenxr_loader.so.1`). The build reads the Android makefiles for their source lists with GNU Make. It doesn't run Gradle.

I use the [Frame menu tile tool](../tools/steam_frame/make_frame_tile.py) with the original Android menu tile, Pillow and NumPy. For the installer I set `FRAME_TILE_SOURCE` to the first tile from the pinned APK. A manual build can leave it out. If it has the old Quest controls printed on it, use the [Frame controls](STEAM_FRAME_VR.md#controls) instead.

```sh
git submodule update --init Projects/Android/jni/src/hlsdk-xash3d Projects/Android/jni/src/hlsdk-xash3d-opfor
cmake -S native -B build-frame -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_SYSTEM_NAME=Linux -DCMAKE_SYSTEM_PROCESSOR=aarch64 \
  -DCMAKE_C_COMPILER=aarch64-linux-gnu-gcc -DCMAKE_CXX_COMPILER=aarch64-linux-gnu-g++ \
  -DFRAME_SDK="$SDK" -DFRAME_TILE_SOURCE="$PWD/assets/background/800_1_a_loading.tga"
cmake --build build-frame -j2
cmake --install build-frame --prefix "$PWD/package"
python3 native/test_launch.py
```

## Install and saves

For a manual build I put the contents of `package` in `~/Games/Lambda1VR` and point the Half-Life VR shortcut at `launch.py` there with the same directory as the start folder. Keep the VR flag and use the ARM64 Linux runtime. I set the shortcut to 120 Hz. The default eye scale of 1.25 gives 2160 × 2160 per eye when SteamVR recommends 1728 × 1728.

The launcher looks for Half-Life in the Steam libraries and passes its install directory to Xash as `XASH3D_RODIR`. On first launch it copies the old writable `~/Documents/Lambda1VR/valve` folder, including saves and the VR models, to `$XDG_DATA_HOME/Lambda1VR/valve` (normally `~/.local/share/Lambda1VR/valve`). It skips the old renderer settings and game libraries. Later launches leave that profile in place. The two sets of saves are independent. To go back, point the shortcut at the original APK and its directory and select Lepton again.

## Blue Shift and Opposing Force

I install each expansion through Steam in the same library as Half-Life. Each VR shortcut uses the same `launch.py`, start folder and ARM64 runtime as Half-Life VR. I enable the VR flag and set the preferred refresh rate to 120 Hz for each shortcut.

| Shortcut | Steam app | Launch options | Opening map |
| --- | ---: | --- | --- |
| Half-Life VR | 70 | None | `c0a0` |
| Half-Life: Blue Shift VR | 130 | `-game bshift` | `ba_tram1` |
| Half-Life: Opposing Force VR | 50 | `-game gearbox` | `of0a0` |

The launcher checks for the opening map in the Steam install. It selects the matching ARM64 client and server from `lib/bshift` or `lib/gearbox` before starting the engine. Each expansion starts with a copy of the Half-Life controls and graphics settings and keeps its own config and saves under `$XDG_DATA_HOME/Lambda1VR`.

The release installer downloads the pinned Team Beef APK as `models.apk` beside the launcher. It supplies the VR models, sprites and sounds for all three games. Older development installs can also use `~/devkit-game/Lambda1VR/Lambda1VR.apk`. The launcher copies missing files only and gives the campaign models priority. A `models/no_copy` file in an expansion profile disables model, sprite and sound imports. The APK is only an asset source. All three shortcuts run natively.

Some expansion sounds can be missing or encoded as floating-point WAV. The engine expects 16-bit PCM.

For a launch check I use an isolated copy of the profile and append `-dev 3 +map ba_tram1` or `-dev 3 +map of0a0` to the corresponding shortcut options. I check the map name, both HUD views, 2160 × 2160 eye buffers and an 8.33 ms period in the log. I check `/proc/<pid>/maps` for the campaign's client and server. I also check that a termination request during play closes the game without an Xash error dialog. The Frame now finishes the current frame before freeing the engine's command pool.

In six-second stationary samples on the Frame, each opening map submitted 723 frames. The Blue Shift menu submitted 723 and the Opposing Force menu submitted 722. SteamVR reported no drops or reprojections in those four windows. I checked the base game on `c0a0` after the shutdown change too. These are opening map measurements.

## Section changes and analog turning

I tested Half-Life at 2160 × 2160 per eye with a temporary profile. To repeat the route, start with `+map c1a0`. Move and turn in each section before running the next command in the console.

```text
changelevel c1a0d c1a0toc1a0d
changelevel c1a0a c1a0dtoa
changelevel c1a0b c1a0atob
```

I logged the eye, framebuffer and centre view at `R_SetupModelviewMatrix` and matched the draws to each OpenXR frame. On RC2, each change drew the loading plaque immediately with `vr_stereo_side` still set to the right eye. Those three extra draws went to framebuffer zero. The difference between the eye image indices modulo three went through 1, 0, 2 and 1. OpenXR gives each eye its own index, so that sequence alone doesn't tell us whether one eye showed an older image.

The native loop now picks one layer for the pair, advances both image queues even on menus and waits for both draws before handing a stereo frame to OpenXR. Loading uses the normal frame loop. At 120 Hz I counted 581 paired world frames across those four maps on each build. Both runs had matching centre views before the eye offsets. The extra right draws went from three to zero and the queue offset stayed at zero in the second run. Five of 577 consecutive in-map display intervals exceeded 12.5 ms near map starts. The median was 8.33 ms. These are predicted display times. The trace can't measure perceived depth or latency through the lenses.

I also ran the installed build through the same three changes. For this check I used the entity lump from each of the first three BSPs as a newer `maps/<map>.ent` file in a disposable profile. I gave the outgoing `trigger_changelevel` a unique target name and added a `trigger_auto` targeting it with `delay` set to 1.25 and `spawnflags` set to 1. This lets the player enter each map before the next change. Queueing all three changes with `wait` at startup blocked sign-on. With the triggers I saw four game starts, all three expected landmarks and a clean shutdown. The temporary entity files stay out of the installer.

For the stick check I fed the same movement into the controller mapping at 72 and 120 Hz. With Smooth Turn at 120 degrees per second, 60% travel gave 60 degrees per second and full travel gave 120. The first 20% is a dead zone. Run `bash tools/steam_frame/tests/run_tests.sh` from the repo root to check the mapping at 72, 90 and 120 Hz. In Configuration → Controls, change modes and check that Cancel discards edits and OK keeps both slider values when you reopen the menu.

## Menu and movement checks

On 13 December 2026 I ran the 0.2.0 installer payload and the patched build with the same Steam files and a clean test profile. I used `SDL_AUDIODRIVER=disk SDL_DISKAUDIOFILE="$PWD/menu.pcm" ./valve.sh -dev 3 +menu_controls`. I captured the menu before swapchain release. In six seconds I saw 3,951 failed shell image loads and silent PCM with 0.2.0. The fix brought this down to zero failed loads and 10,960 nonzero signed 16-bit samples. I checked the banner, checkboxes and both slider handles. The engine mounts the bundled `extras.pak` below the game files. The launcher fills in missing menu tiles from the installed APK and uses the generated Frame help tile.

For movement I used `-dev 3 +map c1a0`. In a diagnostic build I fed left stick pairs to `VrInputFrame_Apply` after the OpenXR read and measured the length of the forward and side commands after `IN_EngineAppendMove`. I held each pair for 24 commands and skipped the first ten. With the default two-hand scheme, full straight input went from about 150 to 450 and (1, 1) went from 376 to 450. The game applies its own speed limit after that. At (0, 0.6) the new command was about 59. The host test in `tools/steam_frame/tests/run_tests.sh` checks the whole stick boundary.

## Lift and scientist checks on Frame

I saw the lift blink out in the maintenance shaft even though Xash drew the cage for both eyes. The native launcher sets `TU_DEBUG=sysmem` for this process to use Turnip's system memory render path. If you already specify `gmem` or `sysmem`, it keeps that choice. Other games keep their own settings.

I compared the same stationary view at 72 Hz with a temporary profile. For a quick visual check, run `./launch.py -dev 3 +map c1a0a`, take the lift down and look at the door from inside the cage. The floor and rails should stay solid.

For the frame counts I used a diagnostic build with brush `*32` at Z −868 and the camera at (732, 2112, −78), pitch 11°, yaw −20°. I sampled a row of 2160 pixels 40% up each eye before releasing its swapchain image. I counted rows with a mean absolute RGB difference above 10 from that eye's median row on a 0–255 scale. I got 43 of 419 on the left and 36 of 418 on the right with RC1. With RC2 I got zero on both. Disabling Zink reordering also helped the lift but made the scientists flicker, so I left reordering alone.

For the airlock I used `+map c1a0e` and watched both scientists turn and walk to the panels. Their head targets can reverse in one 100 ms update. I limited the head controller to 180° per second on the local client. Body animation still contributes to the total turn. I sampled the rendered head bones over roughly 100 ms windows as the scripted walk started. Peak turns fell from 87° and 71° to 43° and 37°. Both figures include body rotation.

## Rendering and checks

I let GL allocate texture names so Xash can't reuse one of SteamVR's eye textures. The renderer still uses Xash's own array indices for game handles. I also build the gamma tables before the first texture upload. Without that step I got a visible chapter title over a black world.

I draw the menu quad once and share it between both eyes. Sound, lighting and cinematics still advance once per frame. The scene and menu are opaque, so I dropped the full-size alpha clear. I also stopped looking up the missing desktop window buttons every frame.

I sampled the shortcut with `/opt/steamvr/bin/linuxarm64/vrcmd --stats` twice per run and subtracted the earlier counters for its `steam.app.<id>` entry. I checked for matching submissions and presents, zero drops and zero reprojections. The menu comparison used the same roughly seven-second window after warm-up in both native builds.

| Run | Presents | Dropped | Reprojected |
| --- | ---: | ---: | ---: |
| First native menu | 864 | 0 | 89 |
| Optimised native menu | 867 | 0 | 0 |
| Installed shortcut, menu | 965 | 0 | 0 |
| Tram save, `+load autosave` on c0a0e | 2217 | 0 | 0 |
| Surface Tension, `+map c2a5` | 1849 | 0 | 1 |

I used a separate `XDG_DATA_HOME` for map tests and added the arguments after `launch.py`. The campaign samples start about ten seconds after launch. I saw dips during loading. These are short stationary headset samples at 120 Hz, and the Surface Tension view faced a wall near the spawn point. They don't cover a playthrough or sustained combat.

## Lepton comparison, 12 December 2026

I tested the installed APK (SHA-256 prefix `363228cb9043`) and the ARM64 Linux executable (`6a35afd0e6a3`) through the same Half-Life VR shortcut. Both are ARM64. This measures the whole change, including gl4es versus desktop GL and the rendering changes above. It can't separate the cost of Lepton itself.

I alternated native and Lepton three times per scene. Each launch used a fresh copy of the same Android profile and the same Steam files. I set `vr_resolution_scale 1.25`, `vr_refresh_rate 120` and `vr_refresh 120` in the test config. I checked 2160 × 2160 per eye in the swapchain logs and an 8.33 ms target in both builds. I left the headset still and used no input or captures.

For the tram I used `-dev 3 +load autosave` on both builds with the same c0a0e save (SHA-256 prefix `c125339fcff9`). For the menu I left off `+load autosave`. I started each 24-second sample about six seconds after OpenXR reported FOCUSED. CPU and GPU are the medians of three run averages in milliseconds per submitted frame, with the range in parentheses. Counts are summed over the three runs.

| Scene | Build | CPU ms | GPU ms | Submitted fps | Reprojected / presents | Dropped |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| Tram | Lepton | 5.14 (4.97–5.32) | 1.65 (1.62–1.67) | 119.92 | 233 / 8649 | 0 |
| Tram | Native | 4.82 (4.80–4.96) | 2.94 (2.94–2.94) | 119.98 | 2 / 8649 | 1 |
| Menu | Lepton | 2.73 (2.73–2.75) | 1.00 (0.98–1.03) | 120.03 | 0 / 8652 | 0 |
| Menu | Native | 1.96 (1.85–1.99) | 1.08 (1.01–1.13) | 120.01 | 0 / 8652 | 0 |

I used the same `vrcmd --stats` counter differences as above for submissions, presents, drops and reprojections. CPU is the change in the sum of fields 14 and 15 of `/proc/<pid>/stat` divided by `CLK_TCK`, summed across the game's threads. GPU is the change in `drm-engine-gpu` from `/proc/<pid>/fdinfo/*`, counted once per `drm-client-id`. I divided each by the number of submissions in the same window. The GPU read 903 MHz and 63.7–68.8 °C at the sample boundaries.

These counters cover the game process. They exclude the compositor and separate container services. CPU and GPU work overlap. SteamVR's app timing fields measure different intervals, so I didn't use them as hardware work counters.

I saw a clearer difference in frame delivery than in average fps on the tram. SteamVR reported 114, 51 and 68 reprojected frames on Lepton and 0, 2 and 0 on native. Both builds submitted close to 120 fps. The native build used about 6% less game CPU time and 78% more GPU execution time per submission in this scene. In the menu the native build used 28% less CPU time. GPU time changed by less than a tenth of a millisecond and the ranges overlapped.

The distinction matters here. At the end of the tram runs the median of SteamVR's three `average_application_gpu_time_ms` readings fell from 4.05 to 1.69 ms, even as the driver's GPU execution counter went up. The SteamVR readings can include time outside the measured window. I wouldn't use that change to estimate GPU work or battery savings.

From the Steam launch request to Xash's “Level loaded” message I saw about 4 seconds on native and 13 seconds on Lepton. Switching the shortcut back to Lepton triggered APK installation, so those numbers apply to this test setup. The engine's own level load times were 0.66–0.77 seconds on native and 0.98–1.10 seconds on Lepton.

## Native world rendering and save previews

I enabled Xash's vertex buffers on the native Frame build. The renderer batches world surfaces by texture and lightmap and samples both in one pass. I kept the original path for textures with a glow overlay because only that path queues the extra layer. I left bump mapping off, dynamic lights on and anisotropic filtering at 8×.

A new native profile ignores the Android copy of `r_vbo "0"`. For an existing native profile, set `r_vbo "1"` in `valve/config.cfg` with the game closed. Set it back to `"0"` to compare or to work around a material problem. The launcher leaves existing profiles alone.

I measured the same native executable (`fe68459cf8c2`) with the old setting and the new default. I used fresh profile copies, the shortcut and the counters from the Lepton comparison above. I ran `launch.py -dev 3 +load autosave` with the same tram save and `launch.py -dev 3 +map c2a4b` with the headset stationary. I waited five seconds after the first right-eye HUD log, then measured for 16 seconds at 2160 × 2160 per eye and 120 Hz. I reversed the order on the second run of each pair. Times and fps are means of the two runs, and counts are totals. I saw no dropped frames.

| Scene | World rendering | GPU ms | CPU ms | Submitted fps | Reprojected / presents |
| --- | --- | ---: | ---: | ---: | ---: |
| Tram | Separate passes | 2.95 | 4.84 | 119.99 | 0 / 3850 |
| Tram | Batched | 1.09 | 2.90 | 120.00 | 0 / 3848 |
| c2a4b | Separate passes | 3.08 | 4.96 | 119.85 | 9 / 3847 |
| c2a4b | Batched | 1.40 | 3.29 | 119.82 | 10 / 3847 |

The hitch on `c2a4b` coincided with an autosave. OpenXR binds the eye for drawing, but Xash read the hidden GLX window for the preview. I got a black bitmap. I now scale the eye to 320 × 200 on the GPU before reading it back. I checked the saved bitmap and loaded the new autosave in a separate launch.

I repeated both `c2a4b` runs with the preview fix (`25ce95fc864e`). I measured 1.43 ms GPU, 3.35 ms CPU, 119.93 fps, 6 reprojected frames in 3847 presents and no drops. A final tram run gave 1.14 ms GPU, 2.80 ms CPU and 120.02 fps with no reprojections or drops in 1925 presents. The shorter hitch still shows up in the frame periods. These samples cover base-game maps and leave mod performance unmeasured.

For separate visual checks I held the head pose and both eye projections fixed, used `+host_framerate 120` and compared RGB from both eyes before swapchain release at frame 650. On the tram, `c2a4b` and `+map c1a1f`, 4 of 27,993,600 pixels differed by more than 3 of 255 in any channel. I also tested with `host_allow_materials "1"` in a disposable profile. To check the glow fallback, put a dark 32 × 32 TGA and a bright pink matching `_luma.tga` in `valve/materials/c2a4b/` for `bcrate26`, `cardbox1`, `cardbox4`, `cardboxbot1`, `cardboxtop1`, `cardboxtop2`, `out_box2`, `out_box2b`, `out_box2d`, `basetrim01`, `+0~light4a` and `+0~fifties_lgt2`. The bright layer should be visible on the boxes in both eyes with either setting.
