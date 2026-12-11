#include "director.h"

#include <windows.h>
#include <objbase.h>
#include <atomic>
#include <string>

#include "config.h"
#include "log.h"
#include "media/audio.h"
#include "media/smtc.h"
#include "scanner.h"
#include "text.h"

namespace nmp::director {
namespace {
ModeFn g_modeFn = nullptr;
std::atomic<bool> g_skipping{false};

constexpr DWORD kWaitAfterSkipMs = 1200;  // tiempo para que la app informe la nueva canción

DWORD WINAPI thread(LPVOID) {
  CoInitializeEx(nullptr, COINIT_MULTITHREADED);
  const auto& cfg = config::get();
  DWORD lastSkip = 0;
  int skips = 0;
  bool gaveUp = false;
  bool muted = false;
  library::Mode lastMode = library::Mode::Other;

  auto unmute = [&] {
    if (muted) audio::setAppMuted(L"", false);
    muted = false;
  };

  for (;;) {
    Sleep(150);
    if (scanner::isRunning()) continue;
    library::Mode mode = g_modeFn();
    if (mode != lastMode) {
      gaveUp = false;
      skips = 0;
      lastMode = mode;
    }

    TrackInfo track;
    smtc::current(track);
    if (mode == library::Mode::Other || track.empty() || !cfg.autoSkip) {
      if (g_skipping && GetTickCount() - lastSkip > 4000) {  // la app no respondió: no dejar silenciado
        unmute();
        g_skipping = false;
      }
      continue;
    }

    library::Category cat = library::get(track);
    if (library::allowed(cat, mode)) {
      if (g_skipping) {
        log::write("Salto terminado tras " + std::to_string(skips) + " cancion(es).");
        Sleep(250);  // que no se oiga la cola de la canción anterior
        unmute();
        g_skipping = false;
      }
      skips = 0;
      gaveUp = false;
      continue;
    }

    if (!track.playing && !g_skipping) continue;  // si el usuario pausó, no tocar nada
    if (gaveUp || GetTickCount() - lastSkip < kWaitAfterSkipMs) continue;
    if (skips >= cfg.maxSkips) {
      log::write("No hay canciones validas para este estado tras " + std::to_string(skips) +
                 " saltos: se deja sonar la actual.");
      gaveUp = true;
      unmute();
      g_skipping = false;
      continue;
    }

    log::write(std::string("Saltando (") + library::toString(cat) + "): " + text::toUtf8(track.artist) + " - " +
               text::toUtf8(track.title));
    g_skipping = true;
    if (cfg.muteWhileSkipping && !muted) {
      audio::setAppMuted(track.appId, true);
      muted = true;
    }
    smtc::next();
    lastSkip = GetTickCount();
    ++skips;
  }
}
}  // namespace

void start(ModeFn modeFn) {
  g_modeFn = modeFn;
  if (HANDLE h = CreateThread(nullptr, 0, thread, nullptr, 0, nullptr)) CloseHandle(h);
}

bool isSkipping() { return g_skipping; }
}  // namespace nmp::director
