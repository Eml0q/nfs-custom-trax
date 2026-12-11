#pragma once
#include <windows.h>
#include <filesystem>

namespace nmp::config {
enum Action { kMenus = 0, kRaces, kBoth, kNever, kNext, kMenu, kActionCount };

struct Settings {
  int keys[kActionCount] = {VK_F5, VK_F6, VK_F7, VK_F8, VK_F9, VK_F10};
  bool autoSkip = true;     // saltar canciones que no tocan en el estado actual
  bool muteWhileSkipping = true;
  int maxSkips = 30;
  bool overlay = true;
  bool pauseWithGame = true;  // pausar la música en la pausa del juego y en las cargas      // menú Custom Trax        // tope de saltos seguidos (por si la playlist no tiene canciones válidas)
};

// Llamar desde DllMain con el módulo del .asi.
void setModule(HMODULE module);
// Carpeta donde está el .asi (normalmente <juego>/scripts).
std::filesystem::path modDir();
// Lee NFSMusicPlayer.ini (lo crea con valores por defecto si no existe).
void load();
const Settings& get();
const char* actionName(Action a);
}  // namespace nmp::config
