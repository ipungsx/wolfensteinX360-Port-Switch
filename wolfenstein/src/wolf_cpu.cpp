// wolfenstein - the recompiled code's "interrupts off" regions and the first lines of the log.
// From ds2-nx's ds2_cpu.cpp, without its EA-engine hooks (Condemned is LithTech; its hooks will come from profiling).

#include "wolfenstein_pch.h"

#include <cmath>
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

// Guard idEntity::Present (sub_827AA910): if an entity's physics origin/axis becomes NaN/Inf on a frame,
// idCommonLocal::Error (vtable[53]) runs MapShutdown() which frees idPlayer (0x48D5A000) while idPlayer::Think
// is still on the stack, and without X360 C++ exception unwinding execution continues on the freed object.
// Sanitize any non-finite origin/axis back to the previous valid value and skip the fatal Error() call.
extern "C" void __savegprlr_29(PPCContext& ctx, uint8_t* base);
extern "C" void __restgprlr_29(PPCContext& ctx, uint8_t* base);
extern "C" void sub_82226168(PPCContext& ctx, uint8_t* base);
extern "C" void sub_82704060(PPCContext& ctx, uint8_t* base);

static inline bool WolfIsValidCodeAddr(uint32_t addr) {
  return addr >= 0x82200000u && addr < 0x82C72AF8u;
}
static inline bool WolfIsValidImageAddr(uint32_t addr) {
  return addr >= 0x82000000u && addr < 0x83280000u;
}

