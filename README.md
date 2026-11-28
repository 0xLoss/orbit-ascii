# ORBIT 1.0.0

A C++20 ASCII cinema for your terminal. Play one of ten original films in the Observatory, or open a video of your own, change its look and export it as MP4.

![ORBIT's pixel-lettered main menu and ASCII Saturn](images/menu.png)

**Windows 10/11 x64:** [Download Orbit.exe](https://github.com/0xLoss/orbit-ascii/releases/latest/download/Orbit.exe) and run it. No installer or administrator access is required. Common formats such as H.264 MP4 use Windows' built-in Media Foundation codecs when FFmpeg is not installed. Windows N editions need the Media Feature Pack for this backend.

**[Release 1.0.0](https://github.com/0xLoss/orbit-ascii/releases/tag/v1.0.0)** includes the Observatory, Glyph Match, Freeze Orbit and Afterimage. `orbit --version` prints the installed version.

Each new opening plays once, even if you saw the one in a previous release. Eight sunlit planets cross a blue and violet nebula before the Moon settles at the center and dissolves into dust. After **seven seconds**, the menu appears with Saturn and its drifting moon. Press **Esc** or **Space** to skip; press **R** in the main menu to watch again.

ORBIT draws its pixel lettering directly in terminal cells. There is no font to install. In small windows, menu labels switch to ordinary text; controls and playback hints always use your terminal font.

## Controls

| Action | Key |
| --- | --- |
| Choose a main menu item | `1` Render mode · `2` Open video · `3` Observatory · `4` GitHub · `5` Quit, or arrows and `Enter` |
| Open effect settings | `S` in the menu or during playback |
| Toggle Glyph Match / Freeze Orbit / Afterimage | `1` / `2` / `3` in Effects; `Esc` to return |
| Enter a file path manually | `P` |
| Replay the opening | `R` in the main menu |
| Export a video as MP4 | `E` in the menu or during playback |
| Pause or resume playback | `Space` |
| Turn a paused frame / center the camera | Arrow keys / `0` with Freeze Orbit on |
| Save a two-second orbit of the paused frame | `O` with Freeze Orbit on |
| Switch modes during playback | `M` |
| Return to the menu | `Esc` or `Q` during playback |

Full color is the initial mode. ORBIT remembers your selection. If a file picker is unavailable, the player prompts for a path. Windows uses the native file picker, macOS uses `osascript`, and Linux uses `zenity` or `kdialog` when available.

## Observatory

Press **3** in the main menu for eight minutes of silent films, drawn live with colored ASCII. They need no input file, FFmpeg, internet connection or downloaded assets. Inside the Observatory, use the arrows or `1`–`9` / `0` to select a film and see its moving preview. **Enter** plays it across the whole console, without captions or controls over the picture.

![Observatory film selector with a live Event Horizon preview](images/observatory.png)

[View a full console frame from Event Horizon](images/event-horizon.png).

| Key | Film | Runtime | Scene |
| --- | --- | ---: | --- |
| `1` | Event Horizon | 0:55 | A blue star stretches into a golden stream around a black hole and its lensed disk. |
| `2` | First Light | 0:45 | Dawn catches the wave tops; a translucent green breaker passes in front of the sun. |
| `3` | Ringside | 0:50 | Saturn's rings resolve into tumbling ice, then plunge into planetary shadow. |
| `4` | Storm Eye | 0:42 | Slanting rain, whitecaps and lightning give way to a quiet patch of stars. |
| `5` | Living Abyss | 0:48 | Bioluminescent plankton outline a humpback's fins and the twin vortices behind its tail. |
| `6` | Red Sprites | 0:35 | Seen from above the clouds, a storm sends branching crimson discharges into the night. |
| `7` | Fire Under Ice | 0:50 | A glowing fissure becomes a curtain of lava; steam rises where the flow meets a glacier. |
| `8` | Light Echo | 0:55 | A supernova's flash reaches successive dust sheets and reveals a hollow shell. |
| `9` | Aurora Transit | 0:40 | Green and violet curtains unfold above the mountains and break across fractured lake ice. |
| `0` | Tidal Waltz | 1:00 | Two spiral galaxies pass each other, drawing out a stellar bridge and long tidal tails. |

**Space** pauses or resumes a film, **Left / Right** seeks five seconds, and **R** restarts it. On completion or **Esc**, you return to the same selection. Press **Esc** again to return home. The catalog, player and all ten renderers live in [`src/Observatory/`](src/Observatory/).

## Effects

Press **S** to switch each effect independently. Settings are saved in the current profile. Opening settings during playback holds your place in the video.

| Effect | Default | What to look for |
| --- | --- | --- |
| **Glyph Match** | On | In full color, a small patch of the source is compared to actual letter shapes: `/` and `\` follow slopes, `(` and `)` follow curves, `Y` follows a fork. Low-contrast patches retain the brightness ramp. Switch it off for the classic density-only look. Edges mode keeps its directional outlines. |
| **Freeze Orbit** | On | Pause, then turn with the arrows. ORBIT estimates eight depth layers from color and local contrast; foreground cells shift farther than background cells. This is a shallow 2.5D view, not a reconstruction of the hidden side. `0` resets the angle; resuming restores the original camera. |
| **Afterimage** | Off | Moving objects leave short, fading traces in their previous colors. Static areas stay sharp. Trails stop on pause and clear on large scene changes; try it on a dancer or moving lights against a still background. |

[View the effects panel](images/effects.png). Both captures below show the same instant of a generated test clip; only the camera angle changes.

| Paused, centered | Freeze Orbit, turned right and up |
| --- | --- |
| ![Centered ASCII frame with Glyph Match](images/glyph-match.png) | ![The same frame viewed at an angle](images/freeze-orbit.png) |

## Export

Select the render mode, press **E**, choose the source video, then choose the name and destination in **Save As**. During playback, **E** uses the current video and mode and exports the entire clip. If the system picker is unavailable, enter a path in the terminal. **Esc** cancels an export; the destination is replaced only after the encoder finishes successfully.

**E** always exports the whole video, using the selected render mode, Glyph Match and Afterimage. **O** on pause saves a separate two-second shot: the frozen ASCII frame turns to your chosen angle and returns to center. From a centered view, `O` uses a gentle preset turn. Both exports contain only the picture, without menu text or controls: H.264 MP4, 30 fps, up to 1280 pixels on the long side, video-only.

CLI exports use explicit settings rather than the interactive profile. Full color and Glyph Match are the defaults; `--edges`, `--no-glyph-match` and `--afterimage` may be combined before the two filenames. CLI export requires a new output filename.

```sh
orbit --export --afterimage input.mp4 trails.mp4
orbit --export --no-glyph-match input.mp4 classic.mp4
```

## Build and run

Use CMake 3.20+ and a C++20 compiler. On Windows, install the Visual Studio desktop C++ workload and Windows SDK. On Linux/macOS, or for additional Windows codecs, place FFmpeg beside the player or on `PATH` (with libx264 for export). Use a true-color terminal; around **120 columns by 40 rows** gives the planet textures room to show.

Windows (PowerShell, Visual Studio generator):

```powershell
cmake -S . -B build
cmake --build build --config Release --parallel
.\build\Release\orbit.exe
```

Linux and macOS:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
./build/orbit
```

Use `orbit --intro` to replay the opening, or `orbit "path/to/movie.mp4"` to open a video directly. Set `ORBIT_CONFIG_HOME` to use a separate settings directory. The GitHub menu item opens [0xLoss/orbit-ascii](https://github.com/0xLoss/orbit-ascii); forks can override it with the `ORBIT_GITHUB_URL` CMake setting.

## Tests

```sh
ctest --test-dir build -C Release --output-on-failure
```

Tests cover the opening, edges, shape matching in both polarities, trail decay and scene cuts, and relative motion between depth layers. When FFmpeg is available, the suite decodes test exports and checks the frame count, colors, aspect ratio and the start, midpoint and return of a saved orbit. Windows also exercises its native media backend.

The Observatory checks exercise all ten timelines, previews, playback controls, deterministic seeking and resizing without a media backend.
