# Third-party notices

This port builds on several open-source projects. Their licenses apply to their code and to the parts of this
repository derived from them.

## Upstream projects

| Project | Used for | License |
|---|---|---|
| [rexglue-sdk-nx](https://github.com/nx-mod/rexglue-sdk-nx) by nx-mod | The SDK (`sdk/`): Nintendo Switch fork of ReXGlue and its deko3d / Horizon runtime layer | BSD-3-Clause (`sdk/LICENSE`) |
| [NFSMW-NX](https://github.com/StevensND/nfsmw-nx) by StevensND | Original Switch port framework: Horizon layer, deko3d renderer (`RenderDk`), and `shaders/` toolchain | GPL-3.0 (port), BSD-3-Clause (SDK), MIT (translator) |
| [ReXGlue SDK](https://github.com/rexglue/rexglue-sdk) by Tom Clay, with portions from [Xenia](https://xenia.jp) (Ben Vanik and contributors) | Xbox 360 kernel, PPC recompiler runtime, and GPU command processor | BSD-3-Clause (`sdk/LICENSE`) |
| [XenosRecomp](https://github.com/hedge-dev/XenosRecomp) by hedge-dev and contributors | `shaders/XenosRecomp`: Xenos microcode to HLSL translator | MIT (`shaders/LICENSE.md`) |

The Horizon (Switch) layer and renderer patches in `wolfenstein/sdk-patches/` follow the SDK's BSD-3-Clause license,
and changes in `shaders/XenosRecomp` follow MIT. The rest of this repository is GPL-3.0 (`LICENSE`).

## Libraries

Libraries in `sdk/thirdparty` (populated for Switch builds by `sdk/tools/switch_setup.py`):

| Library | License |
|---|---|
| [FFmpeg](https://ffmpeg.org) (`libavcodec`, `libavutil`: WMA Pro/XMA, WMA v2, MP3, and WMV3 decoders) | LGPL-2.1-or-later (configured without GPL parts) |
| [libmspack](https://www.cabextract.org.uk/libmspack/) by Stuart Caie (LZX decompression) | LGPL-2.1 |
| [fmt](https://github.com/fmtlib/fmt), [spdlog](https://github.com/gabime/spdlog) | MIT |
| [xxHash](https://github.com/Cyan4973/xxHash) | BSD-2-Clause |
| [SIMDe](https://github.com/simd-everywhere/simde) | MIT |
| [toml++](https://github.com/marzer/tomlplusplus) | MIT |
| [Dear ImGui](https://github.com/ocornut/imgui) | MIT |
| [o1heap](https://github.com/pavel-kirienko/o1heap) | MIT |
| [inja](https://github.com/pantor/inja) | MIT |
| [utfcpp](https://github.com/nemtrif/utfcpp) | BSL-1.0 |
| [CLI11](https://github.com/CLIUtils/CLI11) | BSD-3-Clause |
| AES-128 by LuoPeng (`sdk/thirdparty/aes_128`) | MIT |
| [deko3d](https://github.com/devkitPro/deko3d) (devkitPro package) | zlib |
| [uam](https://github.com/devkitPro/uam), as vendored by [SwitchWakerHD](https://github.com/centollOS/SwitchWakerHD) (`runtime/third_party/uam`, plus patch 8 in `wolfenstein/sdk-patches/0029-uam-maxwell-cross-bb-barrier-stall.patch`) | zlib (uam), MIT (Mesa codegen) |
| [SPIRV-Cross](https://github.com/KhronosGroup/SPIRV-Cross) | Apache-2.0 |
| [libnx](https://github.com/switchbrew/libnx) and devkitA64 runtime (`newlib`, `libstdc++`) | ISC; newlib and GCC runtime licenses |

The shader library is built on PC using [DirectXShaderCompiler](https://github.com/microsoft/DirectXShaderCompiler) and
`spirv-val` from the Vulkan SDK; neither is part of this repository or the NRO.

### FFmpeg and libmspack (LGPL)

The SDK modifies a few files in its FFmpeg tree (FFT/MDCT templates, AArch64 Horizon config, WMV3 decoder config, codec
list, and CMake build) via `sdk/switch/overlay/`. Everything needed to rebuild and relink the NRO with a modified
version of either library is in this repository and the SDK (see [README.md](README.md)).

## Trademarks

Wolfenstein is a trademark of ZeniMax Media Inc. / id Software. Nintendo Switch is a trademark of Nintendo. Xbox 360 is
a trademark of Microsoft. This project is not affiliated with or endorsed by any of them.
