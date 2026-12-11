#include "media/smtc.h"

#include <windows.h>
#include <atomic>
#include <mutex>

#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Media.Control.h>

#include "library.h"
#include "log.h"
#include "text.h"

using namespace winrt;
using namespace winrt::Windows::Media::Control;

namespace nmp::smtc {
namespace {
std::mutex g_mutex;
TrackInfo g_track;
std::uint32_t g_seq = 0;

enum Command : int { None = 0, Next, Play, Pause };
std::atomic<int> g_command{None};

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

    switch (g_command.exchange(None)) {
      case Next: session.TrySkipNextAsync().get(); break;
      case Play: session.TryPlayAsync().get(); break;
      case Pause: session.TryPauseAsync().get(); break;
      default: break;
    }
  }

  bool changed = !info.sameSong(g_track) && !info.empty();
  if (changed) library::remember(info);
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
      Sleep(250);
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

std::uint32_t current(TrackInfo& out) {
  std::lock_guard lock(g_mutex);
  out = g_track;
  return g_seq;
}

void next() { g_command = Next; }
void play() { g_command = Play; }
void pause() { g_command = Pause; }
}  // namespace nmp::smtc
