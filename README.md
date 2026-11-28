# ORBIT

A C++20 video player that draws moving pictures with colored ASCII characters in your terminal. Switch between full color and edges, or save either look as a video.

![ORBIT's pixel-lettered main menu and ASCII Saturn](images/menu.png)

**Windows 10/11 x64:** [Download Orbit.exe](https://github.com/0xLoss/orbit-ascii/releases/latest/download/Orbit.exe) and run it. No installer or administrator access is required. Common formats such as H.264 MP4 use Windows' built-in Media Foundation codecs when FFmpeg is not installed. Windows N editions need the Media Feature Pack for this backend.

Each new opening plays once, even if you saw the one in a previous release. Eight sunlit planets cross a blue and violet nebula before the Moon settles at the center and dissolves into dust. After **seven seconds**, the menu appears with Saturn and its drifting moon. Press **Esc** or **Space** to skip; press **R** in the main menu to watch again.

ORBIT draws its pixel lettering directly in terminal cells. There is no font to install. In small windows, menu labels switch to ordinary text; controls and playback hints always use your terminal font.

## Controls

| Action | Key |
| --- | --- |
| Select a menu item | Number key, or arrows and `Enter` |
| Choose full color or edges | `1` in the main menu |
| Open a video in the system file picker | `2` |
| Enter a file path manually | `P` |
| Replay the opening | `R` in the main menu |
| Export a video as MP4 | `E` in the menu or during playback |
| Pause or resume playback | `Space` |
| Switch modes during playback | `M` |
| Return to the menu | `Esc` or `Q` during playback |

Full color is the initial mode. ORBIT remembers your selection. If a file picker is unavailable, the player prompts for a path. Windows uses the native file picker, macOS uses `osascript`, and Linux uses `zenity` or `kdialog` when available.

## Export

Select the render mode, press **E**, choose the source video, then choose the name and destination in **Save As**. During playback, **E** uses the current video and mode and exports the entire clip. If the system picker is unavailable, enter a path in the terminal. **Esc** cancels an export; the destination is replaced only after the encoder finishes successfully.

Exports contain the ASCII picture without menu text or controls: H.264 MP4, 30 fps, up to 1280 pixels on the long side. Playback and export are video-only. For scripting, `orbit --export input.mp4 output.mp4` uses full color; add `--edges` after `--export` for outlines. CLI export requires a new output filename.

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

The visual checks cover framing, silhouettes, the lunar dissolve, idle animation and edge rendering. If CMake finds FFmpeg, the decoder checks also run against a generated clip with non-square pixels and a Unicode filename.
