# Wolfenstein (2009) — Nintendo Switch Port

Static recompilation port of **Wolfenstein (2009)** (Xbox 360, Title ID `415607DE`) for **Nintendo Switch**, built with [ReXGlue](https://github.com/rexglue/rexglue-sdk) and native **deko3d** rendering.

> **Legal Notice:** This repository contains **no copyrighted game assets, binaries, or shaders**. You must provide your own legally dumped Xbox 360 copy of *Wolfenstein (2009)* (`default.xex` SHA-256: `100eb52bcefc45822f8cd998217a6cd0a0c1e56e670c64fd3c3922e135ff4445`).

---

## Current Release (`v0.2.1`)

- **Renderer:** Native Nintendo Switch **deko3d** (`RenderDk`) with precompiled Maxwell DKSH shader cache and inter-frame geometry store (`sdk-patches/0025`–`0028`).
- **Shaders:** Full 890-shader pipeline (`base360/shaders.pk4` + runtime UI/Bink shaders), 890/890 compiled to SPIR-V and Maxwell DKSH with 0 errors.
- **Achievements:** Full native deko3d achievements support with all 49 Xbox 360 achievements (`achievements/names.toml`), scrollable in-game viewer (`ZL + ZR + Minus → ACHIEVEMENTS`), and non-blocking unlock notifications.
- **Gameplay & Graphics Fixes (`v0.2.1`):**
  - Fixed Trainyard Horizon `0xCE01` virtual memory hang by committing guest memory in 2 MB (`kBlockSize`) chunks.
  - Fixed `x = 640` vertical screen split by stitching predicated depth resolve tiles (`0026-depth-resolve-tiles-into-their-texture.patch`).
  - Fixed rejected shadow-volume draws by routing modified `r0.x` vertex shaders through `dsVfetch` (`0027-manual-vfetch-when-r0x-modified.patch`).
  - Fixed half-pitch 4× MSAA clears and multi-rect stencil clears (`n = 6, 9, 12`) in `wolf_gpu.cpp`.
  - Fixed the center horizontal black box and X-ray depth artifacts by restoring EDRAM depth on color-aliased draws via 3D engine `Copiar3D` (`0028-edram-depth-restore-via-color-alias.patch`).
  - Fixed Tegra X1 / Maxwell `4×8` speckled shadow-mask artifacts by invalidating ZCULL on depth/stencil rectangle clears and disabling hardware depth compression (`nfsmw_dk_compresion_profundidad = false`) by default.

---

## Requirements

- A Nintendo Switch running Atmosphere CFW with **Title Takeover** support (Applet Mode does **not** have enough memory; 3 GiB heap is required).
- Your own Xbox 360 ISO / dump of **Wolfenstein (2009)** (PAL / NTSC-U retail `default.xex`).
- A PC with Python 3 to extract the game files (and optionally build the shader library & DKSH cache).

---

## Installation on Nintendo Switch

### 1. Download the Release
Download `wolfenstein_v0.2.1.zip` from the [Releases](https://github.com/ipungsx/wolfensteinX360-Port-Switch/releases) page. It contains:
- `wolfenstein.nro` (**v0.2.1**)
- `achievements/names.toml` (all 49 achievements for Title ID `415607DE`)

### 2. Extract Your Game Files
Extract your legal Xbox 360 ISO using the included staging tool:

```bash
python3 wolfenstein/tools/stage_sd.py "Wolfenstein.iso" -o game
```

The script verifies that `default.xex` matches the expected SHA-256 (`100eb52bcefc45822f8cd998217a6cd0a0c1e56e670c64fd3c3922e135ff4445`) and supports resuming if interrupted.

### 3. Build the Shader Library & Precompiled DKSH Cache
Extract all Xenos shaders from `game/base360/shaders.pk4` and compile them into `wolf_shaders.dslib` and `shadercache_dksh.bin` (requires `dxc`, `spirv-val`, `clang++`, and devkitPro `uam` for `DKSH=1`):

```bash
python3 wolfenstein/tools/extract_shaders.py game/base360/shaders.pk4 -o /tmp/wolf_shaders_raw
DKSH=1 ./shaders/build_library.sh /tmp/wolf_shaders_raw /tmp/wolf_shaders_out
```

This produces:
- `wolf_shaders.dslib` (890 translated Xenos → SPIR-V shaders)
- `shadercache_dksh.bin` (precompiled Maxwell DKSH cache for stutter-free rendering)

### 4. Copy to SD Card
Place all files on your Switch SD card using the following layout:

```text
sdmc:/switch/wolfenstein/
├── wolfenstein.nro
├── wolf_shaders.dslib
├── shadercache_dksh.bin
├── achievements/
│   └── names.toml
└── game/
    ├── default.xex
    ├── wolfmp.xex
    ├── base/
    └── base360/
```

> If `achievements/names.toml` is not present on first launch, the port will automatically export all 49 achievements from `default.xex` into `achievements/names.toml`. Unlocked progress is saved to `achievements/415607DE.toml`.

### 5. Launch
1. Hold **R** while launching any installed Switch game to enter **Homebrew Menu in Title Takeover mode** (do **not** launch from Album / Applet Mode).
2. Select **Wolfenstein**.

---

## Controls & In-Game Options

- Standard Xbox 360 layout mapped to Switch controls (A/B/X/Y by letter by default; Xbox positional layout can be toggled in options).
- **Port Settings & Achievements Menu:** Press **`ZL + ZR + Minus (-)`** at any time to open the native deko3d overlay:
  - Adjust handheld GPU clock (`307 / 384 / 460 MHz`), texture filtering (`Trilinear`–`16x`), FXAA, film grain, volumetric light, brightness, gamma, vibration, and FPS counter.
  - Select **`ACHIEVEMENTS`** and press **`A`** to browse all 49 achievements, unlock status `(+) / ( )`, Gamerscore, and descriptions.
  - Press **`A`** on any setting row to save to `wolf_opciones.toml`, **`B`** to close.

---

## Building From Source

See [`.github/workflows/build.yml`](.github/workflows/build.yml) for the complete automated Switch NRO build pipeline using `devkitpro/devkita64`, ReXGlue (`rexglue-sdk-nx`), and the 28 patches in `wolfenstein/sdk-patches/`.

### Repository Layout
- `wolfenstein/src/` — Port runtime, GPU/shader loader, options/achievements overlay, and Switch integration
- `wolfenstein/achievements/names.toml` — Metadata for all 49 Wolfenstein (2009) achievements
- `wolfenstein/sdk-patches/` — 28 patches applied on top of `rexglue-sdk-nx`
- `wolfenstein/tools/` — ISO extractor (`stage_sd.py`), shader extractor (`extract_shaders.py`), and build helpers
- `shaders/` — Xenos → HLSL → SPIR-V → Maxwell DKSH shader library toolchain