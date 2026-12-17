// wolfenstein - the recompiled code's "interrupts off" regions and the first lines of the log.
// From ds2-nx's ds2_cpu.cpp, without its EA-engine hooks (Condemned is LithTech; its hooks will come from profiling).

#include "wolfenstein_pch.h"

#include <rex/cvar.h>
#include <rex/logging.h>

#include "wolf_cpu.h"

#if defined(__SWITCH__)
#include <switch.h>
#endif

REXCVAR_DECLARE(bool, switch_atajos_depuracion);  // the SDK's ZL + ZR shortcuts

REXCVAR_DEFINE_BOOL(wolf_msr_cerrojo_global, false, "CCO",
                    "mtmsrd regions of the recompiled code as one process-wide mutex, as the codegen makes them. "
                    "false = per-thread state (the atomics are already compare-and-swap)");

namespace wolf::cpu {

void Configurar() {
#if !WOLF_DEPURACION
  if (REXCVAR_GET(switch_atajos_depuracion)) {
    REXCVAR_SET(switch_atajos_depuracion, false);
    REXLOG_INFO("[cpu] switch_atajos_depuracion ignored: release build (FPS counter only)");
  }
#endif
  ppc_msr_cerrojo_global_() = REXCVAR_GET(wolf_msr_cerrojo_global);
  REXLOG_INFO("[cpu] mtmsrd regions: {}", ppc_msr_cerrojo_global_() ? "global mutex (codegen)" : "per thread");
}

void InformarSistema() {
#if defined(__SWITCH__)
  const u32 hos = hosversionGet();
  const bool aplicacion = appletGetAppletType() == AppletType_Application;
  REXLOG_INFO("wolfenstein-nx {} (commit {}), firmware {}.{}.{}{}, {}, {}", WOLF_VERSION, WOLF_COMMIT, HOSVER_MAJOR(hos),
              HOSVER_MINOR(hos), HOSVER_MICRO(hos), hosversionIsAtmosphere() ? " (Atmosphere)" : "",
              aplicacion ? "title takeover" : "APPLET MODE",
              appletGetOperationMode() == AppletOperationMode_Handheld ? "handheld" : "docked");
  if (!aplicacion) {
    REXLOG_WARN("wolfenstein-nx: started as an applet (from the album?): not enough memory. Start any game while "
                "holding R and open the Homebrew Menu from there");
  }
#else
  REXLOG_INFO("wolfenstein-nx {} (commit {})", WOLF_VERSION, WOLF_COMMIT);
#endif
}

}  // namespace wolf::cpu

// The PCH declares the check hook of patch_local_regs.py; that pass is off in this port for now.
extern "C" void wolf_regcheck_fail(const char*, const char*, int, const char*, const uint64_t*, const PPCContext*) {}

// Guard idEntity::Present (sub_827AA910) against dangling/base-class entities whose vtable slots +856/+864
// fall outside .text (e.g. 0x82ECDB20 during autosave/checkpoint transitions).
extern "C" void __imp__sub_827AA910(PPCContext& ctx, uint8_t* base);
extern "C" void sub_827AA910(PPCContext& ctx, uint8_t* base) {
  const uint32_t obj = ctx.r3.u32;
  if (obj != 0) {
    const uint32_t active = REX_LOAD_U32(obj + 880);
    if (active != 0) {
      const uint32_t vtable = REX_LOAD_U32(obj);
      if (vtable < 0x82000000u || vtable >= 0x83280000u) {
        static uint32_t logged = 0;
        if (++logged <= 8) {
          REXLOG_WARN("[cpu] sub_827AA910: skipping entity {:08X} with invalid vtable {:08X}", obj, vtable);
        }
        return;
      }
      const uint32_t fn216 = REX_LOAD_U32(vtable + 864);
      const uint32_t fn214 = REX_LOAD_U32(vtable + 856);
      if (fn216 < 0x82200000u || fn216 >= 0x82C72AF8u || fn214 < 0x82200000u || fn214 >= 0x82C72AF8u) {
        static uint32_t logged = 0;
        if (++logged <= 8) {
          REXLOG_WARN("[cpu] sub_827AA910: skipping entity {:08X} (vtable {:08X}, fn216={:08X}, fn214={:08X})",
                      obj, vtable, fn216, fn214);
        }
        return;
      }
    }
  }
  __imp__sub_827AA910(ctx, base);
}
