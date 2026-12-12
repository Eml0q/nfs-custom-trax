#include "library.h"

#include <windows.h>
#include <algorithm>
#include <atomic>
#include <fstream>
#include <map>
#include <mutex>
#include <sstream>

#include "config.h"
#include "log.h"
#include "text.h"

namespace nmp::library {
namespace {
std::mutex g_mutex;
std::atomic<unsigned> g_revision{0};
std::map<std::string, Song> g_songs;              // por clave servicio:id (incluye las de sesiones anteriores)
std::map<std::wstring, Contexts> g_legacyByName;  // clasificaciones antiguas (sin id), por artista+título

const char* const kNames[kModeCount] = {"menus", "carreras", "drift", "drag", "libre"};

std::filesystem::path filePath() { return config::modDir() / L"NFSMusicPlayer_canciones.txt"; }

std::wstring nameKey(const std::wstring& artist, const std::wstring& title) {
  std::wstring k = artist + L'\x1f' + title;
  CharLowerBuffW(k.data(), (DWORD)k.size());
  return k;
}

std::string toFile(Contexts c) {
  if (c == kNever) return "nunca";
  std::string out;
  for (int i = 0; i < kModeCount; ++i)
    if (c & (1u << i)) out += (out.empty() ? "" : ",") + std::string(kNames[i]);
  return out;
}

bool fromFile(const std::string& in, Contexts& out, bool legacy = true) {
  std::string s;
  for (char ch : in)
    if (!isspace((unsigned char)ch)) s += (char)tolower((unsigned char)ch);
  // Formato antiguo (una palabra): menus / carreras / ambos / nunca.
  if (s == "ambos" || s == "todas") { out = kAll; return true; }
  if (s == "nunca") { out = kNever; return true; }
  if (legacy && s == "carreras") { out = bit(Mode::Race) | bit(Mode::Drift) | bit(Mode::Drag) | bit(Mode::FreeRoam); return true; }
  Contexts c = 0;
  std::istringstream ss(s);
  std::string part;
  while (std::getline(ss, part, ',')) {
    bool ok = false;
    for (int i = 0; i < kModeCount; ++i)
      if (part == kNames[i]) { c |= Contexts(1u << i); ok = true; }
    if (!ok) return false;
  }
  out = c;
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
  ++g_revision;
  std::ofstream f(filePath(), std::ios::binary | std::ios::trunc);
  f << "# NFS Music Player - Custom Trax (UTF-8)\n"
       "# contextos<TAB>servicio:id<TAB>artista<TAB>titulo[<TAB>propia]\n"
       "# propia = clasificada a mano en el juego (si no, sigue los contextos de su playlist)\n"
       "# contextos: menus,carreras,drift,drag,libre  (separados por comas) o nunca\n";
  for (const auto& [key, s] : g_songs)
    f << toFile(s.contexts) << '\t' << key << '\t' << text::toUtf8(s.artist) << '\t' << text::toUtf8(s.title)
      << (s.custom ? "\tpropia" : "") << '\n';
  // Las antiguas que aún no se han encontrado en ninguna playlist se conservan.
  for (const auto& [name, c] : g_legacyByName) {
    auto sep = name.find(L'\x1f');
    f << toFile(c) << "\t-\t" << text::toUtf8(name.substr(0, sep)) << '\t' << text::toUtf8(name.substr(sep + 1)) << '\n';
  }
}
}  // namespace

const char* modeName(Mode m) {
  static const char* names[] = {"Menus", "Carreras", "Drift", "Drag", "Mundo libre", "Cargando"};
  return names[int(m)];
}

std::string contextsText(Contexts c) {
  if (c == kNever) return "Nunca";
  if (c == kAll) return "Todas";
  std::string out;
  for (int i = 0; i < kModeCount; ++i)
    if (c & (1u << i)) out += (out.empty() ? "" : ", ") + std::string(modeName(Mode(i)));
  return out;
}

bool parseContexts(const std::string& s, Contexts& out) { return fromFile(s, out, false); }
unsigned revision() { return g_revision; }

void load() {
  std::lock_guard lock(g_mutex);
  g_songs.clear();
  g_legacyByName.clear();
  std::ifstream f(filePath(), std::ios::binary);
  std::string line;
  while (std::getline(f, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line.empty() || line[0] == '#') continue;
    std::vector<std::string> cols;
    std::istringstream ss(line);
    std::string col;
    while (std::getline(ss, col, '\t')) cols.push_back(col);
    Contexts c;
    if (cols.size() == 3 && fromFile(cols[0], c)) {  // formato v1: categoria, artista, titulo
      g_legacyByName[nameKey(fromUtf8(cols[1]), fromUtf8(cols[2]))] = c;
    } else if (cols.size() >= 4 && fromFile(cols[0], c, false)) {
      if (cols[1] == "-") {
        g_legacyByName[nameKey(fromUtf8(cols[2]), fromUtf8(cols[3]))] = c;
        continue;
      }
      Song s;
      s.key = cols[1];
      auto colon = s.key.find(':');
      s.service = s.key.substr(0, colon);
      s.id = colon == std::string::npos ? "" : s.key.substr(colon + 1);
      s.artist = fromUtf8(cols[2]);
      s.title = fromUtf8(cols[3]);
      s.contexts = s.playlistContexts = c;
      s.custom = cols.size() >= 5 && cols[4] == "propia";
      g_songs[s.key] = s;
    }
  }
  log::write("Custom Trax: " + std::to_string(g_songs.size()) + " canciones guardadas, " +
             std::to_string(g_legacyByName.size()) + " clasificaciones antiguas.");
}

void setPlaylists(std::vector<Song> songs) {
  std::lock_guard lock(g_mutex);
  for (auto& [key, s] : g_songs) s.inPlaylist = false;
  int added = 0, order = 0;
  for (auto& s : songs) {
    if (s.id.empty() || s.title.empty()) continue;
    s.key = s.service + ":" + s.id;
    auto it = g_songs.find(s.key);
    if (it != g_songs.end() && it->second.inPlaylist) {  // repetida en otra playlist: suma sus contextos
      it->second.playlistContexts |= s.playlistContexts;
      if (!it->second.custom) it->second.contexts = it->second.playlistContexts;
      continue;
    }
    s.order = order++;
    if (it != g_songs.end()) {
      s.custom = it->second.custom;
      s.contexts = s.custom ? it->second.contexts : s.playlistContexts;
    } else {
      auto legacy = g_legacyByName.find(nameKey(s.artist, s.title));
      if (legacy != g_legacyByName.end()) {  // clasificada a mano en versiones antiguas
        s.contexts = legacy->second;
        s.custom = true;
        g_legacyByName.erase(legacy);
      } else {
        s.contexts = s.playlistContexts;
      }
      ++added;
    }
    s.inPlaylist = true;
    g_songs[s.key] = s;
  }
  saveLocked();
  log::write("Custom Trax: " + std::to_string(songs.size()) + " canciones en las playlists (" +
             std::to_string(added) + " nuevas).");
}

bool find(const TrackInfo& t, Song& out) {
  std::lock_guard lock(g_mutex);
  if (!t.id.empty()) {
    auto it = g_songs.find(t.service + ":" + t.id);
    if (it != g_songs.end() && it->second.inPlaylist) {
      out = it->second;
      return true;
    }
  }
  if (t.title.empty()) return false;
  std::wstring name = nameKey(t.artist, t.title);
  for (const auto& [key, s] : g_songs)
    if (s.inPlaylist && s.service == t.service && nameKey(s.artist, s.title) == name) {
      out = s;
      return true;
    }
  // Algunos reproductores informan solo el primer artista: probar solo con el título.
  std::wstring title = t.title;
  CharLowerBuffW(title.data(), (DWORD)title.size());
  for (const auto& [key, s] : g_songs) {
    std::wstring st = s.title;
    CharLowerBuffW(st.data(), (DWORD)st.size());
    if (s.inPlaylist && s.service == t.service && st == title) {
      out = s;
      return true;
    }
  }
  return false;
}

bool allowed(Contexts c, Mode mode) {
  if (mode == Mode::Other) return true;
  return (c & bit(mode)) != 0;
}

void setContexts(const std::string& key, Contexts c) { setContexts(std::vector<std::string>{key}, c); }

void setContexts(const std::vector<std::string>& keys, Contexts c) {
  std::lock_guard lock(g_mutex);
  int n = 0;
  for (const auto& key : keys) {
    auto it = g_songs.find(key);
    if (it == g_songs.end()) continue;
    it->second.contexts = c;
    it->second.custom = true;
    if (++n == 1 && keys.size() == 1)
      log::write("Clasificada (" + toFile(c) + "): " + text::toUtf8(it->second.artist) + " - " +
                 text::toUtf8(it->second.title));
  }
  if (keys.size() > 1) log::write(std::to_string(n) + " canciones clasificadas como " + toFile(c));
  saveLocked();
}

void changeContexts(const std::vector<std::string>& keys, Contexts add, Contexts remove) {
  std::lock_guard lock(g_mutex);
  for (const auto& key : keys) {
    auto it = g_songs.find(key);
    if (it == g_songs.end()) continue;
    it->second.contexts = Contexts((it->second.contexts | add) & ~remove);
    it->second.custom = true;
  }
  saveLocked();
  log::write(std::to_string(keys.size()) + " canciones: +" + toFile(add) + " -" + toFile(remove));
}

void addToAll(Contexts c) {
  std::lock_guard lock(g_mutex);
  int n = 0;
  for (auto& [key, s] : g_songs)
    if (s.inPlaylist && (s.contexts | c) != s.contexts) {
      s.contexts |= c;
      s.custom = true;
      ++n;
    }
  saveLocked();
  log::write("Anadido " + toFile(c) + " a " + std::to_string(n) + " canciones.");
}

void resetToPlaylist(const std::vector<std::string>& keys) {
  std::lock_guard lock(g_mutex);
  for (const auto& key : keys) {
    auto it = g_songs.find(key);
    if (it == g_songs.end()) continue;
    it->second.custom = false;
    it->second.contexts = it->second.playlistContexts;
  }
  saveLocked();
  log::write(std::to_string(keys.size()) + " canciones vuelven a seguir a su playlist.");
}

std::vector<Song> snapshot() {
  std::lock_guard lock(g_mutex);
  std::vector<Song> out;
  for (const auto& [key, s] : g_songs)
    if (s.inPlaylist) out.push_back(s);
  std::sort(out.begin(), out.end(), [](const Song& a, const Song& b) {
    return nameKey(a.artist, a.title) < nameKey(b.artist, b.title);
  });
  return out;
}

size_t availableCount() {
  std::lock_guard lock(g_mutex);
  size_t n = 0;
  for (const auto& [key, s] : g_songs) n += s.inPlaylist;
  return n;
}
std::vector<Song> playable(Mode mode) {
  std::lock_guard lock(g_mutex);
  std::vector<Song> out;
  for (const auto& [key, s] : g_songs)
    if (s.inPlaylist && allowed(s.contexts, mode)) out.push_back(s);
  std::sort(out.begin(), out.end(), [](const Song& a, const Song& b) { return a.order < b.order; });
  return out;
}
}  // namespace nmp::library
