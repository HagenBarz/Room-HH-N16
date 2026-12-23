# Room HH-N16

**Room HH-N16** is a True-Stereo room simulation and algorithmic reverb audio plugin (**VST3**, **LV2**, and **Standalone**) built with C++17 and [JUCE](https://juce.com/).

At its core sits a mathematically lossless **$N = 16$ Permuted Householder Feedback Delay Network (FDN)** with orthogonal Givens L/R cross-feed, paired with a **3D Image-Source True-Stereo Early Reflections engine** across 12 physical room geometries and exact **ISO $RT_{60}(f)$** frequency-dependent absorption up to **70 seconds**.

![Room HH-N16 — Envelope View](docs/ui-envelope.png)
*Time-domain Envelope view showing 3D Early Reflections, 3-band decay envelopes, and live stereo/correlation metering.*

![Room HH-N16 — RT60 Spectral View](docs/ui-rt60.png)
*Frequency-dependent $RT_{60}$ view with Low/High crossovers and Input HPF/LPF excitation curves.*

---

## Features

- **Lossless True-Stereo $N = 16$ Householder FDN**
  - Exact orthogonal feedback matrix $A(\theta) = G(\theta) \cdot P_{\text{LR}} \cdot H_{16}$ ($A^T A = I_{16}$ for all cross-feed angles), eliminating the `0.875` self-reflection diagonal of a standard Householder matrix while keeping $O(N)$ complexity.
  - 16 mutually coprime, sample-rate-invariant delay lengths interleaved across Left (`0..7`) and Right (`8..15`) hemispheres via Thue-Morse ordering.
  - 16 quadrature LFOs with **4-point Hermite cubic interpolation** for smooth, resonance-free modulation.
- **3D Image-Source Early Reflections (42 Spatial Taps)**
  - True 4-path stereo reflection matrix ($L \to L$, $L \to R$, $R \to L$, $R \to R$) synthesized from 1st- to 3rd-order Allen & Berkley 3D image sources with physical ITD, energy-preserving ILD, and wall/head-shadow absorption.
  - **12 selectable architectural geometries** with click-free 25 ms crossfading:
    *Close Booth, Tiled Room, Studio Room, Jazz Club, Echo Chamber, Wide Stage, Scoring Stage, Shoebox Hall, Cathedral Nave, Backwall Slap, Concrete Garage, Open Courtyard*.
- **Exact Frequency-Dependent Decay ($RT_{60}$)**
  - Per-line cascaded 2nd-order Butterworth Low-Shelf & High-Shelf Jot absorption filters (`0.20 s – 70.0 s`) with guaranteed strict passivity ($|H(e^{j\omega})| < 1$).
  - Dedicated 12 dB/oct Butterworth **Input Filter** (`LOW CUT` & `HIGH CUT`) and 4-stage True-Stereo **Allpass Input Diffusor**.
- **Studio Mixing & Workflow**
  - Equal-power **`ER / LATE`** balance (`0%` = ER Only, `50/50`, `100%` = Late Only), unity-calibrated wet output, studio-calibrated **`MIX`** curve, and **`MIX LOCK`** toggle for auditioning presets without losing your mix level.
  - Dual-mode **Reverb Visualizer** (`ENVELOPE` with live 3D ER stems & `-40 dB` mix-floor marker, and `RT60` spectral decay curve with input-filter excitation shading) plus live stereo RMS & correlation metering.
- **High-Performance Portable DSP**
  - 64-sample L1-cache-resident sub-block processing, guard-mirrored ring buffers, SIMD-friendly SoA absorption bank, and cached HiDPI visualizer rendering — runs on standard portable `x86-64` CPUs at **< 1 % single-core CPU @ 48 kHz**.
- **External XML Preset System**
  - Recursive folder-to-submenu preset browser with live rescanning, **28 curated factory presets** across 5 categories (auto-installed on first launch), **`SAVE`** dialog, and **`Restore Factory Presets`**.

---

## Controls

| Section | Parameters |
| :--- | :--- |
| **SPACE** | `SIZE` (5.0 – 45.0 m), `PRE-DELAY` (0 – 250 ms), `DECAY` (0.20 – 70.0 s), `DIFFUSION` (0 – 100 %) |
| **TRUE-STEREO & MIX** | `ER SHAPE` (12 geometries), `LOCK` (Mix Lock), `CROSSFEED` (0 – 100 %), `ER / LATE` (ER Only – Late Only), `WIDTH` (0 – 150 %), `MIX` (0 – 100 %) |
| **ABSORPTION / RT60** | `BASS MULT` (0.25× – 2.00×), `LOW XO` (80 – 800 Hz), `TREBLE` (0.10× – 1.00×), `HIGH XO` (1.5 – 12.0 kHz) |
| **INPUT FILTER** | `LOW CUT` (20 – 500 Hz), `HIGH CUT` (1.5 – 20 kHz / OFF) |
| **MODULATION** | `MOD RATE` (0.05 – 2.00 Hz), `MOD DEPTH` (0 – 100 %) |

---

## External XML Presets

Presets are stored as human-readable `.xml` files (`<RoomHHN16Preset>`) in your user configuration directory:

- **Linux:** `~/.config/Haba the Jut/Room HH-N16/Presets/` *(respects `$XDG_CONFIG_HOME`)*
- **macOS:** `~/Library/Application Support/Haba the Jut/Room HH-N16/Presets/`
- **Windows:** `%APPDATA%\Haba the Jut\Room HH-N16\Presets\`

On first launch, all 28 factory presets are automatically exported into categorized subfolders along with an empty `User/` folder. Any subfolder hierarchy you create inside `Presets/` automatically appears as nested submenus the next time you open the preset menu.

---

## Building from Source

### Prerequisites
- C++17 compiler (`g++` / `clang++` / MSVC)
- [JUCE](https://github.com/juce-framework/JUCE) (tested with JUCE 9.0.x) and Projucer
- On Linux: ALSA, FreeType2, Fontconfig, libcurl, GTK+3 / WebKit2GTK development packages

### Build Steps (Linux / Projucer)
1. Open `Room HH-N16.jucer` in **Projucer**.
2. Point the JUCE module paths to your local JUCE checkout and save the project (this generates `Builds/` and `JuceLibraryCode/`).
3. Build **VST3**, **LV2**, and **Standalone** in Release mode:
   ```bash
   make -C Builds/LinuxMakefile CONFIG=Release -j$(nproc)
   ```

### Running the Standalone DSP Verification Suite
The DSP core in `Source/DSP/` is completely JUCE-independent and includes a standalone C++17 verification harness testing matrix orthogonality, filter passivity, True-Stereo 4-path separation, multi-band Schroeder $RT_{60}$ across 44.1 / 48 / 96 kHz, IACC decorrelation, and automation stability:

```bash
g++ -O3 -std=c++17 -fno-math-errno -fno-trapping-math Tests/dsp_verify.cpp -o Tests/dsp_verify
./Tests/dsp_verify
```

To also export True-Stereo impulse responses (`ir_left_source.wav`, `ir_right_source.wav`, `ir_center_source.wav`):

```bash
./Tests/dsp_verify --dump-wav
```

---

## Project Structure

```text
Source/
  DSP/
    DelayLine.h           # Guard-mirrored power-of-two ring buffer (Linear & 4-pt Hermite)
    AbsorptionFilter.h    # 2nd-order Butterworth shelf & 16-lane SoA Jot absorption bank
    AllpassDiffusor.h     # 4-stage True-Stereo allpass input diffusor
    EarlyReflections.h    # 12-geometry 3D image-source True-Stereo ER engine (42 taps)
    HouseholderFDN.h      # Sub-block decoupled N=16 permuted Householder + Givens FDN
    RoomHHN16Engine.h     # Full 64-sample sub-block DSP pipeline & metering
  Presets/
    PresetManager.h       # External XML preset store, auto-seeding & recursive menu tree
  UI/
    RoomHHN16LookAndFeel.h
    ReverbVisualizer.h    # Cached HiDPI Envelope & RT60 visualizer + live stereo meters
  PluginProcessor.h / .cpp
  PluginEditor.h / .cpp
Tests/
  dsp_verify.cpp          # Automated DSP measurement & verification suite
```

---

## License

Copyright (C) Haba the Jut ([hagenbarz.de](https://hagenbarz.de))

This project is licensed under the **GNU General Public License v3.0 (GPLv3)** — see the [LICENSE](LICENSE) file for details.
