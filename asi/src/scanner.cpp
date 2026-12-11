#include "scanner.h"

#include <windows.h>
#include <objbase.h>
#include <atomic>
#include <mutex>
#include <vector>

#include "config.h"
#include "library.h"
#include "log.h"
#include "media/audio.h"
#include "media/smtc.h"
#include "text.h"

namespace nmp::scanner {
namespace {
std::mutex g_mutex;
Progress g_progress;
std::atomic<bool> g_cancel{false};

constexpr int kMaxSongs = 3000;
constexpr DWORD kChangeTimeoutMs = 8000;  // espera máxima a que la app cambie de canción
constexpr int kMaxTimeouts = 3;

std::wstring keyOf(const TrackInfo& t) { return t.artist + L'\x1f' + t.title; }

void finish(const std::string& msg) {
  std::lock_guard lock(g_mutex);
  g_progress.running = false;
  g_progress.finished = true;
  g_progress.message = msg;
  log::write("Explorador: " + msg);
}

DWORD WINAPI thread(LPVOID) {
  CoInitializeEx(nullptr, COINIT_MULTITHREADED);
  TrackInfo track;
  std::uint32_t seq = smtc::current(track);
  if (track.empty()) {
    finish("No hay musica sonando. Pon tu playlist en tu app y vuelve a intentarlo.");
    return 0;
  }

  const bool mute = config::get().muteWhileSkipping;
  if (mute) audio::setAppMuted(track.appId, true);
  if (!track.playing) smtc::play();

  std::vector<std::wstring> history;
  size_t before = library::snapshot().size();
  int timeouts = 0;
  std::string result;

  for (;;) {
    std::wstring key = keyOf(track);
    history.push_back(key);
    library::remember(track);
    {
      std::lock_guard lock(g_mutex);
      g_progress.seen = (int)history.size();
      g_progress.added = (int)(library::snapshot().size() - before);
    }

    // ¿La playlist dio la vuelta? Las últimas 3 coinciden con las 3 primeras.
    size_t n = history.size();
    if (n >= 6 && history[n - 3] == history[0] && history[n - 2] == history[1] && history[n - 1] == history[2]) {
      result = "Playlist completa.";
      break;
    }
    if ((int)n >= kMaxSongs) {
      result = "Se alcanzo el limite de canciones.";
      break;
    }
    if (g_cancel) {
      result = "Cancelado.";
      break;
    }

    smtc::next();
    DWORD start = GetTickCount();
    std::uint32_t newSeq = seq;
    TrackInfo next;
    while (!g_cancel && GetTickCount() - start < kChangeTimeoutMs) {
      Sleep(100);
      newSeq = smtc::current(next);
      if (newSeq != seq && !next.empty()) break;
    }
    if (g_cancel) {
      result = "Cancelado.";
      break;
    }
    if (newSeq == seq) {
      // La app no cambió de canción: puede ser un anuncio o el final de la playlist sin repetición.
      if (++timeouts >= kMaxTimeouts) {
        result = "La app dejo de cambiar de cancion (fin de la playlist sin repeticion, o un anuncio).";
        break;
      }
      continue;
    }
    timeouts = 0;
    seq = newSeq;
    track = next;
    Sleep(250);  // dejar que la app termine de informar los datos de la canción
    smtc::current(track);
  }

  int added = (int)(library::snapshot().size() - before);
  if (mute) audio::setAppMuted(L"", false);
  finish(result + " " + std::to_string(history.size()) + " canciones recorridas, " + std::to_string(added) +
         " nuevas.");
  return 0;
}
}  // namespace

void start() {
  std::lock_guard lock(g_mutex);
  if (g_progress.running) return;
  g_progress = Progress{};
  g_progress.running = true;
  g_cancel = false;
  log::write("Explorador: comenzando.");
  if (HANDLE h = CreateThread(nullptr, 0, thread, nullptr, 0, nullptr)) CloseHandle(h);
}

void cancel() { g_cancel = true; }

void dismiss() {
  std::lock_guard lock(g_mutex);
  g_progress.finished = false;
}

Progress progress() {
  std::lock_guard lock(g_mutex);
  return g_progress;
}

bool isRunning() {
  std::lock_guard lock(g_mutex);
  return g_progress.running;
}
}  // namespace nmp::scanner