extern "C" void sub_827AA910(PPCContext& ctx, uint8_t* base) {
  REX_FUNC_PROLOGUE();
  PPCRegister temp{};
  uint32_t ea{};
  ctx.r12.u64 = ctx.lr;
  ctx.lr = 0x827AA918;
  __savegprlr_29(ctx, base);
  ea = -112 + ctx.r1.u32;
  REX_STORE_U32(ea, ctx.r1.u32);
  ctx.r1.u32 = ea;
  ctx.r11.u64 = REX_LOAD_U32(ctx.r3.u32 + 880);
  ctx.r31.u64 = ctx.r3.u64;
  ctx.cr6.compare<uint32_t>(ctx.r11.u32, 0, ctx.xer);
  if (ctx.cr6.eq) goto loc_827AAA28;

  // Save previous render origin before overwriting, in case the new physics origin is NaN/Inf.
  float prev_origin[3];
  for (int i = 0; i < 3; ++i) {
    PPCRegister p{};
    p.u32 = REX_LOAD_U32(ctx.r31.u32 + 884 + i * 4);
    prev_origin[i] = std::isfinite(p.f32) ? p.f32 : 0.0f;
  }

  ctx.r9.s64 = 3;
  ctx.r29.s64 = ctx.r3.s64 + 896;
  ctx.r11.s64 = ctx.r3.s64 + 444;
  ctx.r10.s64 = ctx.r29.s64 + -4;
  ctx.ctr.u64 = ctx.r9.u64;
loc_827AA940:
  ctx.fpscr.disableFlushMode();
  temp.u32 = REX_LOAD_U32(ctx.r11.u32 + 4);
  ctx.f0.f64 = double(temp.f32);
  temp.f32 = float(ctx.f0.f64);
  REX_STORE_U32(ctx.r10.u32 + 4, temp.u32);
  temp.u32 = REX_LOAD_U32(ctx.r11.u32 + 8);
  ctx.f0.f64 = double(temp.f32);
  temp.f32 = float(ctx.f0.f64);
  REX_STORE_U32(ctx.r10.u32 + 8, temp.u32);
  ea = 12 + ctx.r11.u32;
  temp.u32 = REX_LOAD_U32(ea);
  ctx.f0.f64 = double(temp.f32);
  ctx.r11.u32 = ea;
  ea = 12 + ctx.r10.u32;
  temp.f32 = float(ctx.f0.f64);
  REX_STORE_U32(ea, temp.u32);
  ctx.r10.u32 = ea;
  --ctx.ctr.u64;
  if (ctx.ctr.u32 != 0) goto loc_827AA940;

  // Sanitize 3x3 axis if any element is NaN/Inf.
  {
    bool bad_axis = false;
    for (int i = 0; i < 9; ++i) {
      PPCRegister a{};
      a.u32 = REX_LOAD_U32(ctx.r29.u32 + i * 4);
      if (!std::isfinite(a.f32)) {
        bad_axis = true;
        break;
      }
    }
    if (bad_axis) {
      static constexpr float kIdent[9] = {1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f};
      for (int i = 0; i < 9; ++i) {
        PPCRegister a{};
        a.f32 = kIdent[i];
        REX_STORE_U32(ctx.r29.u32 + i * 4, a.u32);
        REX_STORE_U32(ctx.r31.u32 + 448 + i * 4, a.u32);
      }
    }
  }

  ctx.r3.u64 = ctx.r29.u64;
  ctx.lr = 0x827AA964;
  sub_82226168(ctx, base);
  ctx.fpscr.disableFlushMode();
  temp.u32 = REX_LOAD_U32(ctx.r31.u32 + 484);
  ctx.f0.f64 = double(temp.f32);
  temp.f32 = float(ctx.f0.f64);
  REX_STORE_U32(ctx.r31.u32 + 884, temp.u32);
  ctx.r30.s64 = ctx.r31.s64 + 884;
  ctx.r3.u64 = ctx.r30.u64;
  temp.u32 = REX_LOAD_U32(ctx.r31.u32 + 488);
  ctx.f0.f64 = double(temp.f32);
  temp.f32 = float(ctx.f0.f64);
  REX_STORE_U32(ctx.r31.u32 + 888, temp.u32);
  temp.u32 = REX_LOAD_U32(ctx.r31.u32 + 492);
  ctx.f0.f64 = double(temp.f32);
  temp.f32 = float(ctx.f0.f64);
  REX_STORE_U32(ctx.r31.u32 + 892, temp.u32);
  ctx.lr = 0x827AA988;
  sub_82704060(ctx, base);
  ctx.r11.u64 = ctx.r3.u32 & 0xFF;
  ctx.cr0.compare<int32_t>(ctx.r11.s32, 0, ctx.xer);
  if (ctx.cr0.eq) {
    // Non-finite origin detected: restore previous valid origin on both entity and physics object
    // instead of calling idCommon::Error() (which calls MapShutdown() and frees idPlayer mid-Think).
    static uint32_t logged = 0;
    if (++logged <= 8) {
      REXLOG_WARN("[cpu] sub_827AA910: sanitized non-finite origin on entity {:08X} -> ({:.2f}, {:.2f}, {:.2f})",
                  ctx.r31.u32, prev_origin[0], prev_origin[1], prev_origin[2]);
    }
    for (int i = 0; i < 3; ++i) {
      PPCRegister p{};
      p.f32 = prev_origin[i];
      REX_STORE_U32(ctx.r31.u32 + 484 + i * 4, p.u32);
      REX_STORE_U32(ctx.r31.u32 + 884 + i * 4, p.u32);
    }
    // Reset idEntity::physics (offset 756) origin via vtable+140 (SetOrigin(&origin, -1))
    // and clear any NaN/Inf in velocity/localOrigin/pushVelocity right after GetOrigin(0) (vtable+152).
    const uint32_t phys = REX_LOAD_U32(ctx.r31.u32 + 756);
    if (phys != 0 && phys >= 0x40000000u && phys < 0x60000000u) {
      const uint32_t pvt = REX_LOAD_U32(phys);
      if (WolfIsValidImageAddr(pvt)) {
        const uint32_t fn_set_origin = REX_LOAD_U32(pvt + 140);
        if (WolfIsValidCodeAddr(fn_set_origin)) {
          ctx.r3.u64 = phys;
          ctx.r4.u64 = ctx.r31.u32 + 884;
          ctx.r5.s64 = -1;
          ctx.ctr.u64 = fn_set_origin;
          ctx.lr = 0x827AA9B4;
          REX_CALL_INDIRECT_FUNC(ctx.ctr.u32);
        }
        const uint32_t fn_get_origin = REX_LOAD_U32(pvt + 152);
        if (WolfIsValidCodeAddr(fn_get_origin)) {
          ctx.r3.u64 = phys;
          ctx.r4.s64 = 0;
          ctx.ctr.u64 = fn_get_origin;
          ctx.lr = 0x827AA9B4;
          REX_CALL_INDIRECT_FUNC(ctx.ctr.u32);
          const uint32_t orig_ptr = ctx.r3.u32;
          if (orig_ptr >= 0x40000000u && orig_ptr < 0x60000000u) {
            for (int off = 12; off < 48; off += 4) {
              PPCRegister v{};
              v.u32 = REX_LOAD_U32(orig_ptr + off);
              if (!std::isfinite(v.f32)) {
                REX_STORE_U32(orig_ptr + off, 0u);
              }
            }
          }
        }
      }
    }
    // Restore r30 (&renderEntity.origin) and r29 (&renderEntity.axis) in case indirect calls clobbered volatile regs.
    ctx.r30.s64 = ctx.r31.s64 + 884;
    ctx.r29.s64 = ctx.r31.s64 + 896;
  }
loc_827AA9B4:
  {
    const uint32_t vt = REX_LOAD_U32(ctx.r31.u32 + 0);
    if (!WolfIsValidImageAddr(vt)) {
      static uint32_t logged = 0;
      if (++logged <= 8) {
        REXLOG_WARN("[cpu] sub_827AA910: skipping entity {:08X} (invalid vtable {:08X})", ctx.r31.u32, vt);
      }
      goto loc_827AAA28;
    }
    const uint32_t fn216 = REX_LOAD_U32(vt + 864);
    const uint32_t fn214 = REX_LOAD_U32(vt + 856);
    if (!WolfIsValidCodeAddr(fn216) || !WolfIsValidCodeAddr(fn214)) {
      static uint32_t logged = 0;
      if (++logged <= 8) {
        REXLOG_WARN("[cpu] sub_827AA910: skipping entity {:08X} (vtable {:08X}, fn216={:08X}, fn214={:08X})",
                    ctx.r31.u32, vt, fn216, fn214);
      }
      goto loc_827AAA28;
    }
    ctx.r11.u64 = fn216;
  }
  ctx.r5.u64 = ctx.r29.u64;
  ctx.r4.u64 = ctx.r30.u64;
  ctx.r3.u64 = ctx.r31.u64;
  ctx.ctr.u64 = ctx.r11.u64;
  ctx.lr = 0x827AA9D0;
  REX_CALL_INDIRECT_FUNC(ctx.ctr.u32);
  ctx.r11.u64 = REX_LOAD_U32(ctx.r31.u32 + 788);
  ctx.r3.u64 = ctx.r31.u64;
  ctx.r11.s64 = ctx.r11.s64 + 752;
  REX_STORE_U32(ctx.r31.u32 + 968, ctx.r11.u32);
  {
    const uint32_t vt = REX_LOAD_U32(ctx.r31.u32 + 0);
    if (!WolfIsValidImageAddr(vt)) goto loc_827AAA28;
    const uint32_t fn214 = REX_LOAD_U32(vt + 856);
    if (!WolfIsValidCodeAddr(fn214)) goto loc_827AAA28;
    ctx.r11.u64 = fn214;
  }
  ctx.ctr.u64 = ctx.r11.u64;
  ctx.lr = 0x827AA9F0;
  REX_CALL_INDIRECT_FUNC(ctx.ctr.u32);
  if (ctx.r3.u32 == 0) goto loc_827AAA28;
  {
    const uint32_t vt = REX_LOAD_U32(ctx.r3.u32 + 0);
    if (!WolfIsValidImageAddr(vt)) goto loc_827AAA28;
    const uint32_t fn11 = REX_LOAD_U32(vt + 44);
    if (!WolfIsValidCodeAddr(fn11)) goto loc_827AAA28;
    ctx.r11.u64 = fn11;
  }
  ctx.r4.s64 = 0;
  ctx.ctr.u64 = ctx.r11.u64;
  ctx.lr = 0x827AAA04;
  REX_CALL_INDIRECT_FUNC(ctx.ctr.u32);
  ctx.r11.s64 = -2100822016;
  ctx.r4.s64 = ctx.r3.s64 + 16;
  ctx.r6.s64 = ctx.r31.s64 + 1044;
  ctx.r5.s64 = ctx.r31.s64 + 876;
  ctx.r3.u64 = REX_LOAD_U32(ctx.r11.u32 + 10768);
  ctx.r11.u64 = REX_LOAD_U32(ctx.r3.u32 + 0);
  ctx.r11.u64 = REX_LOAD_U32(ctx.r11.u32 + 660);
  ctx.ctr.u64 = ctx.r11.u64;
  ctx.lr = 0x827AAA28;
  REX_CALL_INDIRECT_FUNC(ctx.ctr.u32);
loc_827AAA28:
  ctx.r1.s64 = ctx.r1.s64 + 112;
  __restgprlr_29(ctx, base);
  return;
}
