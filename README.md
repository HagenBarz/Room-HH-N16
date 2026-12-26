# Room HH-N16

![Room HH-N16 — Envelope View](docs/ui-envelope.png)
*Time-domain Envelope view showing 3D Early Reflections, 3-band decay envelopes, and live stereo/correlation metering.*

![Room HH-N16 — RT60 Spectral View](docs/ui-rt60.png)
*Frequency-dependent $RT_{60}$ view with Low/High crossovers and Input HPF/LPF excitation curves.*

---

**Room HH-N16** is a cross-platform True-Stereo room simulation and algorithmic reverb audio plugin (**VST3**, **AU**, **LV2**, and **Standalone**) for **Linux**, **macOS (Universal)**, and **Windows**, built with C++17 and [JUCE](https://juce.com/).

At its core sits a mathematically lossless **$N = 16$ Permuted Householder Feedback Delay Network (FDN)** with orthogonal Givens L/R cross-feed, paired with a **3D Image-Source True-Stereo Early Reflections engine** across 12 physical room geometries and exact **ISO $RT_{60}(f)$** frequency-dependent absorption up to **70 seconds**.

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

## Formats

- VST3 (Linux, macOS, Windows)
- LV2 (Linux, macOS, Windows)
- AU (macOS)
- Standalone (Linux, macOS, Windows)

## Downloads & Installation

Prebuilt binaries for **Linux (`x86_64`)**, **macOS (Universal `arm64` + `x86_64`, macOS 11+)**, and **Windows (`x86_64`)** are available on the [Releases](https://github.com/HagenBarz/Room-HH-N16/releases) page as `.zip` archives with matching `.sha256` checksum files.

### Linux (`x86_64`)

```bash
unzip Room-HH-N16-vX.Y.Z-linux-x86_64.zip
cd Room-HH-N16-vX.Y.Z-linux-x86_64
./install.sh
```

Supports `--vst3-only`, `--lv2-only`, `--uninstall`, and `sudo ./install.sh --system`.

Manual plugin folders:
- **VST3:** `~/.vst3/Haba the Jut/`
- **LV2:** `~/.lv2/`
- **Standalone:** `~/.local/bin/Room HH-N16`

### macOS (Universal `arm64` + `x86_64`)

```bash
unzip Room-HH-N16-vX.Y.Z-macos-universal.zip
cd Room-HH-N16-vX.Y.Z-macos-universal
./install.sh
```

Release builds are ad-hoc signed (not Apple-notarized); `./install.sh` automatically clears `com.apple.quarantine`. Use `./install.sh --uninstall` to remove.

Manual plugin folders:
- **VST3:** `~/Library/Audio/Plug-Ins/VST3/Haba the Jut/`
- **AU:** `~/Library/Audio/Plug-Ins/Components/`
- **LV2:** `~/Library/Audio/Plug-Ins/LV2/`
- **Standalone:** `/Applications/Room HH-N16.app`

### Windows (`x86_64`)

Extract `Room-HH-N16-vX.Y.Z-windows-x86_64.zip` and right-click `install.bat` → **Run as administrator** (use `uninstall.bat` to remove).

Manual plugin folders:
- **VST3:** `C:\Program Files\Common Files\VST3\Haba the Jut\`
- **LV2:** `C:\Program Files\Common Files\LV2\`
- **Standalone:** `Standalone\Room HH-N16.exe`

### Verifying Checksums

```bash
# Linux
sha256sum -c Room-HH-N16-vX.Y.Z-linux-x86_64.sha256

# macOS
shasum -a 256 -c Room-HH-N16-vX.Y.Z-macos-universal.sha256
```

```powershell
# Windows (PowerShell)
Get-FileHash .\Room-HH-N16-vX.Y.Z-windows-x86_64.zip -Algorithm SHA256
Get-Content .\Room-HH-N16-vX.Y.Z-windows-x86_64.sha256
```

---

## Building from Source

### CMake (Recommended, Cross-Platform)

Requirements:

- CMake 3.22+
- A C++17 compiler (GCC/Clang on Linux, Xcode/Clang on macOS, MSVC on Windows)
- JUCE 9 (fetched automatically via CMake `FetchContent`, or pass a local checkout via `-DJUCE_DIR=/path/to/JUCE`)

Configure and build (Release):

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
```

The built plugins are written to `build/RoomHHN16_artefacts/Release/`. To automatically copy plugins to your plugin directories after building (including VST3 into `.../VST3/Haba the Jut/`), add `-DPLUGIN_COPY_AFTER_BUILD=ON`.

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

## Credits & Third-Party Libraries

- **[JUCE Framework](https://juce.com/) ([GitHub](https://github.com/juce-framework/JUCE))**  
  Cross-platform C++ audio plugin and GUI framework by Raw Material Software Limited.  
  *License: GNU General Public License v3.0 (GPL-3.0) / JUCE Commercial License.*

- **[Steinberg VST3 Interface](https://www.steinberg.net/)**  
  VST is a registered trademark of Steinberg Media Technologies GmbH.

---

## License

Because this project uses the open-source edition of the **JUCE** framework, it is distributed under the **[GNU General Public License v3.0 (GPL-3.0)](LICENSE)**.

---

## Author

**Hagen Barz** – [hagenbarz.de](https://hagenbarz.de)
