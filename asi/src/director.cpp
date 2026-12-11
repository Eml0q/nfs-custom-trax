#include "director.h"

#include <windows.h>
#include <objbase.h>
#include <atomic>
#include <string>

#include "config.h"
#include "log.h"
#include "media/audio.h"
#include "media/browser.h"
#include "media/smtc.h"
#include "scanner.h"
#include "text.h"

namespace nmp::director {
namespace {
ModeFn g_modeFn = nullptr;
std::atomic<bool> g_skipping{false};
std::atomic<int> g_hold{(int)Hold::None};

constexpr DWORD kWaitAfterSkipMs = 1200;  // tiempo para que la app informe la nueva canción

const char* holdName(Hold h) {
  switch (h) {
    case Hold::Pause: return "pausa";
    case Hold::Duck: return "volumen bajo";
    default: return "normal";
  }
}

DWORD WINAPI thread(LPVOID) {
  CoInitializeEx(nullptr, COINIT_MULTITHREADED);
  const auto& cfg = config::get();
  DWORD lastSkip = 0;
  int skips = 0;
  bool gaveUp = false;
  bool muted = false;
  bool wePaused = false;
  bool resumePending = false;
  Hold applied = Hold::None;
  library::Mode lastMode = library::Mode::Other;

  auto mute = [&](const TrackInfo& t) {
    if (!muted && cfg.muteWhileSkipping) audio::setAppMuted(t.appId, true);
    muted = cfg.muteWhileSkipping;
  };
  auto unmute = [&] {
    if (muted) audio::setAppMuted(L"", false);
    muted = false;
  };

  for (;;) {
    Sleep(100);
    if (scanner::isRunning()) continue;
    TrackInfo track;
    smtc::current(track);
    library::Mode mode = g_modeFn();
    if (mode != lastMode) {
      gaveUp = false;
      skips = 0;
      lastMode = mode;
    }

    // 1) Pausa / volumen bajo según lo que pide el juego.
    Hold hold = (Hold)g_hold.load();
    if (hold != applied) {
      log::write(std::string("Musica: ") + holdName(hold));
      if (applied == Hold::Duck) audio::setAppDucked(L"", -1.0f);
      if (applied == Hold::Pause && wePaused) resumePending = true;
      if (hold == Hold::Pause && track.playing && !resumePending) {
        smtc::pause();
        wePaused = true;
      } else if (hold == Hold::Pause && resumePending) {
        resumePending = false;  // vuelve a pausar antes de reanudar: sigue pausada por nosotros
      }
      if (hold == Hold::Duck) audio::setAppDucked(track.appId, cfg.duckLevel);
      applied = hold;
    }
    if (applied == Hold::Pause) continue;

    // 2) Reanudar lo que pausamos. Si la canción no toca en este estado, se reanuda en silencio y se salta.
    if (resumePending) {
      resumePending = false;
      wePaused = false;
      if (cfg.autoSkip && mode != library::Mode::Other && !track.empty() &&
          !library::allowed(library::get(track), mode)) {
        mute(track);
        g_skipping = true;
        lastSkip = 0;
      }
      smtc::play();
      if (!g_skipping) continue;
      track.playing = true;
    }

    // 3) Saltar las canciones que no tocan.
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
        Sleep(300);  // que no se oiga la cola de la canción anterior
        unmute();
        g_skipping = false;
      }
      skips = 0;
      gaveUp = false;
      continue;
    }

    if (!track.playing && !g_skipping) continue;  // si el usuario pausó, no tocar nada
    if (gaveUp) continue;
    // Silenciar en cuanto se detecta, no al pedir el salto: así no se oye ni el inicio.
    mute(track);
    g_skipping = true;
    if (GetTickCount() - lastSkip < kWaitAfterSkipMs) continue;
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
    // Con la extensión del navegador se va directo a una canción válida; si no, a la siguiente.
    if (!browser::active() || !browser::playAllowed(mode)) smtc::next();
    lastSkip = GetTickCount();
    ++skips;
  }
}
}  // namespace

void start(ModeFn modeFn) {
  g_modeFn = modeFn;
  if (HANDLE h = CreateThread(nullptr, 0, thread, nullptr, 0, nullptr)) CloseHandle(h);
}

void setHold(Hold hold) { g_hold = (int)hold; }
bool isSkipping() { return g_skipping; }
}  // namespace nmp::director
