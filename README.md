# Wave Player

A VST2 / VST3 / CLAP instrument that plays the **Nord Wave Kontakt library** (990 programs in 8 banks) directly from its `.nki` monolith files, with a red, hardware-style panel: LED program display, name display, bank buttons, a patch browser and real-time controls.

![Wave Player](docs/screenshot.png)

> **The samples are not included.** You need your own copy of the library (`Bank-01` … `Bank-08 (USER)` folders of Kontakt 4 monolith `.nki` files). The plugin reads the audio straight out of those files; nothing is extracted or duplicated.
>
> This is an independent project, not affiliated with or endorsed by Clavia or Native Instruments.

## Features

- All 990 programs, mapped exactly as in Kontakt: key and velocity zones, root keys, loop points, amp envelope (AHDSR), velocity sensitivity, pitch-bend range, low-pass filter, program volume.
- Program ◀ ▶, Bank 1–8, a click-to-load browser, mouse-wheel over the display, MIDI program change (+ CC0 bank select).
- Relative knobs for the envelope, filter frequency and velocity sensitivity: 12 o'clock is "as programmed". The display shows the real value (ms, Hz, %) while turning.
- Resonance, stereo delay, reverb, master volume, octave shift, level meter.
- Mod wheel → vibrato, sustain pedal, clickable mini keyboard with zone map.
- Background loading thread, 64 voices, cubic (Hermite) interpolation, resizable window.

## Install (Windows)

Download `WavePlayer-windows-x64.zip` from **Releases** (or the latest **Actions** run) and see [INSTALL.txt](INSTALL.txt).

In short: FL Studio only scans VST3 plugins in `C:\Program Files\Common Files\VST3`. The VST2 `WavePlayer.dll` can live in any folder you add under *Options → Manage plugins → Plugin search paths*.

The first time it runs, the plugin looks for the library in a few likely places. If it isn't found, click **LIBRARY…** and pick any `.nki` inside it; the location is remembered in `%APPDATA%\WavePlayer\library.txt`.

## Build

Requires git, make, python3 and a C++17 compiler. The [DPF](https://github.com/DISTRHO/DPF) framework is a git submodule.

```sh
git clone --recursive https://github.com/pgopaul/wave-player.git
cd wave-player

# Windows plugins, cross-compiled from Linux (Debian/Ubuntu: apt install g++-mingw-w64-x86-64-posix)
make windows

# native build (Linux needs libgl-dev libx11-dev libxext-dev libxrandr-dev libxcursor-dev)
make
```

Output lands in `bin/`. GitHub Actions builds the Windows plugins on every push, and attaches a zip to a release when you push a `v*` tag.

## How it works

Kontakt 2–4.1 monoliths are a container: a directory of UTF-16 file names, the WAV files stored back to back, then the instrument definition as zlib-compressed XML (`K2_Container` → groups, zones, loops, modulators, effects).

| Path | What it does |
|---|---|
| `tools/extract_nki.py` | Reads every `.nki` and records zones, loops, envelopes, filters and the **byte offset** of each sample inside the file |
| `tools/make_index.py` | Turns that into `data/index.tsv`, the compact table compiled into the plugin |
| `tools/embed.py` | Generates C++ arrays from `data/` and `art/` (run automatically by `make`) |
| `plugin/WavePlayerPlugin.cpp` | DSP: library discovery, patch loading on a worker thread, voices, envelope, SVF filter, delay, reverb |
| `plugin/WavePlayerUI.cpp` | NanoVG interface: knobs, 7-segment LED, displays, browser, meter |
| `art/panel.py`, `art/layout.py` | Render the static panel (cairo) and generate `plugin/Layout.hpp` |
| `tools/render_test.cpp` | Offline harness: loads a program and renders a test phrase to WAV (`make render-test`) |

To regenerate the index from a library:

```sh
python3 tools/extract_nki.py "/path/to/library" /tmp/index.json.gz
python3 tools/make_index.py /tmp/index.json.gz data/index.tsv
```

Regenerating the panel art needs `pip install cairocffi` and the Liberation Sans Narrow font: `cd art && python3 layout.py && python3 panel.py`.

## Credits

- [DPF – DISTRHO Plugin Framework](https://github.com/DISTRHO/DPF) (ISC licence)
- DejaVu Sans Condensed Bold font, embedded in the UI (Bitstream Vera licence, see `art/DejaVu-LICENSE.txt`)
- Kontakt format details and the filter cutoff table were cross-checked against [ConvertWithMoss](https://github.com/git-moss/ConvertWithMoss) by Jürgen Moßgraber
