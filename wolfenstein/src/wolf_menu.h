#pragma once

// The port's graphics options menu: ZL + ZR + Minus opens it over the game (wolf_menu.cpp).

#include <filesystem>
#include <rex/x360/render_hooks.h>

namespace rex {
class Runtime;
namespace system {
class AchievementManager;
}
}

namespace wolf::menu {

// The saved choices (wolf_opciones.toml next to the NRO), applied over wolf.toml. Called before the cvars are final:
// the GPU clock and the texture filtering only take effect at start.
void CargarOpciones();

// Puts the menu on the controller (the game sees the controller idle while it is open).
void Instalar();

// Loads achievements/names.toml (or auto-exports it from XDBF on first boot) and wires up the native deko3d
// achievements viewer + unlock toast.
void ConfigurarLogros(rex::system::AchievementManager* mgr, const std::filesystem::path& user_root);

// The renderer's image settings from the menu: FXAA, brightness and gamma in the output pass.
rex::x360::RenderHooks& Hooks();

}  // namespace wolf::menu
