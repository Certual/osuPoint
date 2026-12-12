<div align="center">
  <img src="logo.svg" alt="osu!Point Logo" width="128" />

  # osu!Point

  A modern, ultra-low latency tablet driver for osu!, digital art, and everyday pen input.

  [![release](https://img.shields.io/github/v/release/Certual/osuPoint?style=flat-square)](https://github.com/Certual/osuPoint/releases/latest)
  [![build](https://img.shields.io/github/actions/workflow/status/Certual/osuPoint/build.yml?style=flat-square&label=build)](https://github.com/Certual/osuPoint/actions)
  [![platform-windows](https://img.shields.io/badge/platform-Windows-0078D6?style=flat-square&logo=windows&logoColor=white)](https://github.com/Certual/osuPoint)
  [![platform-linux](https://img.shields.io/badge/platform-Linux-E95420?style=flat-square&logo=linux&logoColor=white)](https://github.com/Certual/osuPoint/tree/Linux)
  [![license](https://img.shields.io/github/license/Certual/osuPoint?style=flat-square)](https://github.com/Certual/osuPoint/blob/main/LICENSE)
  [![c++](https://img.shields.io/badge/C%2B%2B-20-00599C?style=flat-square&logo=c%2B%2B)](https://github.com/Certual/osuPoint)
</div>

## What is it

osu!Point bypasses the Windows input pipeline: it parses raw HID reports directly and injects absolute coordinates via `NtUserSendInput` with `MOUSEEVENTF_MOVE_NOCOALESCE`. Roughly 50% lower end-to-end input delay than OpenTabletDriver (measured at 480 FPS on a 240 Hz monitor).

170+ tablet profiles built in: Wacom, XP-Pen, Huion, Gaomon, VEIKK, UC-Logic, Artisul, Ugee, Xencelabs.

## Which build to download

| File | CPU |
|---|---|
| `osuPoint.exe` | AVX2 (Intel Haswell+, AMD Zen+) |
| `osuPoint-avx.exe` | AVX (Sandy Bridge+) |
| `osuPoint-sse.exe` | Any x64 CPU / VMs (SSE2) |

## Quick start

1. Close conflicting tablet drivers (XP-Pen, Wacom Center, OpenTabletDriver) or hide the device via HidHide.
2. In osu! settings: **Raw Input OFF**, `Sensitivity 1.0x`.
3. Run the exe. `config.ini` is created next to it and hot-reloads automatically.
4. Optional: enable **Start Win** (Settings → Look) for autostart with Windows.

## NVIDIA Control Panel (recommended for osu!)

For the lowest latency on NVIDIA GPUs, open **NVIDIA Control Panel** and add a **program-specific profile** for `osu!.exe` (**Program Settings** tab → Add → pick `osu!.exe`) — do **not** change the global settings:

1. **Low Latency Mode** → `Ultra` (frames are flushed right before the game reads them, minimal render queue).
2. **Threaded optimization** → `Off` (prevents the driver from offloading shader work to a second thread, which adds frame scheduling jitter).
3. On `osu!.exe`: **Properties → Compatibility** tab → check **Disable fullscreen optimizations** (stops Windows from wrapping exclusive fullscreen in a borderless composition layer).

## Plugin Manager

Settings → Tune → **Plugin Manager** configures the input pipeline per plugin:

- **Extrapolate** — kinematic lead between tablet reports.
- **Anti-Noise** — One-Euro style jitter smoothing.
- **Motion Filter** — speed-adaptive smoothing.
- **Reconstructor** — reverses hardware EMA smoothing (for tablets with firmware smoothing).
- **Temporal Resampler** — resamples cursor updates to a target Frequency (default 1000 Hz, any value).

The **Bypass** toggle ignores all plugins at once without touching their settings.

## Command line

```cmd
osuPoint.exe --debug                 # VT100 telemetry console and verbose logs
osuPoint.exe --list-devices          # Detected tablet interfaces and match scores
osuPoint.exe --probe                 # HID descriptor caps + 50 raw packets -> probe_dump.txt
osuPoint.exe --calibrate             # Live raw/normalized/screen min-max traces
osuPoint.exe --dump-reports <file>   # Append raw HID reports to a binary file
osuPoint.exe --minimized             # Start with the window minimized
osuPoint-dev.exe --selftest          # 37 golden decode vectors + pipeline tests
```

## Custom tablets

Place a `.cfg` file into `tablets\` next to the exe to override a built-in profile:

```ini
name=My Custom Tablet
vid=0x28BD
pid=0x0914
max_x=32000
max_y=20000
width_mm=160.0
height_mm=100.0
report_len=14
report_id=0x02
x_offset=2
y_offset=4
coord_bits=16
```

## Building

MSVC x64 toolchain required:

```cmd
build.bat 1  # SSE2  -> osuPoint-sse.exe
build.bat 2  # AVX   -> osuPoint-avx.exe
build.bat 3  # AVX2  -> osuPoint.exe
build.bat 4  # Dev   -> osuPoint-dev.exe (+ --selftest)
build.bat 5  # All targets
```

## Manual compilation

From an x64 Native Tools Command Prompt for Visual Studio:

```cmd
set CFLAGS=/nologo /O2 /Ot /Oi /Ob3 /GL /Gy /Gw /Oy /cgthreads1 /Brepro /Zc:inline /Zc:threadSafeInit- /Zc:tlsGuards- /Zc:nrvo /jumptablerdata /presetPadding- /favor:blend /guard:cf- /volatile:iso /std:c++20 /fp:fast /fp:except- /Gv /GA /Qfast_transcendentals /Qspectre- /sdl- /DNDEBUG /D_HAS_EXCEPTIONS=0 /D_DISABLE_VECTOR_ANNOTATION /D_ITERATOR_DEBUG_LEVEL=0 /GS- /GR- /EHs- /EHc- /EHa- /MT /utf-8 /W4 /WX /I . /I src
set LFLAGS=/link /SUBSYSTEM:WINDOWS /LTCG /OPT:REF /OPT:ICF /GUARD:NO /CETCOMPAT:NO /DYNAMICBASE:NO /HIGHENTROPYVA:NO /INCREMENTAL:NO /FILEALIGN:4096 /STACK:0x100000,0x100000 /HEAP:0x100000,0x100000 gdiplus.lib comdlg32.lib /DEBUG:NONE /RELEASE
set SRCS=src\osuPoint.cpp src\cli.cpp src\log.cpp src\platform.cpp src\tablet_decoder.cpp src\driver_pipeline.cpp src\config_manager.cpp src\ui_view.cpp src\osuPoint.res

cl.exe %CFLAGS% /arch:AVX2 /Fe:osuPoint.exe %SRCS% %LFLAGS%          # AVX2 -> osuPoint.exe
cl.exe %CFLAGS% /arch:AVX  /Fe:osuPoint-avx.exe %SRCS% %LFLAGS%      # AVX  -> osuPoint-avx.exe
cl.exe %CFLAGS% /Fe:osuPoint-sse.exe %SRCS% %LFLAGS%                  # SSE2 -> osuPoint-sse.exe
cl.exe %CFLAGS% /arch:AVX /DENABLE_SELFTEST=1 /Fe:osuPoint-dev.exe %SRCS% src\selftest.cpp %LFLAGS%
```

## License

GPL-3.0
