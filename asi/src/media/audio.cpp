#include "media/audio.h"

#include <windows.h>
#include <audiopolicy.h>
#include <mmdeviceapi.h>
#include <wrl/client.h>
#include <map>
#include <set>
#include <vector>

#include "log.h"
#include "text.h"

using Microsoft::WRL::ComPtr;

namespace nmp::audio {
namespace {
std::set<DWORD> g_muted;             // procesos que hemos silenciado
std::map<DWORD, float> g_ducked;     // procesos a los que bajamos el volumen y su volumen original
std::wstring g_lastLoggedMatch;

std::wstring lower(std::wstring s) {
  CharLowerBuffW(s.data(), (DWORD)s.size());
  return s;
}

// "C:\...\TIDAL.exe", "Spotify.exe", "SpotifyAB.SpotifyMusic_zpdnekdrzrea0!Spotify" -> "tidal", "spotify", ...
std::wstring stemOf(std::wstring id) {
  id = lower(id);
  if (auto p = id.find_last_of(L"\\/"); p != std::wstring::npos) id.erase(0, p + 1);
  if (auto p = id.find(L'!'); p != std::wstring::npos) id = id.substr(p + 1);
  if (id.size() > 4 && id.compare(id.size() - 4, 4, L".exe") == 0) id.resize(id.size() - 4);
  if (auto p = id.find_last_of(L'.'); p != std::wstring::npos) id = id.substr(p + 1);  // "spotifyab.spotifymusic"
  return id;
}

std::wstring processName(DWORD pid) {
  std::wstring name;
  if (HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid)) {
    wchar_t path[MAX_PATH]{};
    DWORD size = MAX_PATH;
    if (QueryFullProcessImageNameW(h, 0, path, &size)) name = stemOf(path);
    CloseHandle(h);
  }
  return name;
}

bool matches(const std::wstring& process, const std::wstring& stem) {
  if (process.size() < 3 || stem.size() < 3) return false;
  return process.find(stem) != std::wstring::npos || stem.find(process) != std::wstring::npos;
}

struct Session {
  DWORD pid;
  ComPtr<ISimpleAudioVolume> volume;
};

std::vector<Session> sessions() {
  std::vector<Session> out;
  ComPtr<IMMDeviceEnumerator> enumerator;
  if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&enumerator)))) return out;
  ComPtr<IMMDevice> device;
  if (FAILED(enumerator->GetDefaultAudioEndpoint(eRender, eMultimedia, &device))) return out;
  ComPtr<IAudioSessionManager2> manager;
  if (FAILED(device->Activate(__uuidof(IAudioSessionManager2), CLSCTX_ALL, nullptr, &manager))) return out;
  ComPtr<IAudioSessionEnumerator> list;
  if (FAILED(manager->GetSessionEnumerator(&list))) return out;
  int count = 0;
  list->GetCount(&count);
  for (int i = 0; i < count; ++i) {
    ComPtr<IAudioSessionControl> control;
    ComPtr<IAudioSessionControl2> control2;
    ComPtr<ISimpleAudioVolume> volume;
    if (FAILED(list->GetSession(i, &control)) || FAILED(control.As(&control2)) || FAILED(control.As(&volume))) continue;
    DWORD pid = 0;
    control2->GetProcessId(&pid);
    if (pid == 0 || pid == GetCurrentProcessId()) continue;  // ni sonidos del sistema ni el propio juego
    out.push_back({pid, volume});
  }
  return out;
}

// Sesiones de la app de música; si no se reconoce ninguna, todas las demás (excepto el juego).
std::vector<Session> targetSessions(const std::wstring& appId) {
  auto all = sessions();
  std::wstring stem = stemOf(appId);
  std::vector<Session> matched;
  std::wstring names;
  for (auto& s : all) {
    std::wstring name = processName(s.pid);
    if (matches(name, stem)) {
      matched.push_back(s);
      names += name + L" ";
    }
  }
  std::wstring logKey = appId + L"|" + names;
  if (logKey != g_lastLoggedMatch) {
    g_lastLoggedMatch = logKey;
    log::write("Audio: app '" + text::toUtf8(appId) + "' -> " +
               (matched.empty() ? std::string("no encontrada, se usan todas las apps menos el juego")
                                : "procesos " + text::toUtf8(names)));
  }
  return matched.empty() ? all : matched;
}
}  // namespace

void setAppMuted(const std::wstring& appId, bool muted) {
  if (muted) {
    for (auto& s : targetSessions(appId))
      if (SUCCEEDED(s.volume->SetMute(TRUE, nullptr))) g_muted.insert(s.pid);
  } else if (!g_muted.empty()) {
    for (auto& s : sessions())
      if (g_muted.count(s.pid)) s.volume->SetMute(FALSE, nullptr);
    g_muted.clear();
  }
}

void setAppDucked(const std::wstring& appId, float level) {
  if (level >= 0) {
    for (auto& s : targetSessions(appId)) {
      float current = 1.0f;
      s.volume->GetMasterVolume(&current);
      if (!g_ducked.count(s.pid)) g_ducked[s.pid] = current;
      s.volume->SetMasterVolume(g_ducked[s.pid] * level, nullptr);
    }
  } else if (!g_ducked.empty()) {
    for (auto& s : sessions())
      if (auto it = g_ducked.find(s.pid); it != g_ducked.end()) s.volume->SetMasterVolume(it->second, nullptr);
    g_ducked.clear();
  }
}
}  // namespace nmp::audio
