// NFS Music Player - plugin ASI (cargado por Ultimate ASI Loader).
// El juego elige la música de tus playlists (Spotify, YouTube Music, TIDAL) a través de la extensión
// del navegador NFS Custom Trax, silencia el EA Trax y muestra la canción con el aviso original del juego.
// Sin extensión suena el EA Trax de siempre.
#include <windows.h>
#include <cwchar>
#include "config.h"
#include "games/detect.h"
#include "games/ug2.h"
#include "library.h"
#include "log.h"
#include "media/browser.h"
#include "overlay/overlay.h"
#include "player.h"

namespace {
constexpr const char* kModVersion = "0.10.0";
bool g_hooksInstalled = false;

bool exeIs(const wchar_t* name) {
  wchar_t path[MAX_PATH]{};
  GetModuleFileNameW(nullptr, path, MAX_PATH);
  const wchar_t* file = std::wcsrchr(path, L'\\');
  return _wcsicmp(file ? file + 1 : path, name) == 0;
}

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

  if (game.game != nmp::Game::Underground2) {
    nmp::log::write("Este juego aun no esta soportado (se hara mas adelante).");
    return 0;
  }
  if (!g_hooksInstalled) {
    nmp::log::write("Version de speed2.exe no soportada (se necesita v1.2): el mod queda desactivado.");
    return 0;
  }
  nmp::log::write("Version v1.2 confirmada. Ganchos instalados.");
  nmp::config::load();
  nmp::library::load();
  nmp::browser::start();
  nmp::player::start(&nmp::ug2::currentMode);
  if (nmp::config::get().overlay) nmp::overlay::install();
  nmp::ug2::runStateMonitor();  // no retorna
  return 0;
}
}  // namespace

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
  if (reason == DLL_PROCESS_ATTACH) {
    DisableThreadLibraryCalls(module);
    nmp::config::setModule(module);
    // Los ganchos se instalan aquí, antes de que el juego empiece a ejecutar su bucle.
    if (exeIs(L"speed2.exe") && nmp::ug2::isSupportedVersion()) {
      nmp::ug2::installHooks();
      g_hooksInstalled = true;
    }
    if (HANDLE thread = CreateThread(nullptr, 0, mainThread, nullptr, 0, nullptr)) CloseHandle(thread);
  }
  return TRUE;
}
