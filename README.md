# TAPIIR (Modernized UI)

![TAPIIR Modern UI](doc/tapiir_main.png)
![TAPIIR Response](doc/tapiir_IR.png)
![TAPIIR Diagram](doc/tapiir_signal.png)

A modernized **Dear ImGui + SDL2 + OpenGL3** port of **Tapiir** (`v0.7.3`), the classic real-time 6-tap multitap delay and feedback matrix audio processor originally created by Maarten de Boer (2000–2002).

## What's New
- **Hardware-Accelerated Dark Studio UI:** Replaces the legacy 2002 FLTK 1.0 widget toolkit with a modern, resizable OpenGL3/Dear ImGui interface using system TrueType typography.
- **Enhanced Routing & Tap Controls:** Bipolar `-1.00` to `+1.00` gain sliders with double-click zero reset and instant phase inversion (`+`/`-`), alongside 8-digit precision delay sliders, direct sample entry, and BPM/Division sync.
- **Interactive Visualizers:** Includes a real-time stereo Impulse Response (`Show IR`) oscilloscope and a vector Signal Flow Diagram (`Diagram`).
- **Directory & Quick-Jump Preset Browser:** Full filesystem navigation for loading and saving `.mtd` presets, with one-click bookmarks to `Home` and `examples/`.
- **Zero-Bloat Build:** Compiles cleanly on modern Linux distributions via a standalone `Makefile` while keeping the original ALSA and JACK real-time DSP engine intact.
- **Repository & Build Cleanup:** Removed Legacy 2002 Autotools & Unused Files: Cleaned up obsolete configure, Makefile.am, Makefile.in, aclocal.m4, depcomp, install-sh, missing, mkinstalldirs, old binaries (tapiir, tapiir_alsa, tapiir_jack), compiled .o files, and temporary text dumps (all_tapiir_src.txt, tapiir_src.txt, list1.txt).
- **Per-Tap Stereo Panning & 6-Tap Ping-Pong Generator**	Added GetPanFromMTD() and SetPanToMTD() to TapUIState, deriving each tap's stereo position (L100 to R100) from the existing 8×9 output matrix and applying an equal-power pan law (cos/sin) while preserving level, phase polarity, and .mtd preset compatibility.
	• Added a per-tap Pan slider (L100–C–R100, double-click to center) inside DrawTapPanel next to the sample delay input.
	• Added a Ping-Pong generator popup (ApplyPingPongMatrix) with adjustable Cascade Feedback, Tap Output Level, Sum L+R Input to Tap 1, and Center All Pans, automatically cascading Taps 1→6 while alternating hard-Left and hard-Right output routing.
- **Feedback Low-Pass & High-Pass Filtering (Analog Tape Character)** Added lightweight, real-time-safe 1-pole High-Pass (20 Hz–2000 Hz) and Low-Pass (400 Hz–20000 Hz) feedback filters per delay line (ProcessFeedbackFilter) with zero-overhead bypass when set to Off.
	• Exposed virtual SetFilterCutoffs(), GetHPCutoff(), and GetLPCutoff() methods on MTDBase and implemented them in MTD.
	• Added logarithmic HPF and LPF sliders (with double-click bypass) plus a one-click Tape warmth toggle (140 Hz HPF / 3.8 kHz LPF) to the top toolbar.
- **UI Layout & Interactive Visualizer Upgrades** Moved Ping-Pong, Show IR, and Diagram out of the top toolbar and stacked them vertically in the bottom utility column between the About card and the Right Output Mixer.
    • Live Stereo Impulse Response (ComputeIR & DrawIRModal): Fixed the 256-sample cutoff bug so real-world delay lengths (up to 5 seconds) peak-hold cleanly into the 512-point stereo scope, live-update while open, and reflect the active HPF/LPF tape filtering.
	• Signal Flow Diagram (DrawDiagramModal): Added live [L/C/R] pan badges to every tap block and color-coded Left (Cyan) and Right (Amber) output routing lines.
