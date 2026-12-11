#include "text.h"
#include <windows.h>

namespace nmp::text {
namespace {
std::string convert(const std::wstring& w, UINT codePage) {
  if (w.empty()) return {};
  int len = WideCharToMultiByte(codePage, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
  std::string out(len, '\0');
  WideCharToMultiByte(codePage, 0, w.c_str(), (int)w.size(), out.data(), len, nullptr, nullptr);
  return out;
}
}  // namespace

std::string toUtf8(const std::wstring& w) { return convert(w, CP_UTF8); }
std::string toGameText(const std::wstring& w) { return convert(w, 1252); }
}  // namespace nmp::text
