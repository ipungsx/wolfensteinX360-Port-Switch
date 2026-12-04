# Wolfenstein (2009) — Nintendo Switch Port

Static recompilation port of **Wolfenstein (2009)** (Xbox 360) for **Nintendo Switch**, built with [ReXGlue](https://github.com/rexglue/rexglue-sdk) and native **deko3d** rendering.

> **Legal Notice:** This repository contains **no copyrighted game assets, binaries, or shaders**. You must provide your own legally dumped Xbox 360 copy of *Wolfenstein (2009)* (`default.xex` SHA-256: `100eb52bcefc45822f8cd998217a6cd0a0c1e56e670c64fd3c3922e135ff4445`).

---

## Status

- **Renderer:** Native Nintendo Switch **deko3d** (`RenderDk`) with precompiled Maxwell DKSH shader cache and inter-frame geometry store (`sdk-patches/0025`).
- **Shaders:** Full 890-shader pipeline (`base360/shaders.pk4` + runtime UI/Bink shaders), 890/890 compiled to SPIR-V and Maxwell DKSH with 0 errors.
- **Verified End-to-End:** Boot → Legal & Intro → 3D Main Menu (`menu.mpk`) → New Campaign → OSA Briefing Cinematic → Level 1 Gameplay (`trainyard.mpk`).

---

## Requirements

- A Nintendo Switch running Atmosphere CFW with **Title Takeover** support (Applet Mode does **not** have enough memory; 3 GiB heap is required).
- Your own Xbox 360 ISO / dump of **Wolfenstein (2009)** (PAL / NTSC-U retail `default.xex`).
- A PC with Python 3 to extract the game files (and optionally build the shader library & DKSH cache).

---

## Installation on Nintendo Switch

### 1. Download the NRO
Download `wolfenstein.nro` from the [Releases](https://github.com/ipungsx/wolfensteinX360-Port-Switch/releases) page (or from the [`nro-build`](https://github.com/ipungsx/wolfensteinX360-Port-Switch/tree/nro-build) branch).

### 2. Extract Your Game Files
Extract your legal Xbox 360 ISO using the included staging tool:

```bash
python3 wolfenstein/tools/stage_sd.py "Wolfenstein.iso" -o game
```

The script automatically verifies that `default.xex` matches the expected SHA-256 (`100eb52bcefc45822f8cd998217a6cd0a0c1e56e670c64fd3c3922e135ff4445`) and supports resuming if interrupted.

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
└── game/
    ├── default.xex
    ├── wolfmp.xex
    ├── base/
    └── base360/
```

### 5. Launch
1. Hold **R** while launching any installed Switch game to enter **Homebrew Menu in Title Takeover mode** (do **not** launch from Album / Applet Mode).
2. Select **Wolfenstein**.

---

## Controls & In-Game Options

- Standard Xbox 360 layout mapped to Switch controls (A/B/X/Y by letter by default; Xbox positional layout can be toggled in options).
- **Port Options Menu:** Press **`ZL + ZR + Minus (-)`** at any time to open the port settings overlay.

---

## Building From Source

See [`.github/workflows/build.yml`](.github/workflows/build.yml) for the complete automated Switch NRO build pipeline using `devkitpro/devkita64`, ReXGlue (`rexglue-sdk-nx`), and the 25 patches in `wolfenstein/sdk-patches/`.

### Repository Layout
- `wolfenstein/src/` — Port runtime, GPU/shader loader, and Switch integration
- `wolfenstein/sdk-patches/` — Patches applied on top of `rexglue-sdk-nx`
- `wolfenstein/tools/` — ISO extractor (`stage_sd.py`), shader extractor (`extract_shaders.py`), and build helpers
- `shaders/` — Xenos → HLSL → SPIR-V → Maxwell DKSH shader library toolchain