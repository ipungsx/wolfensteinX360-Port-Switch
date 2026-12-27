// wolfenstein - Wolfenstein (2009, Xbox 360) on the Nintendo Switch.
//
// From condemned-nx's cco_app.h (itself from ds2-nx and halo3-nx).
//
// Where the game is, next to the NRO (sdmc:/switch/wolfenstein/ on the console):
//   game/     the whole extracted disc: default.xex, wolfmp.xex, base/, base360/ (id Tech 4: .pk4, .mpk and
//             .spk packs, .bik videos)   (tools/stage_sd.py or extract-xiso makes it from your ISO)
//
// One disc, no title update: the recompiled code is the retail default.xex (sha256 100eb52bcefc4582...).

#pragma once

#include "wolf_menu.h"
#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/logging.h>
#include <rex/rex_app.h>
#include <rex/runtime.h>
#include <rex/system.h>
#include <rex/ui/overlay/achievement_notification.h>

#include <cstdlib>
#include <filesystem>
#include <memory>
#include <string>
#include <system_error>

#include "wolf_cpu.h"
#if WOLF_DEKO3D
#include "wolf_gpu.h"
#endif

#if defined(__SWITCH__)
#include <rex/ui/switch_apm.h>
#endif

// Handheld GPU clock through Horizon's own performance profiles (not an overclock), as ds2-nx and ds3-nx do.
REXCVAR_DEFINE_INT32(wolf_gpu_portatil_mhz, 0, "CCO",
                     "GPU in handheld mode through Horizon's performance profiles: 460 or 384 MHz; 0 = leave it "
                     "(307.2 MHz stock)")
    .range(0, 460);

REXCVAR_DEFINE_STRING(wolf_game_dir, "", "CCO", "Extracted disc folder. Empty: game/ next to the executable.");

class WolfApp : public rex::ReXApp {
 public:
  using rex::ReXApp::ReXApp;

  static std::unique_ptr<rex::ui::WindowedApp> Create(rex::ui::WindowedAppContext& ctx) {
    return std::unique_ptr<WolfApp>(new WolfApp(ctx, "wolf", PPCImageConfig));
  }

 protected:
#if WOLF_DEKO3D
  // No Xenos emulation plugin in the deko3d build: wolf_gpu.cpp answers the game's Direct3D and reads its ring.
  void OnPreSetup(rex::RuntimeConfig& config) override {
    if (!config.graphics) config.graphics = wolf::gpu::CreateGraphicsSystem();
  }
#endif

  // game_data_root is the folder with default.xex: game/ next to the NRO (or wolf_game_dir).
  void OnConfigurePaths(rex::PathConfig& paths) override {
    if (!paths.game_data_root.empty()) return;
    std::error_code ec;
    if (const std::string flag = REXCVAR_GET(wolf_game_dir); !flag.empty()) {
      paths.game_data_root = flag;
      return;
    }
    const auto folder = rex::filesystem::GetExecutableFolder();
    if (folder.empty()) return;
    for (const auto& candidate : {folder / "game", folder / "disc1", folder}) {
      if (std::filesystem::is_regular_file(candidate / "default.xex", ec)) {
        paths.game_data_root = candidate;
        return;
      }
    }
  }

  void OnPostInitLogging() override {
    wolf::cpu::InformarSistema();
    wolf::menu::CargarOpciones();  // the options menu's saved choices, over wolf.toml (before the cvars are final)
    wolf::menu::EscribirAutoexec(game_data_root());  // update/remove base360/autoexec.cfg before HostPathDevice scans game/
    DefaultFlag("input_vibracion", "true");
    DefaultFlag("input_vibracion_fuerza", "0.5");
    DefaultFlag("nfsmw_dk_compresion_profundidad", "false");
    DefaultFlag("nfsmw_dk_alto_escena", "720");
    DefaultFlag("nfsmw_nativo_leer_resueltas_texels", "0");
    DefaultFlag("nfsmw_dk_geometria_mb", "96");
    DefaultFlag("nfsmw_dk_geometria_confianza", "4");
    DefaultFlag("nfsmw_dk_envio_parcial", "128");
    DefaultFlag("nfsmw_nativo_huellas_muestreo", "16");
    DefaultFlag("nfsmw_nativo_huellas_kb_fotograma", "1024");
    DefaultFlag("nfsmw_dk_subida_mb", "16");
    DefaultFlag("nfsmw_nativo_texturas_mb_max", "288");
    DefaultFlag("nfsmw_dk_escala_resolucion", "75");
    DefaultFlag("wolf_oclusion_real", "false");
#if !WOLF_DEKO3D
    DefaultFlag("gpu_plugin", "xenos");
#endif
  }

  void OnLoadXexImage(std::string& xex_image) override {
    std::error_code ec;
    const auto root = game_data_root();
    // A few files only the whole disc has (Condemned's check looked for its LithTech archives here).
    for (const char* f : {"base360/assets.pk4", "base360/shaders.pk4", "base360/maps/game/global/global.spk"}) {
      if (!std::filesystem::exists(root / f, ec)) {
        Fail(std::string("wolfenstein: ") + f + " is missing from " + root.string() +
             " (extract the whole disc with tools/stage_sd.py or extract-xiso)");
      }
    }
    REXLOG_INFO("wolfenstein: disc at {}; loading {}", root.string(), xex_image);
  }

  void OnPreLaunchModule() override {
    wolf::cpu::Configurar();
    wolf::menu::Instalar();
#if defined(__SWITCH__)
    if (const int32_t mhz = REXCVAR_GET(wolf_gpu_portatil_mhz); mhz > 0) {
      RexSwitchApmPedirGpuMhz(mhz);
      RexSwitchApmAplicar();
    }
#endif
  }

  void OnPostLaunchModule(rex::system::XThread*) override {
    wolf::menu::ConfigurarLogros(&achievements(), user_data_root());
  }

  // No ImGui achievement toast: on the Switch it moves presentation to the UI thread (ds2-nx, ds3-nx).
  // Native deko3d achievement toast and viewer are handled in wolf_menu.cpp via FijarSuperposicion.
  std::unique_ptr<rex::ui::AchievementNotificationDialog> CreateAchievementNotificationDialog() override {
    return nullptr;
  }

 private:
  static void DefaultFlag(const char* name, const char* value) {
    if (!rex::cvar::GetFlagInfo(name) || rex::cvar::GetFlagSource(name) != rex::cvar::Source::kDefault) return;
    rex::cvar::SetFlagByName(name, value);
  }

  [[noreturn]] static void Fail(const std::string& msg) {
    REXLOG_ERROR("{}", msg);
    rex::ShowSimpleMessageBox(rex::SimpleMessageBoxType::Error, msg);
    rex::FlushLogging();
    std::_Exit(1);
  }
};
