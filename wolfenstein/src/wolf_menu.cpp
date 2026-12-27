// wolfenstein - the port's graphics options menu (modelled on ds2-nx's ds2_menu.cpp).
//
// ZL + ZR + Minus opens it over the game; the deko3d presenter paints it (sdk-patches/0012 and 0024: no ImGui, which
// would move presentation to the UI thread) and while it is open the game sees the controller idle. Up / Down choose
// the row, Left / Right change it (felt at once where the renderer can), A saves to wolf_opciones.toml next to the NRO,
// B closes. The GPU clock and the texture filtering are read when the game starts, so they apply at the next start.

#include "wolf_menu.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/input/filtro_mando.h>
#include <rex/logging.h>
#include <rex/system/achievement_manager.h>
#include <rex/ui/superposicion.h>

#if defined(__SWITCH__)
#include <switch.h>
#endif

REXCVAR_DEFINE_BOOL(wolf_single_tile, false, "CCO",
                    "Disabled: Wolfenstein relies on standard 2-tile EDRAM layout");
REXCVAR_DEFINE_INT32(wolf_fsr_modo, 1, "CCO",
                     "Output upscaler: 0=off, 1=CAS soft, 2=CAS sharp, 3=FSR 1 soft, 4=FSR 1 sharp (options menu)")
    .range(0, 4);
REXCVAR_DEFINE_BOOL(wolf_fxaa, false, "CCO", "FXAA in the output pass (options menu)");
REXCVAR_DEFINE_INT32(wolf_distancia_vision, 3, "CCO",
                     "View distance / LOD preset via base360/autoexec.cfg: 0=very near, 1=near, 2=medium, 3=high")
    .range(0, 3);
REXCVAR_DEFINE_INT32(wolf_calidad_sombras, 1, "CCO",
                     "Shadow quality preset: 0=low, 1=medium, 2=high (options menu)")
    .range(0, 2);
REXCVAR_DEFINE_INT32(wolf_luces_dinamicas, 2, "CCO",
                     "Dynamic lights: 0=off, 1=reduced (skip small distant lights), 2=on (options menu)")
    .range(0, 2);
REXCVAR_DEFINE_INT32(wolf_particulas, 2, "CCO",
                     "Particles / additive FX: 0=off, 1=low, 2=on (options menu)")
    .range(0, 2);
REXCVAR_DEFINE_BOOL(wolf_bloom, true, "CCO", "Bloom blur passes (options menu). false = skipped, less GPU");
REXCVAR_DEFINE_BOOL(wolf_grano_pelicula, true, "CCO", "The film grain of the composite pass (options menu)");
REXCVAR_DEFINE_BOOL(wolf_luz_volumetrica, true, "CCO",
                    "The volumetric light shafts (options menu). false = not drawn, a little less GPU");
REXCVAR_DEFINE_INT32(wolf_brillo, 0, "CCO", "Brightness in the output pass, -5 to +5 (options menu)").range(-5, 5);
REXCVAR_DEFINE_INT32(wolf_gamma, 100, "CCO", "Gamma in the output pass in hundredths, 80 to 120 (options menu)")
    .range(80, 120);

REXCVAR_DECLARE(int32_t, wolf_gpu_portatil_mhz);         // wolf_app.h
REXCVAR_DECLARE(bool, wolf_native_single_tile);          // wolf_cpu.cpp
REXCVAR_DECLARE(bool, wolf_oclusion_real);               // wolf_gpu.cpp
REXCVAR_DECLARE(int32_t, nfsmw_dk_escala_resolucion);    // sdk/src/x360/deko/destinos.cpp
REXCVAR_DECLARE(int32_t, nfsmw_nativo_anisotropico);     // sdk/src/x360/deko/texturas.cpp
REXCVAR_DECLARE(bool, nfsmw_sombras_sin_vegetacion);     // sdk/src/x360/deko/destinos.cpp
REXCVAR_DECLARE(bool, nfsmw_nativo_ps_solo_alfa);        // sdk/src/x360/deko/destinos.cpp
REXCVAR_DECLARE(bool, nfsmw_nativo_pcf_barato);          // sdk/src/x360/deko/dibujos.cpp
REXCVAR_DECLARE(bool, nfsmw_nativo_z_temprana);          // sdk/src/x360/deko/dibujos.cpp
REXCVAR_DECLARE(double, input_vibracion_fuerza);         // sdk/src/input/switch/switch_input_driver.cpp
REXCVAR_DECLARE(bool, switch_contador_fps);              // sdk/src/input/switch/switch_input_driver.cpp

