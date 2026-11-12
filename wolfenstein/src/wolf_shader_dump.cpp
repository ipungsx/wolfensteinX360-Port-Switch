// wolfenstein - collects the game's shaders as it creates them, for the shader library.
//
// Why: the deko3d renderer draws with shaders translated ahead of time (XenosRecomp -> HLSL -> SPIR-V), found
// by a fingerprint of each shader's container. Wolfenstein keeps its shaders packed (base360/shaders.pk4, the
// level packs), not as raw containers on the disc. Every shader, however, goes through the XDK's
// D3DDevice_CreateVertexShader / D3DDevice_CreatePixelShader with its container already decompressed in
// guest memory (r3 = pFunction). Wrapping those two functions catches every shader the game really uses,
// whatever its archive format, and the container is exactly what XenosRecomp reads.
//
// Each new container is written once to <NRO folder>/shaders_dump/{vs,ps}_<xxh3>.bin (XXH3_64bits of the
// whole container, the key XenosRecomp itself uses). Copy that folder back to the PC to build the library.
// Off by default now that the set is collected (writing ~1,300 files to the SD card froze the first load for
// ~40 s); turn it on with --wolf_shader_dump=true to collect shaders again. Containers the library does not have
// are always written: copy them into the dump on the PC and rebuild the library.
//
// The same two hooks feed the shader library (wolf_shaders.h): before the call, which library entry the container
// is; after it, where the new object keeps its microcode, so the ring can tell which shader an IM_LOAD is.
//
// Container layout (XenosRecomp's ShaderContainer, big-endian): flags (0x102A11xx), virtualSize,
// physicalSize, ...; the container is virtualSize + physicalSize bytes.

#include "wolfenstein_pch.h"

#include "wolf_shaders.h"

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/logging.h>
#include <rex/system/kernel_state.h>

#include <xxhash.h>

#include <atomic>
#include <cstdio>
#include <filesystem>
#include <mutex>
#include <string>
#include <unordered_set>

REXCVAR_DEFINE_BOOL(wolf_shader_dump, false, "DS2",
                    "Write every shader container the game creates to shaders_dump/ next to the executable.");

namespace {

std::mutex g_mutex;
std::unordered_set<uint64_t> g_seen;
std::filesystem::path g_dir;
std::atomic<uint32_t> g_written{0};
std::atomic<uint32_t> g_rejected{0};

// `missing`: the library has no entry for it, or there is no library at all. Those are always written: without
// wolf_shaders.dslib next to the NRO the first start dumps the game's whole set (it creates every shader at startup),
// which is how a player makes the library from their own copy (INSTALL.md). The rest only with wolf_shader_dump.
void Dump(uint8_t* base, uint32_t address, const char* stage, bool missing) {
  if (!address || !(missing || REXCVAR_GET(wolf_shader_dump))) return;
  const uint32_t flags = REX_LOAD_U32(address);
  const uint32_t virtual_size = REX_LOAD_U32(address + 4);
  const uint32_t physical_size = REX_LOAD_U32(address + 8);
  const uint64_t size = uint64_t(virtual_size) + physical_size;
  if ((flags & 0xFFFF0000u) != 0x102A0000u || size < 36 || size > (4u << 20)) {
    if (g_rejected.fetch_add(1) < 8) {
      REXLOG_WARN("[shaders] {} at {:08X}: not a shader container (flags {:08X}, size {})", stage, address,
                  flags, size);
    }
    return;
  }
  const uint8_t* data = REX_RAW_ADDR(address);
  const uint64_t hash = XXH3_64bits(data, size);

  std::lock_guard<std::mutex> lock(g_mutex);
  if (!g_seen.insert(hash).second) return;
  if (g_dir.empty()) {
    g_dir = rex::filesystem::GetExecutableFolder() / "shaders_dump";
    std::error_code ec;
    std::filesystem::create_directories(g_dir, ec);
  }
  char name[64];
  std::snprintf(name, sizeof(name), "%s_%016llx.bin", stage, static_cast<unsigned long long>(hash));
  const auto path = g_dir / name;
  std::error_code ec;
  if (std::filesystem::exists(path, ec)) return;  // from an earlier run
  if (FILE* f = std::fopen(path.string().c_str(), "wb")) {
    std::fwrite(data, 1, size_t(size), f);
    std::fclose(f);
    const uint32_t n = g_written.fetch_add(1) + 1;
    if (missing && wolf::shaders::Global().cargada()) {
      REXLOG_WARN("[shaders] {} not in the library: written to shaders_dump/{} ({} bytes)", stage, name, size);
    } else if (n <= 4 || n % 100 == 0) {
      REXLOG_INFO("[shaders] {} new containers written (last: {} {} bytes, flags {:08X})", n, name, size, flags);
    }
  }
}

// The library entry of the container at `address` (r3 before the call), or nullptr.
const rex::x360::EntradaShader* Entrada(uint8_t* base, uint32_t address) {
  auto& biblioteca = wolf::shaders::Global();
  if (!address || !biblioteca.cargada()) return nullptr;
  const uint32_t flags = REX_LOAD_U32(address);
  const uint64_t size = uint64_t(REX_LOAD_U32(address + 4)) + REX_LOAD_U32(address + 8);
  if ((flags & 0xFFFF0000u) != 0x102A0000u || size < 36 || size > (4u << 20)) return nullptr;
  return biblioteca.PorContenedor({REX_RAW_ADDR(address), size_t(size)});
}

// After the call r3 is the new object.
void Registrar(PPCContext& ctx, uint32_t container, const rex::x360::EntradaShader* entrada) {
  auto& biblioteca = wolf::shaders::Global();
  if (container && biblioteca.cargada()) {
    biblioteca.RegistrarObjeto(rex::system::kernel_memory(), ctx.r3.u32, entrada);
  }
}

}  // namespace

// Wolfenstein's default.xex (sha256 100eb52b...) links a later XDK than Condemned's, so the two functions are
// elsewhere and look a little different (Condemned's were 0x826D2780 and 0x826D25F0, which are not functions in
// this XEX at all). Both are siblings at 0x824D3xxx, near the rest of D3D, and share one shape: an optional
// callback (a global at 0x82EC59A8 / 0x82EC59AC), then flags, virtualSize and physicalSize read from r3, the
// object allocated with lis r4,0x2480 and the virtual part copied after its header, the physical part allocated
// with lis r4,0xB580 and copied from container + virtualSize, then an init call that writes the resource type.

// D3DDevice_CreateVertexShader: 872-byte header cleared (memset), resource type 6 (D3DRTYPE_VERTEXSHADER) written
// by sub_824D3398, which keeps the physical part at offset 32. Returns the object in r3.
REX_EXTERN(__imp__sub_824D3490);
REX_EXTERN(sub_824D3490) {
  const uint32_t container = ctx.r3.u32;
  const rex::x360::EntradaShader* entrada = Entrada(base, container);
  Dump(base, container, "vs", !entrada);
  __imp__sub_824D3490(ctx, base);
  Registrar(ctx, container, entrada);
}

// D3DDevice_CreatePixelShader: 40-byte header cleared, resource type 7 (D3DRTYPE_PIXELSHADER) written by the leaf
// sub_824D19C0, which keeps the physical part at offset 24 and leaves r3 = the object.
REX_EXTERN(__imp__sub_824D32A8);
REX_EXTERN(sub_824D32A8) {
  const uint32_t container = ctx.r3.u32;
  const rex::x360::EntradaShader* entrada = Entrada(base, container);
  Dump(base, container, "ps", !entrada);
  __imp__sub_824D32A8(ctx, base);
  Registrar(ctx, container, entrada);
}
