// NFS Music Player - plugin ASI (cargado por Ultimate ASI Loader).
// Fase 1: detecta el juego y registra en NFSMusicPlayer.log los cambios de estado (menús/carrera) de UG2.
#include <windows.h>
#include "log.h"
#include "games/detect.h"
#include "games/ug2.h"

namespace {
constexpr const char* kModVersion = "0.1.0";

DWORD WINAPI mainThread(LPVOID) {
  nmp::log::init();
  nmp::log::write(std::string("NFS Music Player ") + kModVersion);

  nmp::GameInfo game = nmp::detectGame();
  nmp::log::write("Ejecutable: " + game.exeName + " | ProductName: \"" + game.productName + "\"");

  if (game.game == nmp::Game::Unknown) {
    nmp::log::write("Juego no reconocido: el mod queda desactivado.");
    return 0;
  }
  nmp::log::write(game.name + " detectado (id=" + game.id + ")");

  if (game.game == nmp::Game::Underground2) {
    if (!nmp::ug2::isSupportedVersion()) {
      nmp::log::write("Version de speed2.exe no soportada (se necesita v1.2): el mod queda desactivado.");
      return 0;
    }
    nmp::log::write("Version v1.2 confirmada. Vigilando el estado del juego...");
    nmp::ug2::runStateMonitor();  // no retorna
  } else {
    nmp::log::write("Este juego aun no esta soportado (se hara en la fase 7).");
  }
  // Próximas fases: conexión al companion (fase 2), aviso de canción (fase 3).
  return 0;
}
}  // namespace

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
  if (reason == DLL_PROCESS_ATTACH) {
    DisableThreadLibraryCalls(module);
    // No se hace trabajo pesado dentro de DllMain (loader lock): se delega a un hilo.
    if (HANDLE thread = CreateThread(nullptr, 0, mainThread, nullptr, 0, nullptr)) CloseHandle(thread);
  }
  return TRUE;
}
