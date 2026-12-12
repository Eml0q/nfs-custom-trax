#pragma once
#include <windows.h>
#include <filesystem>
#include "library.h"

namespace nmp::config {
enum Action { kMenus = 0, kRaces, kAll, kNever, kNext, kMenu, kActionCount };

struct Settings {
  int keys[kActionCount] = {VK_F5, VK_F6, VK_F7, VK_F8, VK_F9, VK_F10};
  bool overlay = true;            // menú Custom Trax
  bool pauseWithGame = true;      // pausar la música en la pausa del juego, cargas y vídeos
  bool duckInterruptions = true;  // diálogos y mensajes: true = bajar volumen, false = pausar
  float duckLevel = 0.25f;        // volumen durante diálogos (0..1)
  bool eaTraxFallback = true;     // sin extensión conectada suena el EA Trax original
  bool shuffle = true;            // orden aleatorio (si no, el orden de la playlist)
  library::Contexts defaultContexts = library::kAll;  // dónde suenan las canciones nuevas
  bool browser = true;
  int port = 26541;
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
