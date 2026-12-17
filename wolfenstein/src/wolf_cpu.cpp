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

// Guard idEntity::Present (sub_827AA910) at each indirect vtable dispatch (lr=0x827AA9D0/0x827AA9F0/0x827AAA04).
// The entity's vtable can become invalid between function entry and loc_827AA9B4 during checkpoint/autosave
// transitions (producing non-code targets like 0x82ECDB20 / 0x82ECECE4), so validate right before each call
// and cleanly unwind to loc_827AAA28 if invalid.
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
  if (!ctx.cr0.eq) goto loc_827AA9B4;
  ctx.r11.s64 = -2100822016;
  ctx.r5.u64 = REX_LOAD_U32(ctx.r31.u32 + 80);
  ctx.r10.s64 = -2112946176;
  ctx.r4.s64 = ctx.r10.s64 + 30856;
  ctx.r3.u64 = REX_LOAD_U32(ctx.r11.u32 + 16844);
  ctx.r11.u64 = REX_LOAD_U32(ctx.r3.u32 + 0);
  ctx.r11.u64 = REX_LOAD_U32(ctx.r11.u32 + 212);
  ctx.ctr.u64 = ctx.r11.u64;
  ctx.lr = 0x827AA9B4;
  REX_CALL_INDIRECT_FUNC(ctx.ctr.u32);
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
