#include "log.h"
#include <windows.h>
#include <cstdio>
#include <mutex>
#include <filesystem>

namespace nmp::log {
namespace {
std::mutex g_mutex;
FILE* g_file = nullptr;
}

void init() {
  wchar_t exePath[MAX_PATH]{};
  GetModuleFileNameW(nullptr, exePath, MAX_PATH);
  auto path = std::filesystem::path(exePath).parent_path() / L"NFSMusicPlayer.log";
  std::lock_guard lock(g_mutex);
  if (!g_file) _wfopen_s(&g_file, path.c_str(), L"w");
}

void write(const std::string& message) {
  std::lock_guard lock(g_mutex);
  if (!g_file) return;
  SYSTEMTIME t;
  GetLocalTime(&t);
  std::fprintf(g_file, "[%02d:%02d:%02d.%03d] %s\n", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds,
               message.c_str());
  std::fflush(g_file);
}
}  // namespace nmp::log
