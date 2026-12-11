#include "library.h"

#include <windows.h>
#include <cstdio>
#include <fstream>
#include <map>
#include <mutex>
#include <sstream>
#include <string>

#include "config.h"
#include "log.h"
#include "text.h"

namespace nmp::library {
namespace {
std::mutex g_mutex;
std::map<std::wstring, Entry> g_entries;

std::filesystem::path filePath() { return config::modDir() / L"NFSMusicPlayer_canciones.txt"; }

std::wstring keyOf(const std::wstring& artist, const std::wstring& title) {
  std::wstring k = artist + L'\x1f' + title;
  CharLowerBuffW(k.data(), (DWORD)k.size());
  return k;
}

const char* fileName(Category c) {
  switch (c) {
    case Category::Menus: return "menus";
    case Category::Races: return "carreras";
    case Category::Never: return "nunca";
    default: return "ambos";
  }
}

bool parseCategory(const std::string& s, Category& out) {
  if (s == "menus") out = Category::Menus;
  else if (s == "carreras") out = Category::Races;
  else if (s == "nunca") out = Category::Never;
  else if (s == "ambos") out = Category::Both;
  else return false;
  return true;
}

std::wstring fromUtf8(const std::string& s) {
  if (s.empty()) return {};
  int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
  std::wstring out(len, L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), out.data(), len);
  return out;
}

void saveLocked() {
  std::ofstream f(filePath(), std::ios::binary | std::ios::trunc);
  f << "# NFS Music Player - clasificacion de canciones (UTF-8)\n"
       "# categoria<TAB>artista<TAB>titulo   categorias: menus, carreras, ambos, nunca\n";
  for (const auto& [key, e] : g_entries)
    f << fileName(e.category) << '\t' << text::toUtf8(e.artist) << '\t' << text::toUtf8(e.title) << '\n';
}
}  // namespace

const char* toString(Category c) {
  switch (c) {
    case Category::Menus: return "Solo menus";
    case Category::Races: return "Solo carreras";
    case Category::Never: return "Nunca";
    default: return "Menus y carreras";
  }
}

void load() {
  std::lock_guard lock(g_mutex);
  g_entries.clear();
  std::ifstream f(filePath(), std::ios::binary);
  std::string line;
  while (std::getline(f, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line.empty() || line[0] == '#') continue;
    std::istringstream ss(line);
    std::string cat, artist, title;
    if (!std::getline(ss, cat, '\t') || !std::getline(ss, artist, '\t') || !std::getline(ss, title)) continue;
    Category c;
    if (!parseCategory(cat, c)) continue;
    Entry e{c, fromUtf8(artist), fromUtf8(title)};
    g_entries[keyOf(e.artist, e.title)] = e;
  }
  log::write("Canciones clasificadas: " + std::to_string(g_entries.size()));
}

Category get(const TrackInfo& track) {
  std::lock_guard lock(g_mutex);
  auto it = g_entries.find(keyOf(track.artist, track.title));
  return it == g_entries.end() ? Category::Both : it->second.category;
}

void set(const std::wstring& artist, const std::wstring& title, Category c) {
  if (title.empty()) return;
  std::lock_guard lock(g_mutex);
  g_entries[keyOf(artist, title)] = {c, artist, title};
  saveLocked();
  log::write(std::string("Clasificada como ") + fileName(c) + ": " + text::toUtf8(artist) + " - " +
             text::toUtf8(title));
}

void set(const TrackInfo& track, Category c) { set(track.artist, track.title, c); }

void setAll(Category c) {
  std::lock_guard lock(g_mutex);
  for (auto& [key, e] : g_entries) e.category = c;
  saveLocked();
  log::write(std::string("Todas las canciones (") + std::to_string(g_entries.size()) + ") clasificadas como " +
             fileName(c));
}

void remember(const TrackInfo& track) {
  if (track.empty()) return;
  std::lock_guard lock(g_mutex);
  auto key = keyOf(track.artist, track.title);
  if (g_entries.count(key)) return;
  g_entries[key] = {Category::Both, track.artist, track.title};
  saveLocked();
}

std::vector<Entry> snapshot() {
  std::lock_guard lock(g_mutex);
  std::vector<Entry> out;
  out.reserve(g_entries.size());
  for (const auto& [key, e] : g_entries) out.push_back(e);  // el mapa ya está ordenado por artista+título
  return out;
}

bool allowed(Category c, Mode mode) {
  switch (mode) {
    case Mode::Menus: return c == Category::Both || c == Category::Menus;
    case Mode::Race: return c == Category::Both || c == Category::Races;
    default: return true;
  }
}
}  // namespace nmp::library
