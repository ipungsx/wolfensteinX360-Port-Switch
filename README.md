# Wolfenstein (2009) — Nintendo Switch Port

Static recompilation port of **Wolfenstein (2009)** (Xbox 360, Title ID `415607DE`) for **Nintendo Switch**, built with [ReXGlue](https://github.com/rexglue/rexglue-sdk) and native **deko3d** rendering.

> **Legal Notice:** This repository contains no copyrighted game files, binaries, or game assets. You must supply your own Xbox 360 copy of *Wolfenstein (2009)* (`default.xex` SHA-256: `100eb52bcefc45822f8cd998217a6cd0a0c1e56e670c64fd3c3922e135ff4445`).

---

## Status (`v0.2.8`)

- **Renderer:** Native **deko3d** (`RenderDk`) on Tegra X1 / Maxwell with a precompiled Maxwell DKSH shader cache (`4,469` compiled variants from `890` Xbox 360 shaders, 0 failures).
- **What's fixed in `v0.2.8`:**
  - **Shadow speckles (`4×8` warp corruption) fixed:** Traced to a Maxwell scheduling bug in `uam` (`SchedDataCalculatorGM107::setDelay`, `sdk-patches/0029`). Dependency barriers on Maxwell require `stall >= 2` before a waiter executes, but at basic-block boundaries `setDelay` inspected the next block's entry before it was visited (wait mask still `0`) and emitted `stall = 1`. In the shadow-mask pixel shaders (`ps 807`, `ps 421`, `ps 664`), `MOV R0, RZ` at the start of the next block then overwrote `R0` (`1/w`) while `IPA.MULTIPLY` was still reading it, zeroing whole 32-thread fragment warps. Fixed in `uam` (patch 8) across all `1,239` affected shaders (`2,671` sites), bumped the DKSH compiler ID (`patches 1-8`) so stale caches are ignored automatically, and rebuilt `shadercache_dksh.bin`.
  - **Window bright-box artifact fixed:** Wolfenstein's predicated-tiling depth resolve (`CopiarProfundidad`) and color-aliased EDRAM depth restore (`Dibujar`) previously used `Copiar3D` (`gl_FragDepth` only), which dropped the 8-bit stencil plane. Uncompressed `Z24S8` resolves and restores now use `dkCmdBufCopyImage` (`sdk-patches/0028`) so both depth and stencil survive.
  - **Achievements folder moved to `profile/`:** `profile/achievements/names.toml` is now auto-generated on first boot alongside `profile/achievements/415607DE.toml` (all 49 Xbox 360 achievements).
  - **Earlier fixes included:** Trainyard `0xCE01` 2 MB virtual-memory commit fix, `x = 640` depth-tile stitching (`0026`), `dsVfetch` for modified `r0.x` shadow-volume vertex shaders (`0027`), half-pitch 4× MSAA clears, and multi-rect stencil clears.

---

## Requirements

- A Nintendo Switch running Atmosphere CFW with **Title Takeover** (hold **R** when launching any installed title — Applet Mode does not provide enough memory; 3 GiB heap is required).
- Your own retail Xbox 360 ISO / dump of **Wolfenstein (2009)** (`default.xex` SHA-256 above).
- Python 3 on PC to extract your ISO with `wolfenstein/tools/stage_sd.py`.

---

## Installation

### 1. Download the Release
Grab `wolfenstein_v0.2.8.zip` (or the individual files) from the [Releases](https://github.com/ipungsx/wolfensteinX360-Port-Switch/releases) page:
- `wolfenstein.nro` (**v0.2.8**)
- `shadercache_dksh.bin` (rebuilt with `uam` patch 8 — required alongside `v0.2.8`)
- `wolf_shaders.dslib` (if you don't build the shader library yourself)

> **Upgrading from an older build?** Replace **both** `wolfenstein.nro` and `shadercache_dksh.bin`. Any old `cache/nfsmw_dksh.bin` on your SD card will be rejected automatically by the new compiler ID (`patches 1-8`).

### 2. Extract Your Game Files
Extract your Xbox 360 ISO with the staging script:

```bash
python3 wolfenstein/tools/stage_sd.py "Wolfenstein.iso" -o game
```

The script checks `default.xex` against the expected SHA-256 and can resume if interrupted.

### 3. (Optional) Build the Shader Library & DKSH Cache Locally
If you prefer to generate `wolf_shaders.dslib` and `shadercache_dksh.bin` from your own `game/base360/shaders.pk4` (requires `dxc`, `spirv-val`, `clang++`, `cmake`, `ninja`, and the patched `sdk/` tree):

```bash
python3 wolfenstein/tools/extract_shaders.py game/base360/shaders.pk4 -o /tmp/wolf_shaders_raw
DKSH=1 ./shaders/build_library.sh /tmp/wolf_shaders_raw /tmp/wolf_shaders_out
```

### 4. SD Card Layout

```text
sdmc:/switch/wolfenstein/
├── wolfenstein.nro
├── wolf_shaders.dslib
├── shadercache_dksh.bin
├── profile/
│   └── achievements/
│       ├── names.toml        (auto-generated on first boot)
│       └── 415607DE.toml     (created when achievements unlock)
└── game/
    ├── default.xex
    ├── wolfmp.xex
    ├── base/
    └── base360/
```

### 5. Launch
1. Hold **R** while opening any installed Switch title to enter **Homebrew Menu (Title Takeover)**.
2. Launch **Wolfenstein**.

---

## Controls & In-Game Overlay

- Standard Xbox 360 mapping (switchable between letter and positional A/B/X/Y in the menu).
- Press **`ZL + ZR + Minus (-)`** at any time to open the native deko3d overlay:
  - Handheld GPU clock (`307 / 384 / 460 MHz`), anisotropic filtering (`Trilinear`–`16x`), FXAA, film grain, volumetric light, brightness, gamma, rumble strength, and FPS counter (`ZL + ZR + Up` also toggles the FPS counter).
  - **`ACHIEVEMENTS`** opens the list of all 49 achievements with unlock status `(+) / ( )`, Gamerscore, and descriptions.
  - Press **`A`** on a setting to save to `wolf_opciones.toml`, **`B`** to close.

---

## Building From Source

1. Install devkitPro Switch toolchain (`switch-dev`, `deko3d`) plus `cmake`, `ninja`, `python3`, `git`, and `clang >= 19`.
2. Run ReXGlue static codegen on your own `default.xex`:
   ```bash
   wolfenstein/tools/codegen.sh path/to/game/default.xex
   ```
3. Build the NRO (this clones/initializes `sdk/`, runs `sdk/tools/switch_setup.py`, and applies all 29 patches in `wolfenstein/sdk-patches/`):
   ```bash
   wolfenstein/tools/build_linux.sh
   ```
   Output: `wolfenstein/out/sw/wolfenstein.nro`.

### Repository Layout
- `wolfenstein/src/` — Port entry point, GPU/shader hooks, options & achievements overlay
- `wolfenstein/sdk-patches/` — 29 patches applied on top of `rexglue-sdk-nx` (including `uam` patch 8)
- `wolfenstein/recomp/` — ReXGlue function list and manifest template
- `wolfenstein/tools/` — ISO extractor (`stage_sd.py`), shader extractor (`extract_shaders.py`), codegen & build scripts
- `shaders/` — Xenos → HLSL → SPIR-V → Maxwell DKSH shader toolchain

---

## Credits

This port builds directly on the work of the following projects and authors:

- **[ReXGlue SDK](https://github.com/rexglue/rexglue-sdk)** by Tom Clay — Xbox 360 static recompiler and runtime, incorporating components from **[Xenia](https://xenia.jp)** (Ben Vanik and contributors)
- **[rexglue-sdk-nx](https://github.com/nx-mod/rexglue-sdk-nx)** by nx-mod — Nintendo Switch port of ReXGlue and its Horizon / deko3d backend
- **[NFSMW-NX](https://github.com/StevensND/nfsmw-nx)** by StevensND — Horizon layer, deko3d renderer (`RenderDk`), and shader compilation tooling
- **[XenosRecomp](https://github.com/hedge-dev/XenosRecomp)** by hedge-dev and contributors — Xenos microcode to HLSL translator
- **[SwitchWakerHD](https://github.com/centollOS/SwitchWakerHD)** by centollOS — Vendored `uam` build and Maxwell scheduler patches
- **[devkitPro](https://devkitpro.org)** — `devkitA64`, `libnx`, `deko3d`, and `uam`
- **[SPIRV-Cross](https://github.com/KhronosGroup/SPIRV-Cross)** (Khronos Group) and **[DirectXShaderCompiler](https://github.com/microsoft/DirectXShaderCompiler)** (Microsoft)

Full dependency list and license details are in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

---

## License & Legal

- **Code License:** Port code in this repository is licensed under **GPL-3.0** ([LICENSE](LICENSE)). SDK patches in `wolfenstein/sdk-patches/` follow the SDK's **BSD-3-Clause** license, and `shaders/XenosRecomp` changes follow **MIT** ([shaders/LICENSE.md](shaders/LICENSE.md)).
- **No Game Assets:** This repository does not include, distribute, or link to any copyrighted *Wolfenstein (2009)* game files, executables, or assets. Users must supply their own legally owned Xbox 360 copy.
- **Trademarks:** *Wolfenstein* is a trademark of ZeniMax Media Inc. / id Software. *Nintendo Switch* is a trademark of Nintendo. *Xbox 360* is a trademark of Microsoft. This is an independent, non-commercial fan project and is not affiliated with or endorsed by any of these companies.