- **Per-Tap Mute (M) & Solo (S) Controls** Added muted, soloed, savedOutL, savedOutR, and hasSavedOut to TapUIState so muting or soloing temporarily gates Left/Right output sends without losing saved output levels, phase polarity, or stereo pan positions.
	• Updated GetPanFromMTD() and SetPanToMTD() to preserve and display each tap's saved stereo pan while muted or soloed.
	• Added ApplyMuteSoloState() to AppState (with Solo overriding Mute in standard DAW mixer style) and updated RefreshAllFromMTD() to reset mute/solo states when loading a preset.
    • Added red M and amber S toggle buttons to the top-right header of every Tap 1–6 panel.
	• Updated ApplyPingPongMatrix() to reset active mute/solo flags when applying a new ping-pong matrix.
- **Tap Tempo (Tap Button + T Key Hotkey)** Added RegisterTapTempo(AppState& app) using a 5-tap (4-interval) rolling average via SDL_GetTicks64() with an automatic 2-second inactivity reset.
	• Automatically enables BPM sync and recalculates all 6 taps' sample lengths on the second tap.
	• Added a Tap button next to DIV on the top toolbar and bound the T key (when no text input is active).
- **Standalone Live Visualizer Windows** Converted both Impulse Response (Show IR) and Signal Flow Diagram (Diagram) from blocking modals into independent native SDL2/OpenGL3 desktop windows (TAPIIR - Live Stereo Impulse Response and TAPIIR - Live Signal Flow Diagram), each with its own ImGuiContext so they run side-by-side in real time alongside the main workspace.
• Added dirty-flag recalculation to DrawIRWindow so the stereo IR scope updates live at 60 FPS whenever parameters change without wasting CPU when idle.
• Added responsive horizontal scaling and live Mute (M) indicators to DrawDiagramWindow.
- **Interactive Multi-Mode Signal Flow Diagram** Upgraded the standalone Signal Flow Diagram (Diagram) window with three switchable visualization modes and real-time interactive patching: Compact Bus: Preserves the high-level 8×9 Mix Matrix overview showing stereo input/output sends, delay lengths, panning badges, and feedback loops. - Classic Schematic: Faithfully recreates Maarten de Boer’s original 2002 Tapiir DSP schematic with split Left (Cyan) and Right (Amber) input rails, dotted tap and output mixer blocks, multiplier (\(\otimes \)) and summing (\(\oplus \)) nodes, \(z^{-p}\) delay blocks with active EQ filter indicators, feedback return buses, and classic semicircular wire-jump bridge arcs. - Interactive Patch: Builds on the full DSP schematic with direct manipulation—hover over any tap block to isolate its incoming and outgoing signal paths, toggle per-tap Mute (M) and Solo (S) states inline, or click any \(\otimes \) gain node (including tap and output master gains) to adjust levels (-1.00 to +1.00), zero connections, or invert phase polarity in real time alongside the live Stereo IR scope. - Toolbar Filters & Polarity Legend: Added quick toggles for Active Only (hides 0.00 gain routes to declutter complex matrices), Gain Labels (displays numeric gain values on active paths), and Bridge Arcs, paired with color-coded +Phase/L (Cyan) and -Phase/R (Amber) visual indicators.
- **Quick-Load Preset Bar** Added a < (Previous), [Preset Dropdown], and > (Next) bar to both the main workspace toolbar and the Diagram toolbar, automatically discovering .mtd presets (including examples/ or /usr/local/share/tapiir) for instant single-click auditing.
- **Streamlined Main Workspace Toolbar** Replaced the four separate file buttons (Load Preset, Reload, Save Preset, Save As...) with a single compact File menu button to free up ~300 pixels of horizontal width. Separated File & Presets, Tempo (BPM / DIV / Tap), and Feedback Tape Filtering (HPF / LPF / Tape) with | dividers, removed the +/- step buttons on ##bpm so the 3-digit BPM readout fills the input box clearly, and made the right-aligned status message auto-hide if the window is narrowed.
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
