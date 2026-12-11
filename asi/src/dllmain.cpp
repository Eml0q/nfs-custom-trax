// NFS Music Player - plugin ASI (cargado por Ultimate ASI Loader).
// Fase 0: solo detecta el juego y lo escribe en NFSMusicPlayer.log.
#include <windows.h>
#include "log.h"
#include "games/detect.h"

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

  // Próximas fases: detección de estado (fase 1), conexión al companion (fase 2), aviso de canción (fase 3).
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
