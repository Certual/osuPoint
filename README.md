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
3. Run the exe. `config.ini` and `tablets\` are created next to it and hot-reload automatically.
4. Optional: enable **Start Win** (Settings → Look) for autostart with Windows.

## Plugin Manager

Settings → Tune → **Plugin Manager** configures the input pipeline per plugin:

- **Extrapolate** — kinematic lead between tablet reports.
- **Anti-Noise** — One-Euro style jitter smoothing.
- **Motion Filter** — speed-adaptive smoothing.
- **Reconstructor** — reverses hardware EMA smoothing (for tablets with firmware smoothing).
- **Temporal Resampler** — resamples cursor updates to a target frequency (up to 1000 Hz).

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

## License

GPL-3.0
