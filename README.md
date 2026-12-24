# Room HH-N16

**Room HH-N16** is a cross-platform True-Stereo room simulation and algorithmic reverb audio plugin (**VST3**, **AU**, **LV2**, and **Standalone**) for **Linux**, **macOS (Universal)**, and **Windows**, built with C++17 and [JUCE](https://juce.com/).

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

## Installation (Prebuilt Releases)

Prebuilt binaries for **Linux (x86-64)**, **macOS (Universal: Apple Silicon & Intel)**, and **Windows (x64)** are available on the [Releases](https://github.com/HagenBarz/Room-HH-N16/releases) page:

- **Linux (`x86-64`):** Extract the `.tar.gz` archive and run `./install.sh` (installs VST3, LV2 & Standalone for the current user without `sudo`; supports `--uninstall` and `sudo ./install.sh --system`).
- **macOS (Universal):** Extract the `.zip` archive and copy:
  - `Room HH-N16.vst3` → `~/Library/Audio/Plug-Ins/VST3/`
  - `Room HH-N16.component` → `~/Library/Audio/Plug-Ins/Components/`
  - `Room HH-N16.lv2` → `~/Library/Audio/Plug-Ins/LV2/`
  - `Room HH-N16.app` → `/Applications/` *(optional)*
- **Windows (`x64`):** Extract the `.zip` archive and copy:
  - `Room HH-N16.vst3` → `C:\Program Files\Common Files\VST3\`
  - `Room HH-N16.lv2` → `C:\Program Files\Common Files\LV2\`

---

## Building from Source

### Prerequisites
- CMake 3.22+ and a C++17 compiler (`g++` / `clang++` / Xcode / MSVC 2022)
- Git (CMake automatically fetches **JUCE 9.0.7** via `FetchContent` if `-DJUCE_DIR` is not specified)
- **Linux only:** ALSA, FreeType2, Fontconfig, X11, OpenGL, and GTK+3 development packages (no WebKit2GTK or libcurl required):
  ```bash
  sudo apt-get install build-essential cmake ninja-build pkg-config \
    libasound2-dev libfontconfig1-dev libfreetype6-dev libgl1-mesa-dev \
    libglu1-mesa-dev libgtk-3-dev libx11-dev libxcomposite-dev libxcursor-dev \
    libxext-dev libxinerama-dev libxrandr-dev libxrender-dev
  ```

### Cross-Platform CMake Build

#### Linux
```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
```

#### macOS (Universal: Apple Silicon + Intel)
```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"
cmake --build build --parallel
```

#### Windows (x64, Visual Studio 2022)
```powershell
cmake -B build -A x64
cmake --build build --config Release --parallel
```

Built plugins are placed in `build/RoomHHN16_artefacts/Release/`. Pass `-DJUCE_DIR=/path/to/JUCE` to build against a local JUCE checkout offline, or `-DROOMHHN16_COPY_PLUGIN_AFTER_BUILD=ON` to install plugins automatically after building.

### Running the Standalone DSP Verification Suite
The DSP core in `Source/DSP/` is completely JUCE-independent and includes an automated C++17 verification harness testing matrix orthogonality, filter passivity, True-Stereo 4-path separation, multi-band Schroeder $RT_{60}$ across 44.1 / 48 / 96 kHz, IACC decorrelation, and automation stability.

Run it via CTest right after building:

```bash
ctest --test-dir build -C Release --output-on-failure
```

To export True-Stereo impulse responses (`ir_left_source.wav`, `ir_right_source.wav`, `ir_center_source.wav`):

```bash
./build/dsp_verify --dump-wav
```

---

## Project Structure

```text
CMakeLists.txt            # Cross-platform CMake build (Linux / macOS / Windows)
packaging/linux/
  install.sh              # User & system-wide Linux installer / uninstaller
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
  dsp_verify.cpp          # Automated DSP measurement & verification suite (CTest)
```

---

## License

Copyright (C) Haba the Jut ([hagenbarz.de](https://hagenbarz.de))

This project is licensed under the **GNU General Public License v3.0 (GPLv3)** — see the [LICENSE](LICENSE) file for details.