namespace wolf::menu {
namespace {

#if defined(__SWITCH__)
constexpr uint64_t kCombinacion = HidNpadButton_ZL | HidNpadButton_ZR | HidNpadButton_Minus;
constexpr uint64_t kArriba = HidNpadButton_Up | HidNpadButton_StickLUp;
constexpr uint64_t kAbajo = HidNpadButton_Down | HidNpadButton_StickLDown;
constexpr uint64_t kIzquierda = HidNpadButton_Left | HidNpadButton_StickLLeft;
constexpr uint64_t kDerecha = HidNpadButton_Right | HidNpadButton_StickLRight;
constexpr uint64_t kAceptar = HidNpadButton_A;
constexpr uint64_t kCerrar = HidNpadButton_B;
#else
constexpr uint64_t kCombinacion = 0, kArriba = 0, kAbajo = 0, kIzquierda = 0, kDerecha = 0, kAceptar = 0,
                   kCerrar = 0;
#endif

// One row: its values as shown and as saved, which one is current, and how to apply one.
struct Fila {
  const char* nombre;
  const char* cvar;  // saved as "cvar = valor"
  std::vector<std::string> textos;
  std::vector<std::string> valores;
  std::function<size_t()> actual;
  std::function<void(size_t)> aplicar;
  bool al_reiniciar;  // applies at the next start
  // A choice that applies at the next start: shown and saved, the running value left alone (some of these cvars
  // cannot change after start).
  long pendiente = -1;
  size_t Indice() const { return pendiente >= 0 ? size_t(pendiente) : actual(); }
};

size_t Cercano(const std::vector<double>& opciones, double v) {
  size_t mejor = 0;
  for (size_t i = 1; i < opciones.size(); ++i)
    if (std::fabs(opciones[i] - v) < std::fabs(opciones[mejor] - v)) mejor = i;
  return mejor;
}

void AplicarCalidadSombras(int32_t v) {
  REXCVAR_SET(wolf_calidad_sombras, v);
  REXCVAR_SET(nfsmw_sombras_sin_vegetacion, false);
  REXCVAR_SET(nfsmw_nativo_ps_solo_alfa, false);
  REXCVAR_SET(nfsmw_nativo_pcf_barato, v < 2);
}

std::vector<Fila>& Filas() {
  static std::vector<Fila> filas = [] {
    std::vector<Fila> f;
    f.push_back({"RESOLUTION", "nfsmw_dk_escala_resolucion",
                 {"360P (640x360)", "396P (704x396)", "432P (768x432)", "468P (832x468)", "504P (896x504)",
                  "540P (960x540)", "612P (1088x612)", "720P (1280x720)"},
                 {"50", "55", "60", "65", "70", "75", "85", "100"},
                 [] { return Cercano({50, 55, 60, 65, 70, 75, 85, 100}, REXCVAR_GET(nfsmw_dk_escala_resolucion)); },
                 [](size_t i) {
                   rex::cvar::SetFlagByName("nfsmw_dk_escala_resolucion",
                                            std::array{"50", "55", "60", "65", "70", "75", "85", "100"}[i]);
                 },
                 true});
    f.push_back({"UPSCALER", "wolf_fsr_modo", {"OFF", "CAS SOFT", "CAS SHARP", "FSR 1 SOFT", "FSR 1 SHARP"},
                 {"0", "1", "2", "3", "4"},
                 [] { return size_t(std::clamp(REXCVAR_GET(wolf_fsr_modo), 0, 4)); },
                 [](size_t i) { REXCVAR_SET(wolf_fsr_modo, int32_t(i)); }, false});
    f.push_back({"OCCLUSION CULLING", "wolf_oclusion_real", {"OFF", "ON"}, {"false", "true"},
                 [] { return size_t(REXCVAR_GET(wolf_oclusion_real)); },
                 [](size_t i) { REXCVAR_SET(wolf_oclusion_real, i == 1); }, false});
    f.push_back({"SINGLE-TILE MODE", "wolf_native_single_tile", {"OFF", "ON"}, {"false", "true"},
                 [] { return size_t(REXCVAR_GET(wolf_native_single_tile)); },
                 [](size_t i) { REXCVAR_SET(wolf_native_single_tile, i == 1); }, true});
    // The handheld GPU clock through Horizon's own profiles (not an overclock). Docked is always 768 MHz.
    f.push_back({"GPU (HANDHELD)", "wolf_gpu_portatil_mhz", {"307 MHZ (STOCK)", "384 MHZ", "460 MHZ"},
                 {"0", "384", "460"},
                 [] { return Cercano({0, 384, 460}, REXCVAR_GET(wolf_gpu_portatil_mhz)); },
                 [](size_t i) {
                   static constexpr int32_t kMhz[] = {0, 384, 460};
                   REXCVAR_SET(wolf_gpu_portatil_mhz, kMhz[i]);
                 },
                 true});
    f.push_back({"VIEW DISTANCE", "wolf_distancia_vision", {"VERY NEAR", "NEAR", "MEDIUM", "HIGH"},
                 {"0", "1", "2", "3"},
                 [] { return size_t(std::clamp(REXCVAR_GET(wolf_distancia_vision), 0, 3)); },
                 [](size_t i) { REXCVAR_SET(wolf_distancia_vision, int32_t(i)); }, true});
    f.push_back({"DYNAMIC LIGHTS", "wolf_luces_dinamicas", {"OFF", "REDUCED", "ON"}, {"0", "1", "2"},
                 [] { return size_t(std::clamp(REXCVAR_GET(wolf_luces_dinamicas), 0, 2)); },
                 [](size_t i) { REXCVAR_SET(wolf_luces_dinamicas, int32_t(i)); }, false});
    f.push_back({"SHADOW QUALITY", "wolf_calidad_sombras", {"LOW", "MEDIUM", "HIGH"}, {"0", "1", "2"},
                 [] { return size_t(std::clamp(REXCVAR_GET(wolf_calidad_sombras), 0, 2)); },
                 [](size_t i) { AplicarCalidadSombras(int32_t(i)); }, false});
    f.push_back({"PARTICLES / FX", "wolf_particulas", {"OFF", "LOW", "ON"}, {"0", "1", "2"},
                 [] { return size_t(std::clamp(REXCVAR_GET(wolf_particulas), 0, 2)); },
                 [](size_t i) { REXCVAR_SET(wolf_particulas, int32_t(i)); }, false});
    f.push_back({"BLOOM", "wolf_bloom", {"OFF", "ON"}, {"false", "true"},
                 [] { return size_t(REXCVAR_GET(wolf_bloom)); },
                 [](size_t i) { REXCVAR_SET(wolf_bloom, i == 1); }, false});
    f.push_back({"VOLUMETRIC LIGHT", "wolf_luz_volumetrica", {"OFF", "ON"}, {"false", "true"},
                 [] { return size_t(REXCVAR_GET(wolf_luz_volumetrica)); },
                 [](size_t i) { REXCVAR_SET(wolf_luz_volumetrica, i == 1); }, false});
    f.push_back({"FILM GRAIN", "wolf_grano_pelicula", {"OFF", "ON"}, {"false", "true"},
                 [] { return size_t(REXCVAR_GET(wolf_grano_pelicula)); },
                 [](size_t i) { REXCVAR_SET(wolf_grano_pelicula, i == 1); }, false});
    f.push_back({"ANTI-ALIASING", "wolf_fxaa", {"OFF", "FXAA"}, {"false", "true"},
                 [] { return size_t(REXCVAR_GET(wolf_fxaa)); }, [](size_t i) { REXCVAR_SET(wolf_fxaa, i == 1); }, false});
    f.push_back({"TEXTURE FILTERING", "nfsmw_nativo_anisotropico", {"TRILINEAR", "2x", "4x", "8x", "16x"},
                 {"0", "2", "4", "8", "16"},
                 [] { return Cercano({0, 2, 4, 8, 16}, REXCVAR_GET(nfsmw_nativo_anisotropico)); },
                 [](size_t i) {
                   rex::cvar::SetFlagByName("nfsmw_nativo_anisotropico", std::array{"0", "2", "4", "8", "16"}[i]);
                 },
                 true});
    f.push_back({"EARLY-Z OPT", "nfsmw_nativo_z_temprana", {"OFF", "ON"}, {"false", "true"},
                 [] { return size_t(REXCVAR_GET(nfsmw_nativo_z_temprana)); },
                 [](size_t i) { REXCVAR_SET(nfsmw_nativo_z_temprana, i == 1); }, false});
    {
      Fila b{"BRIGHTNESS", "wolf_brillo", {}, {}, [] { return size_t(REXCVAR_GET(wolf_brillo) + 5); },
             [](size_t i) { REXCVAR_SET(wolf_brillo, int32_t(i) - 5); }, false};
      for (int v = -5; v <= 5; ++v) {
        b.textos.push_back(v > 0 ? "+" + std::to_string(v) : std::to_string(v));
        b.valores.push_back(std::to_string(v));
      }
      f.push_back(std::move(b));
    }
    {
      Fila g{"GAMMA", "wolf_gamma", {}, {}, [] { return size_t((REXCVAR_GET(wolf_gamma) - 80) / 5); },
             [](size_t i) { REXCVAR_SET(wolf_gamma, int32_t(80 + i * 5)); }, false};
      for (int v = 80; v <= 120; v += 5) {
        char t[8];
        std::snprintf(t, sizeof(t), "%d.%02d", v / 100, v % 100);
        g.textos.push_back(t);
        g.valores.push_back(std::to_string(v));
      }
      f.push_back(std::move(g));
    }
    f.push_back({"VIBRATION", "input_vibracion_fuerza", {"OFF", "25%", "50%", "75%", "100%"},
                 {"0.0", "0.25", "0.5", "0.75", "1.0"},
                 [] { return Cercano({0, 0.25, 0.5, 0.75, 1.0}, REXCVAR_GET(input_vibracion_fuerza)); },
                 [](size_t i) {
                   static constexpr double kFuerza[] = {0.0, 0.25, 0.5, 0.75, 1.0};
                   REXCVAR_SET(input_vibracion_fuerza, kFuerza[i]);
                 },
                 false});
    f.push_back({"FPS COUNTER", "switch_contador_fps", {"OFF", "ON"}, {"false", "true"},
                 [] { return size_t(REXCVAR_GET(switch_contador_fps)); },
                 [](size_t i) { REXCVAR_SET(switch_contador_fps, i == 1); }, false});
    return f;
  }();
  return filas;
}

struct Estado {
  std::mutex candado;
  bool abierto = false;
  bool vista_logros = false;
  size_t fila = 0;
  size_t logro_sel = 0;
  std::string aviso;
  std::array<uint64_t, 8> antes{};
  rex::system::AchievementManager* logros = nullptr;
  std::filesystem::path game_root;
  bool toast_activo = false;
  std::chrono::steady_clock::time_point toast_fin{};
};
Estado& ElEstado() {
  static Estado e;
  return e;
}

std::filesystem::path Fichero() { return rex::filesystem::GetExecutableFolder() / "wolf_opciones.toml"; }

std::string Relleno(std::string s, size_t ancho) {
  if (s.size() < ancho) s.append(ancho - s.size(), ' ');
  return s;
}

// FijarSuperposicion supports upper-case ASCII, digits, space and . : / ( ) - + > < % = ! , x (max 54 chars).
std::string TextoOverlay(const std::string& in, size_t max_len = 52) {
  std::string out;
  out.reserve(std::min(in.size(), max_len));
  for (unsigned char ch : in) {
    if (out.size() >= max_len) break;
    if (ch >= 'a' && ch <= 'z') {
      out.push_back(char(ch - 'a' + 'A'));
    } else if ((ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == ' ' || ch == '.' || ch == ':' ||
               ch == '/' || ch == '(' || ch == ')' || ch == '-' || ch == '+' || ch == '>' || ch == '<' ||
               ch == '%' || ch == '=' || ch == '!' || ch == ',') {
      out.push_back(char(ch));
    } else if (ch == '[' || ch == '{') {
      out.push_back('(');
    } else if (ch == ']' || ch == '}') {
      out.push_back(')');
    } else if (ch == '\'' || ch == '"') {
      continue;
    } else {
      out.push_back(' ');
    }
  }
  return out;
}

std::string EscaparToml(const std::string& s) {
  std::string out;
  out.reserve(s.size() + 8);
  for (char c : s) {
    if (c == '\\') out += "\\\\";
    else if (c == '"') out += "\\\"";
    else if (c == '\n') out += "\\n";
    else if (c == '\r') continue;
    else out.push_back(c);
  }
  return out;
}

void PintarLogros(const Estado& e) {
  std::vector<std::string> lineas;
  if (!e.logros) {
    lineas.push_back("\x02" "WOLFENSTEIN - ACHIEVEMENTS");
    lineas.push_back("");
    lineas.push_back(" ACHIEVEMENTS NOT LOADED YET");
    lineas.push_back("");
    lineas.push_back("\x03" " B: BACK");
    rex::ui::FijarSuperposicion(std::move(lineas));
    return;
  }
  const auto lista = e.logros->ListAchievements();
  size_t desbloqueados = 0;
  uint32_t g_ganado = 0, g_total = 0;
  for (const auto& a : lista) {
    g_total += a.gamerscore;
    if (e.logros->IsUnlocked(a.id)) {
      ++desbloqueados;
      g_ganado += a.gamerscore;
    }
  }
  char cabecera[64];
  std::snprintf(cabecera, sizeof(cabecera), "ACHIEVEMENTS  %zu/%zu  (%u/%uG)",
                desbloqueados, lista.size(), g_ganado, g_total);
  lineas.push_back(std::string("\x02") + cabecera);
  lineas.push_back("");
  if (lista.empty()) {
    lineas.push_back(" NO ACHIEVEMENTS FOUND (ADD achievements/names.toml)");
  } else {
    constexpr size_t kVisibles = 10;
    const size_t sel = std::min(e.logro_sel, lista.size() - 1);
    size_t inicio = sel >= kVisibles / 2 ? sel - kVisibles / 2 : 0;
    if (inicio + kVisibles > lista.size()) {
      inicio = lista.size() > kVisibles ? lista.size() - kVisibles : 0;
    }
    const size_t fin = std::min(lista.size(), inicio + kVisibles);
    for (size_t i = inicio; i < fin; ++i) {
      const auto& a = lista[i];
      const bool ok = e.logros->IsUnlocked(a.id);
      char gs[12];
      std::snprintf(gs, sizeof(gs), "%3uG", a.gamerscore);
      const std::string nombre = TextoOverlay(a.label.empty() ? ("ACHIEVEMENT " + std::to_string(a.id)) : a.label, 38);
      std::string linea = std::string(i == sel ? "\x01" : "") + (ok ? " (+) " : " ( ) ") + Relleno(nombre, 39) + gs;
      lineas.push_back(std::move(linea));
    }
    lineas.push_back("");
    const auto& actual = lista[sel];
    const bool ok = e.logros->IsUnlocked(actual.id);
    const std::string& desc = ok ? actual.description
                                 : (!actual.unachieved_description.empty() ? actual.unachieved_description : actual.description);
    if (!desc.empty()) {
      lineas.push_back("\x03 " + TextoOverlay(desc, 51));
    }
  }
  lineas.push_back("\x03" " UP/DOWN: SCROLL  B: BACK");
  rex::ui::FijarSuperposicion(std::move(lineas));
}

void EscribirAutoexecInterno(const std::filesystem::path& game_root, int32_t distancia) {
  if (game_root.empty()) return;
  const auto cfg = game_root / "base360" / "autoexec.cfg";
  std::error_code ec;
  if (distancia >= 3) {
    if (std::filesystem::exists(cfg, ec)) {
      bool ours = false;
      {
        std::ifstream in(cfg);
        std::string first;
        if (!std::getline(in, first) || first.empty() || first.rfind("// wolfenstein-nx", 0) == 0) {
          ours = true;
        }
      }  // Close handle before remove(): Horizon OS fsFsDeleteFile fails with TargetLocked while open.
      if (ours) {
        std::filesystem::remove(cfg, ec);
        if (std::filesystem::exists(cfg, ec)) {
          std::remove(cfg.string().c_str());
        }
        if (std::filesystem::exists(cfg, ec)) {
          std::ofstream trunc_out(cfg, std::ios::binary | std::ios::trunc);
          REXLOG_WARN("wolf: could not remove {} ({}); truncated to empty", cfg.string(), ec.message());
        } else {
          REXLOG_INFO("wolf: removed {}", cfg.string());
        }
      }
    }
    return;
  }
  std::ofstream out(cfg, std::ios::binary | std::ios::trunc);
  if (!out) return;
  out << "// wolfenstein-nx auto-generated view distance / LOD settings\n";
  if (distancia == 0) {
    out << "set r_lodBias \"3\"\n";
    out << "set g_lodDistScale \"0.45\"\n";
  } else if (distancia == 1) {
    out << "set r_lodBias \"2\"\n";
    out << "set g_lodDistScale \"0.6\"\n";
  } else {
    out << "set r_lodBias \"1\"\n";
    out << "set g_lodDistScale \"0.8\"\n";
  }
}

void Pintar(const Estado& e) {
  if (e.vista_logros) {
    PintarLogros(e);
    return;
  }
  const auto& filas = Filas();
  const size_t total = filas.size() + 1;  // +1 for ACHIEVEMENTS row
  constexpr size_t kVisibles = 10;
  size_t inicio = e.fila >= kVisibles / 2 ? e.fila - kVisibles / 2 : 0;
  if (inicio + kVisibles > total) {
    inicio = total > kVisibles ? total - kVisibles : 0;
  }
  const size_t fin = std::min(total, inicio + kVisibles);

  std::vector<std::string> lineas;
  char cabecera[64];
  std::snprintf(cabecera, sizeof(cabecera), "WOLFENSTEIN v" WOLF_VERSION " - SETTINGS (%zu/%zu)", e.fila + 1, total);
  lineas.push_back(std::string("\x02") + cabecera);
  lineas.push_back("");
  for (size_t i = inicio; i < fin; ++i) {
    if (i < filas.size()) {
      const Fila& f = filas[i];
      const size_t v = std::min(f.Indice(), f.textos.size() - 1);
      std::string linea =
          std::string(i == e.fila ? "\x01" : "") + " " + Relleno(f.nombre, 19) + "< " + f.textos[v] + " >";
      if (f.al_reiniciar) linea += " !";
      lineas.push_back(linea);
    } else {
      std::string resumen = "PRESS A";
      if (e.logros) {
        const auto lista = e.logros->ListAchievements();
        size_t ok = 0;
        for (const auto& a : lista) {
          if (e.logros->IsUnlocked(a.id)) ++ok;
        }
        resumen = std::to_string(ok) + "/" + std::to_string(lista.size()) + "  (A)";
      }
      lineas.push_back(std::string(e.fila == i ? "\x01" : "") + " " + Relleno("ACHIEVEMENTS", 19) + resumen);
    }
  }
  lineas.push_back("");
  lineas.push_back("\x03" " ! APPLIES AT NEXT START. DOCKED GPU: 768 MHZ");
  lineas.push_back("\x03" " UP/DN: ROW  L/R: CHANGE  A: SAVE/OPEN  B: CLOSE");
  if (!e.aviso.empty()) lineas.push_back("\x02 " + e.aviso);
  rex::ui::FijarSuperposicion(std::move(lineas));
}

bool Guardar(const Estado& e) {
  FILE* f = std::fopen(Fichero().string().c_str(), "w");
  if (!f) return false;
  bool ok = std::fprintf(f, "# wolfenstein-nx: the options menu's choices (ZL + ZR + Minus). Read at start, over wolf.toml.\n") > 0;
  ok = std::fprintf(f, "# schema: 2\n") > 0 && ok;
  int32_t distancia_guardada = REXCVAR_GET(wolf_distancia_vision);
  for (const Fila& fila : Filas()) {
    const size_t v = std::min(fila.Indice(), fila.valores.size() - 1);
    ok = std::fprintf(f, "%s = %s\n", fila.cvar, fila.valores[v].c_str()) > 0 && ok;
    if (std::string(fila.cvar) == "wolf_distancia_vision") {
      distancia_guardada = int32_t(v);
    }
  }
  EscribirAutoexecInterno(e.game_root, distancia_guardada);
  return std::fclose(f) == 0 && ok;
}

bool Filtro(size_t ranura, uint64_t botones) {
  Estado& e = ElEstado();
  std::lock_guard<std::mutex> cerrojo(e.candado);
  const size_t s = ranura < e.antes.size() ? ranura : e.antes.size() - 1;
  const uint64_t nuevos = botones & ~e.antes[s];
  e.antes[s] = botones;
  if (!e.abierto) {
    if (e.toast_activo && std::chrono::steady_clock::now() >= e.toast_fin) {
      e.toast_activo = false;
      rex::ui::FijarSuperposicion({});
    }
    if ((botones & kCombinacion) != kCombinacion || !(nuevos & kCombinacion)) return false;
    e.abierto = true;
    e.vista_logros = false;
    e.toast_activo = false;
    e.aviso.clear();
    REXLOG_INFO("wolf: menu de opciones abierto");
    Pintar(e);
    return true;
  }
  if (e.vista_logros) {
    if (nuevos & kCerrar) {
      e.vista_logros = false;
      Pintar(e);
      return true;
    }
    if (e.logros && (nuevos & (kArriba | kAbajo))) {
      const size_t n = e.logros->ListAchievements().size();
      if (n > 0) {
        e.logro_sel = (nuevos & kAbajo) ? (e.logro_sel + 1) % n : (e.logro_sel + n - 1) % n;
        Pintar(e);
      }
    }
    return true;
  }
  auto& filas = Filas();
  const size_t total_filas = filas.size() + 1;  // +1 for ACHIEVEMENTS row
  if (nuevos & kCerrar) {
    e.abierto = false;
    rex::ui::FijarSuperposicion({});
    REXLOG_INFO("wolf: menu de opciones cerrado");
    return true;
  }
  if (nuevos & (kArriba | kAbajo)) {
    e.fila = (nuevos & kAbajo) ? (e.fila + 1) % total_filas : (e.fila + total_filas - 1) % total_filas;
    e.aviso.clear();
    Pintar(e);
  } else if (e.fila < filas.size() && (nuevos & (kIzquierda | kDerecha))) {
    Fila& f = filas[e.fila];
    const size_t n = f.textos.size(), v = std::min(f.Indice(), n - 1);
    const size_t nuevo = (nuevos & kDerecha) ? std::min(v + 1, n - 1) : (v > 0 ? v - 1 : 0);
    if (nuevo != v) {
      if (f.al_reiniciar) {
        f.pendiente = long(nuevo);
      } else {
        f.aplicar(nuevo);
      }
      REXLOG_INFO("wolf: opcion {} = {}", f.nombre, f.textos[nuevo]);
    }
    e.aviso = f.al_reiniciar ? "SAVE (A) AND RESTART THE GAME FOR THIS ONE" : "";
    Pintar(e);
  } else if (nuevos & kAceptar) {
    if (e.fila == filas.size()) {
      e.vista_logros = true;
      e.logro_sel = 0;
      Pintar(e);
    } else {
      const bool ok = Guardar(e);
      e.aviso = ok ? "SAVED" : "COULD NOT SAVE (SD CARD?)";
      REXLOG_INFO("wolf: opciones guardadas en {} ({})", Fichero().string(), ok ? "ok" : "FALLO");
      Pintar(e);
    }
  }
  return true;  // the game does not see the controller while the menu is open
}

// FSR 1, FXAA, brightness and gamma in the output pass.
class Ganchos : public rex::x360::RenderHooks {
 public:
  bool Fxaa() override { return REXCVAR_GET(wolf_fxaa); }
  int FsrModo() override { return REXCVAR_GET(wolf_fsr_modo); }
  rex::x360::PostProcess Posproceso() override {
    rex::x360::PostProcess p;
    const int32_t brillo = REXCVAR_GET(wolf_brillo), gamma = REXCVAR_GET(wolf_gamma);
    p.activo = brillo != 0 || gamma != 100;
    p.brillo = float(brillo) * 0.02f;
    p.gamma = float(gamma) / 100.0f;
    return p;
  }
  uint64_t VersionPosproceso() override {
    return uint64_t(REXCVAR_GET(wolf_brillo) + 100) * 1000 + uint64_t(REXCVAR_GET(wolf_gamma));
  }
};

void ExportarNamesToml(const std::filesystem::path& path, const std::vector<rex::system::AchievementInfo>& lista) {
  std::error_code ec;
  std::filesystem::create_directories(path.parent_path(), ec);
  std::ofstream out(path, std::ios::binary);
  if (!out) return;
  out << "# Wolfenstein (2009) - Achievements metadata (Title ID 415607DE)\n";
  out << "# " << lista.size() << " achievements\n\n";
  for (const auto& a : lista) {
    out << "[[achievements]]\n";
    out << "id = " << a.id << "\n";
    out << "label = \"" << EscaparToml(a.label) << "\"\n";
    out << "description = \"" << EscaparToml(a.description) << "\"\n";
    out << "unachieved_description = \"" << EscaparToml(a.unachieved_description) << "\"\n";
    out << "gamerscore = " << a.gamerscore << "\n";
    out << "image_id = " << a.image_id << "\n";
    out << "flags = " << a.flags << "\n\n";
  }
  REXLOG_INFO("wolf: exported {} achievements to {}", lista.size(), path.string());
}

}  // namespace

void CargarOpciones() {
  std::error_code ec;
  const auto path = Fichero();
  if (std::filesystem::exists(path, ec)) {
    bool has_schema_2 = false;
    {
      std::ifstream in(path);
      std::string line;
      while (std::getline(in, line)) {
        if (line.rfind("# schema: 2", 0) == 0) {
          has_schema_2 = true;
          break;
        }
      }
    }
    rex::cvar::LoadConfig(path);
    if (!has_schema_2) {
      if (rex::cvar::GetFlagInfo("nfsmw_dk_escala_resolucion") &&
          rex::cvar::GetFlagSource("nfsmw_dk_escala_resolucion") == rex::cvar::Source::kDefault) {
        rex::cvar::SetFlagByName("nfsmw_dk_escala_resolucion", "75");
      }
      if (rex::cvar::GetFlagInfo("input_vibracion_fuerza") &&
          rex::cvar::GetFlagSource("input_vibracion_fuerza") == rex::cvar::Source::kDefault) {
        rex::cvar::SetFlagByName("input_vibracion_fuerza", "0.5");
      }
      REXCVAR_SET(wolf_oclusion_real, false);
      REXCVAR_SET(wolf_bloom, true);
      REXCVAR_SET(wolf_luces_dinamicas, 2);
      REXCVAR_SET(wolf_calidad_sombras, 1);
      REXCVAR_SET(wolf_particulas, 2);
      REXCVAR_SET(wolf_luz_volumetrica, true);
      REXCVAR_SET(wolf_grano_pelicula, true);
      REXCVAR_SET(wolf_distancia_vision, 3);
      REXCVAR_SET(nfsmw_nativo_z_temprana, true);
      Guardar(ElEstado());
      REXLOG_INFO("wolf: migrated legacy wolf_opciones.toml to schema 2 (safe 3D defaults)");
    }
  }
  AplicarCalidadSombras(REXCVAR_GET(wolf_calidad_sombras));
  REXLOG_INFO("wolf: opciones de {} (res {}%, FSR {}, GPU portatil {} MHz, distancia {}, sombras {}, luces {}, "
              "particulas {}, bloom {}, oclusion {}, anisotropico {}, FXAA {}, grano {}, luz volumetrica {}, "
              "brillo {}, gamma {})",
              path.string(), REXCVAR_GET(nfsmw_dk_escala_resolucion), REXCVAR_GET(wolf_fsr_modo),
              REXCVAR_GET(wolf_gpu_portatil_mhz), REXCVAR_GET(wolf_distancia_vision),
              REXCVAR_GET(wolf_calidad_sombras), REXCVAR_GET(wolf_luces_dinamicas), REXCVAR_GET(wolf_particulas),
              REXCVAR_GET(wolf_bloom), REXCVAR_GET(wolf_oclusion_real), REXCVAR_GET(nfsmw_nativo_anisotropico),
              REXCVAR_GET(wolf_fxaa), REXCVAR_GET(wolf_grano_pelicula), REXCVAR_GET(wolf_luz_volumetrica),
              REXCVAR_GET(wolf_brillo), REXCVAR_GET(wolf_gamma));
}

void EscribirAutoexec(const std::filesystem::path& game_root) {
  Estado& e = ElEstado();
  {
    std::lock_guard<std::mutex> cerrojo(e.candado);
    e.game_root = game_root;
  }
  EscribirAutoexecInterno(game_root, REXCVAR_GET(wolf_distancia_vision));
}

void Instalar() {
  rex::input::FijarFiltroMando(&Filtro);
  REXLOG_INFO("wolf: menu de opciones con ZL + ZR + Menos");
}

void ConfigurarLogros(rex::system::AchievementManager* mgr, const std::filesystem::path& user_root) {
  if (!mgr) return;
  Estado& e = ElEstado();
  {
    std::lock_guard<std::mutex> cerrojo(e.candado);
    e.logros = mgr;
  }
  std::error_code ec;
  const auto exe_dir = rex::filesystem::GetExecutableFolder();
  const auto profile_dir = !user_root.empty() ? user_root : (exe_dir.empty() ? std::filesystem::path{} : (exe_dir / "profile"));
  const auto profile_names = profile_dir.empty() ? std::filesystem::path{} : (profile_dir / "achievements" / "names.toml");
  const auto exe_names = exe_dir.empty() ? std::filesystem::path{} : (exe_dir / "achievements" / "names.toml");

  bool loaded_names = false;
  if (!profile_names.empty() && std::filesystem::exists(profile_names, ec)) {
    loaded_names = mgr->LoadMetadataFile(profile_names);
    REXLOG_INFO("wolf: loaded achievements/names.toml from {} ({})", profile_names.string(), loaded_names ? "ok" : "fail");
  } else if (!exe_names.empty() && std::filesystem::exists(exe_names, ec)) {
    loaded_names = mgr->LoadMetadataFile(exe_names);
    REXLOG_INFO("wolf: loaded achievements/names.toml from {} ({})", exe_names.string(), loaded_names ? "ok" : "fail");
  }

  const auto lista = mgr->ListAchievements();
  if (!lista.empty() && !profile_names.empty() && !std::filesystem::exists(profile_names, ec)) {
    ExportarNamesToml(profile_names, lista);
  }
  REXLOG_INFO("wolf: {} achievements ready (open ZL + ZR + Minus -> ACHIEVEMENTS)", lista.size());

  mgr->RegisterUnlockCallback([](const rex::system::AchievementEvent& ev) {
    REXLOG_INFO("wolf: ACHIEVEMENT UNLOCKED: {} ({}G) - {}", ev.achievement.label, ev.achievement.gamerscore,
                ev.achievement.description);
    Estado& st = ElEstado();
    std::lock_guard<std::mutex> cerrojo(st.candado);
    if (st.abierto) return;
    char gs[32];
    std::snprintf(gs, sizeof(gs), "ACHIEVEMENT UNLOCKED!  (%uG)", ev.achievement.gamerscore);
    std::vector<std::string> lineas;
    lineas.push_back(std::string("\x02") + gs);
    lineas.push_back(" " + TextoOverlay(ev.achievement.label, 50));
    if (!ev.achievement.description.empty()) {
      lineas.push_back("\x03 " + TextoOverlay(ev.achievement.description, 50));
    }
    rex::ui::FijarSuperposicion(std::move(lineas));
    st.toast_activo = true;
    st.toast_fin = std::chrono::steady_clock::now() + std::chrono::seconds(4);
  });
}

rex::x360::RenderHooks& Hooks() {
  static Ganchos ganchos;
  return ganchos;
}

}  // namespace wolf::menu
