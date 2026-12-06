# TAPIIR (Modernized UI)

![TAPIIR Modern UI](doc/screenshot.png)

A modernized **Dear ImGui + SDL2 + OpenGL3** port of **Tapiir** (`v0.7.3`), the classic real-time 6-tap multitap delay and feedback matrix audio processor originally created by Maarten de Boer (2000–2002).

## What's New
- **Hardware-Accelerated Dark Studio UI:** Replaces the legacy 2002 FLTK 1.0 widget toolkit with a modern, resizable OpenGL3/Dear ImGui interface using system TrueType typography.
- **Enhanced Routing & Tap Controls:** Bipolar `-1.00` to `+1.00` gain sliders with double-click zero reset and instant phase inversion (`+`/`-`), alongside 8-digit precision delay sliders, direct sample entry, and BPM/Division sync.
- **Interactive Visualizers:** Includes a real-time stereo Impulse Response (`Show IR`) oscilloscope and a vector Signal Flow Diagram (`Diagram`).
- **Directory & Quick-Jump Preset Browser:** Full filesystem navigation for loading and saving `.mtd` presets, with one-click bookmarks to `Home` and `examples/`.
- **Zero-Bloat Build:** Compiles cleanly on modern Linux distributions via a standalone `Makefile` while keeping the original ALSA and JACK real-time DSP engine intact.

## Dependencies (Debian / Ubuntu)
```bash
sudo apt update
sudo apt install -y build-essential libsdl2-dev libgl1-mesa-dev libasound2-dev libjack-jackd2-dev git
```

## Build & Run
```bash
make setup
make -j\$(nproc)
```

Launch with JACK or ALSA:
```bash
./tapiir_modern --jack
# or
./tapiir_modern --alsa
```

## Credits & License
- **Original DSP Engine & Concept:** Maarten de Boer (`maarten@resorama.com`)
- **Modern UI Port:** Doug Dymacek
- **License:** GNU General Public License (GPL) — see `COPYING` for details.
