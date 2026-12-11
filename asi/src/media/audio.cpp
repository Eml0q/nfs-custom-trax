#include "media/audio.h"

#include <windows.h>
#include <audiopolicy.h>
#include <mmdeviceapi.h>
#include <wrl/client.h>
#include <algorithm>
#include <set>

#include "log.h"
#include "text.h"

using Microsoft::WRL::ComPtr;

namespace nmp::audio {
namespace {
std::set<DWORD> g_muted;  // procesos que hemos silenciado

std::wstring lower(std::wstring s) {
  CharLowerBuffW(s.data(), (DWORD)s.size());
  return s;
}

std::wstring processName(DWORD pid) {
  std::wstring name;
  if (HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid)) {
    wchar_t path[MAX_PATH]{};
    DWORD size = MAX_PATH;
    if (QueryFullProcessImageNameW(h, 0, path, &size)) {
      name = path;
      if (auto p = name.find_last_of(L'\\'); p != std::wstring::npos) name.erase(0, p + 1);
      if (name.size() > 4 && lower(name.substr(name.size() - 4)) == L".exe") name.resize(name.size() - 4);
    }
    CloseHandle(h);
  }
  return lower(name);
}

template <typename Fn>
void forEachSession(Fn fn) {
  ComPtr<IMMDeviceEnumerator> enumerator;
  if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&enumerator)))) return;
  ComPtr<IMMDevice> device;
  if (FAILED(enumerator->GetDefaultAudioEndpoint(eRender, eMultimedia, &device))) return;
  ComPtr<IAudioSessionManager2> manager;
  if (FAILED(device->Activate(__uuidof(IAudioSessionManager2), CLSCTX_ALL, nullptr, &manager))) return;
  ComPtr<IAudioSessionEnumerator> sessions;
  if (FAILED(manager->GetSessionEnumerator(&sessions))) return;
  int count = 0;
  sessions->GetCount(&count);
  for (int i = 0; i < count; ++i) {
    ComPtr<IAudioSessionControl> control;
    ComPtr<IAudioSessionControl2> control2;
    ComPtr<ISimpleAudioVolume> volume;
    if (FAILED(sessions->GetSession(i, &control)) || FAILED(control.As(&control2)) || FAILED(control.As(&volume)))
      continue;
    DWORD pid = 0;
    control2->GetProcessId(&pid);
    if (pid == 0 || pid == GetCurrentProcessId()) continue;
    fn(pid, volume.Get());
  }
}
}  // namespace

void setAppMuted(const std::wstring& appId, bool muted) {
  if (muted) {
    std::wstring id = lower(appId);
    forEachSession([&](DWORD pid, ISimpleAudioVolume* volume) {
      std::wstring name = processName(pid);
      if (name.empty() || id.find(name) == std::wstring::npos) return;
      if (SUCCEEDED(volume->SetMute(TRUE, nullptr))) g_muted.insert(pid);
    });
  } else if (!g_muted.empty()) {
    forEachSession([&](DWORD pid, ISimpleAudioVolume* volume) {
      if (g_muted.count(pid)) volume->SetMute(FALSE, nullptr);
    });
    g_muted.clear();
  }
}
}  // namespace nmp::audio
