#include "media/smtc.h"

#include <windows.h>
#include <atomic>
#include <deque>
#include <mutex>

#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Media.Control.h>

#include "library.h"
#include "media/browser.h"
#include "log.h"
#include "text.h"

using namespace winrt;
using namespace winrt::Windows::Media::Control;

namespace nmp::smtc {
namespace {
std::mutex g_mutex;
TrackInfo g_track;
std::uint32_t g_seq = 0;
std::atomic<bool> g_ready{false};
std::atomic<bool> g_hasPlayer{false};

enum Command : int { Next, Play, Pause };
std::mutex g_cmdMutex;
std::deque<Command> g_commands;

void push(Command c) {
  std::lock_guard lock(g_cmdMutex);
  g_commands.push_back(c);
}

void poll(const GlobalSystemMediaTransportControlsSessionManager& manager) {
  auto session = manager.GetCurrentSession();
  TrackInfo info;
  if (session) {
    info.appId = session.SourceAppUserModelId().c_str();
    auto props = session.TryGetMediaPropertiesAsync().get();
    info.title = props.Title().c_str();
    info.artist = props.Artist().c_str();
    info.album = props.AlbumTitle().c_str();
    info.playing = session.GetPlaybackInfo().PlaybackStatus() ==
                   GlobalSystemMediaTransportControlsSessionPlaybackStatus::Playing;

    std::deque<Command> commands;
    {
      std::lock_guard lock(g_cmdMutex);
      commands.swap(g_commands);
    }
    for (Command c : commands) {
      switch (c) {
        case Next: session.TrySkipNextAsync().get(); break;
        case Play: session.TryPlayAsync().get(); break;
        case Pause: session.TryPauseAsync().get(); break;
      }
    }
  }

  bool changed = !info.sameSong(g_track) && !info.empty();
  if (changed) library::remember(info);
  g_hasPlayer = static_cast<bool>(session);
  g_ready = true;
  std::lock_guard lock(g_mutex);
  if (changed) {
    ++g_seq;
    log::write("Cancion: " + text::toUtf8(info.artist) + " - " + text::toUtf8(info.title) + " [" +
               text::toUtf8(info.album) + "] desde " + text::toUtf8(info.appId));
  }
  g_track = info;
}

DWORD WINAPI thread(LPVOID) {
  try {
    init_apartment(apartment_type::multi_threaded);
    auto manager = GlobalSystemMediaTransportControlsSessionManager::RequestAsync().get();
    log::write("Controles multimedia de Windows conectados.");
    for (;;) {
      try {
        poll(manager);
      } catch (const hresult_error& e) {
        log::write("SMTC error al leer la sesion: " + text::toUtf8(e.message().c_str()));
      }
      Sleep(150);
    }
  } catch (const hresult_error& e) {
    log::write("No se pudo acceder a los controles multimedia de Windows: " + text::toUtf8(e.message().c_str()));
  } catch (...) {
    log::write("No se pudo acceder a los controles multimedia de Windows (error desconocido).");
  }
  return 0;
}
}  // namespace

void start() {
  if (HANDLE h = CreateThread(nullptr, 0, thread, nullptr, 0, nullptr)) CloseHandle(h);
}

// Si la extensión del navegador está activa, manda ella (sabe elegir canciones concretas).
// El bit alto distingue su contador del de SMTC, así un cambio de fuente cuenta como cambio de canción.
std::uint32_t current(TrackInfo& out) {
  if (browser::active()) return browser::current(out) | 0x80000000u;
  std::lock_guard lock(g_mutex);
  out = g_track;
  return g_seq;
}

bool ready() { return g_ready || browser::active(); }
bool hasPlayer() { return g_hasPlayer || browser::active(); }

void next() { browser::active() ? browser::next() : push(Next); }
void play() { browser::active() ? browser::play() : push(Play); }
void pause() { browser::active() ? browser::pause() : push(Pause); }
}  // namespace nmp::smtc
