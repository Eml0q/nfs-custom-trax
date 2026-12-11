#include "games/detect.h"
#include <windows.h>
#include <algorithm>
#include <filesystem>
#include <vector>

namespace nmp {
namespace {
std::string toUtf8(const std::wstring& w) {
  if (w.empty()) return {};
  int len = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
  std::string out(len, '\0');
  WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), out.data(), len, nullptr, nullptr);
  return out;
}

std::wstring lower(std::wstring s) {
  std::transform(s.begin(), s.end(), s.begin(), ::towlower);
  return s;
}

std::wstring readProductName(const wchar_t* exePath) {
  DWORD handle = 0;
  DWORD size = GetFileVersionInfoSizeW(exePath, &handle);
  if (size == 0) return {};
  std::vector<BYTE> data(size);
  if (!GetFileVersionInfoW(exePath, 0, size, data.data())) return {};

  struct LangCodePage { WORD lang; WORD codePage; }* translations = nullptr;
  UINT bytes = 0;
  if (!VerQueryValueW(data.data(), L"\\VarFileInfo\\Translation", (void**)&translations, &bytes) || bytes == 0)
    return {};

  for (const wchar_t* key : {L"ProductName", L"FileDescription"}) {
    wchar_t query[128];
    swprintf_s(query, L"\\StringFileInfo\\%04x%04x\\%s", translations[0].lang, translations[0].codePage, key);
    wchar_t* value = nullptr;
    UINT valueLen = 0;
    if (VerQueryValueW(data.data(), query, (void**)&value, &valueLen) && valueLen > 0) return value;
  }
  return {};
}
}  // namespace

GameInfo detectGame() {
  wchar_t exePath[MAX_PATH]{};
  GetModuleFileNameW(nullptr, exePath, MAX_PATH);
  std::wstring exe = lower(std::filesystem::path(exePath).filename().wstring());
  std::wstring product = readProductName(exePath);
  std::wstring productLower = lower(product);

  GameInfo info;
  info.exeName = toUtf8(exe);
  info.productName = toUtf8(product);

  if (exe == L"speed2.exe") {
    info = {Game::Underground2, "ug2", "Need for Speed Underground 2", info.exeName, info.productName};
  } else if (exe == L"nfsc.exe") {
    info = {Game::Carbon, "carbon", "Need for Speed Carbon", info.exeName, info.productName};
  } else if (exe == L"speed.exe") {
    // TODO(fase 0): confirmar ProductName real de cada .exe; si no sirve, usar el tamaño de imagen o el timestamp del PE.
    if (productLower.find(L"most wanted") != std::wstring::npos)
      info = {Game::MostWanted, "mw", "Need for Speed Most Wanted", info.exeName, info.productName};
    else
      info = {Game::Underground, "ug1", "Need for Speed Underground", info.exeName, info.productName};
  }
  return info;
}
}  // namespace nmp
