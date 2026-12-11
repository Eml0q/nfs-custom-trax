// Servidor WebSocket mínimo (RFC 6455) para hablar con la extensión del navegador.
// Solo escucha en 127.0.0.1 y solo acepta conexiones que vienen de una extensión
// (cabecera Origin chrome-extension:// o moz-extension://), así ninguna página web puede controlar el mod.
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <bcrypt.h>

#include "media/browser.h"

#include <algorithm>
#include <cstring>
#include <atomic>
#include <deque>
#include <mutex>
#include <random>
#include <unordered_map>

#include <nlohmann/json.hpp>

#include "config.h"
#include "log.h"
#include "text.h"

using json = nlohmann::json;

namespace nmp::browser {
namespace {
constexpr int kDefaultPort = 26541;
constexpr DWORD kStateTimeoutMs = 6000;  // sin noticias de la pestaña durante este tiempo = inactiva

std::mutex g_mutex;  // protege todo lo de abajo
SOCKET g_client = INVALID_SOCKET;
bool g_tabOpen = false;
DWORD g_lastState = 0;
TrackInfo g_track;
std::string g_trackId;
std::uint32_t g_seq = 0;
std::vector<Item> g_playlist;
std::unordered_map<std::string, TrackInfo> g_seenById;  // nombres tal como los informa el reproductor
std::deque<std::string> g_recent;                       // últimas canciones elegidas, para no repetir
std::string g_browserExe = "chrome.exe";

std::mutex g_sendMutex;

std::wstring fromUtf8(const std::string& s) {
  if (s.empty()) return {};
  int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
  std::wstring out(len, L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), out.data(), len);
  return out;
}

std::string str(const json& j, const char* key) {
  auto it = j.find(key);
  return (it != j.end() && it->is_string()) ? it->get<std::string>() : std::string();
}

// ---------- utilidades WebSocket ----------
std::string base64(const unsigned char* data, size_t len) {
  static const char* t = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string out;
  for (size_t i = 0; i < len; i += 3) {
    unsigned v = data[i] << 16 | (i + 1 < len ? data[i + 1] << 8 : 0) | (i + 2 < len ? data[i + 2] : 0);
    out += t[(v >> 18) & 63];
    out += t[(v >> 12) & 63];
    out += i + 1 < len ? t[(v >> 6) & 63] : '=';
    out += i + 2 < len ? t[v & 63] : '=';
  }
  return out;
}

bool sha1(const std::string& in, unsigned char out[20]) {
  BCRYPT_ALG_HANDLE alg = nullptr;
  if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA1_ALGORITHM, nullptr, 0) != 0) return false;
  bool ok = BCryptHash(alg, nullptr, 0, (PUCHAR)in.data(), (ULONG)in.size(), out, 20) == 0;
  BCryptCloseAlgorithmProvider(alg, 0);
  return ok;
}

bool recvAll(SOCKET s, char* buf, int len) {
  while (len > 0) {
    int n = recv(s, buf, len, 0);
    if (n <= 0) return false;
    buf += n;
    len -= n;
  }
  return true;
}

bool sendAll(SOCKET s, const char* buf, int len) {
  while (len > 0) {
    int n = ::send(s, buf, len, 0);
    if (n <= 0) return false;
    buf += n;
    len -= n;
  }
  return true;
}

bool sendFrame(SOCKET s, int opcode, const std::string& payload) {
  std::string frame;
  frame += (char)(0x80 | opcode);
  size_t n = payload.size();
  if (n < 126) {
    frame += (char)n;
  } else if (n < 65536) {
    frame += (char)126;
    frame += (char)(n >> 8);
    frame += (char)(n & 0xFF);
  } else {
    frame += (char)127;
    for (int i = 7; i >= 0; --i) frame += (char)((unsigned long long)n >> (8 * i) & 0xFF);
  }
  frame += payload;
  std::lock_guard lock(g_sendMutex);
  return sendAll(s, frame.data(), (int)frame.size());
}

// Lee un mensaje completo (une fragmentos). Devuelve false si la conexión se cerró.
bool readMessage(SOCKET s, std::string& out) {
  out.clear();
  for (;;) {
    unsigned char h[2];
    if (!recvAll(s, (char*)h, 2)) return false;
    bool fin = h[0] & 0x80;
    int opcode = h[0] & 0x0F;
    bool masked = h[1] & 0x80;
    unsigned long long len = h[1] & 0x7F;
    if (len == 126) {
      unsigned char e[2];
      if (!recvAll(s, (char*)e, 2)) return false;
      len = e[0] << 8 | e[1];
    } else if (len == 127) {
      unsigned char e[8];
      if (!recvAll(s, (char*)e, 8)) return false;
      len = 0;
      for (int i = 0; i < 8; ++i) len = len << 8 | e[i];
    }
    if (len > 8 * 1024 * 1024) return false;  // nada razonable ocupa tanto
    unsigned char mask[4]{};
    if (masked && !recvAll(s, (char*)mask, 4)) return false;
    std::string payload((size_t)len, '\0');
    if (len && !recvAll(s, payload.data(), (int)len)) return false;
    if (masked)
      for (size_t i = 0; i < payload.size(); ++i) payload[i] ^= mask[i % 4];

    if (opcode == 0x8) {  // cerrar
      sendFrame(s, 0x8, "");
      return false;
    }
    if (opcode == 0x9) {  // ping
      sendFrame(s, 0xA, payload);
      continue;
    }
    if (opcode == 0xA) continue;  // pong
    out += payload;
    if (fin) return true;
  }
}

std::string header(const std::string& request, const char* name) {
  std::string lower = request;
  std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return (char)tolower(c); });
  std::string key = std::string("\r\n") + name + ":";
  auto p = lower.find(key);
  if (p == std::string::npos) return {};
  p += key.size();
  auto e = request.find("\r\n", p);
  std::string v = request.substr(p, e - p);
  while (!v.empty() && v.front() == ' ') v.erase(v.begin());
  while (!v.empty() && (v.back() == ' ' || v.back() == '\r')) v.pop_back();
  return v;
}

bool handshake(SOCKET s) {
  std::string req;
  char buf[1024];
  while (req.find("\r\n\r\n") == std::string::npos) {
    int n = recv(s, buf, sizeof(buf), 0);
    if (n <= 0 || req.size() > 16384) return false;
    req.append(buf, n);
  }
  std::string origin = header(req, "origin");
  if (origin.rfind("chrome-extension://", 0) != 0 && origin.rfind("moz-extension://", 0) != 0) {
    log::write("Navegador: conexion rechazada (origen '" + origin + "' no es una extension).");
    const char* deny = "HTTP/1.1 403 Forbidden\r\nContent-Length: 0\r\n\r\n";
    sendAll(s, deny, (int)strlen(deny));
    return false;
  }
  std::string key = header(req, "sec-websocket-key");
  unsigned char digest[20];
  if (key.empty() || !sha1(key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11", digest)) return false;
  std::string resp =
      "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
      "Sec-WebSocket-Accept: " + base64(digest, 20) + "\r\n\r\n";
  if (!sendAll(s, resp.data(), (int)resp.size())) return false;
  log::write("Navegador: extension conectada (" + origin + ").");
  return true;
}

// ---------- mensajes ----------
void sendJson(const json& j) {
  SOCKET s;
  {
    std::lock_guard lock(g_mutex);
    s = g_client;
  }
  if (s != INVALID_SOCKET) sendFrame(s, 0x1, j.dump());
}

void onMessage(const std::string& text) {
  json j = json::parse(text, nullptr, false);
  if (!j.is_object()) return;
  std::string type = str(j, "type");

  if (type == "hello") {
    std::lock_guard lock(g_mutex);
    if (auto exe = str(j, "browser"); !exe.empty()) g_browserExe = exe;
    log::write("Navegador: " + g_browserExe + ", extension " + str(j, "version"));
  } else if (type == "state") {
    TrackInfo t;
    t.title = fromUtf8(str(j, "title"));
    t.artist = fromUtf8(str(j, "artist"));
    t.album = fromUtf8(str(j, "album"));
    t.playing = j.value("playing", false);
    std::string id = str(j, "id");
    bool changed = false;
    {
      std::lock_guard lock(g_mutex);
      t.appId = fromUtf8(g_browserExe);
      g_tabOpen = j.value("tabOpen", false);
      g_lastState = GetTickCount();
      changed = !t.empty() && !t.sameSong(g_track);
      if (changed) ++g_seq;
      if (!id.empty() && !t.empty()) g_seenById[id] = t;
      g_track = t;
      g_trackId = id;
    }
    if (changed) {
      library::remember(t);
      log::write("Cancion (navegador): " + text::toUtf8(t.artist) + " - " + text::toUtf8(t.title));
    }
  } else if (type == "playlist") {
    std::vector<Item> items;
    if (auto it = j.find("tracks"); it != j.end() && it->is_array()) {
      for (const auto& e : *it) {
        if (!e.is_object()) continue;
        Item item{str(e, "id"), fromUtf8(str(e, "artist")), fromUtf8(str(e, "title"))};
        if (!item.id.empty() && !item.title.empty()) items.push_back(std::move(item));
      }
    }
    size_t count = items.size();
    for (const auto& item : items) {
      TrackInfo t;
      t.artist = item.artist;
      t.title = item.title;
      library::remember(t);  // aparecen en Custom Trax sin tener que explorar la playlist
    }
    {
      std::lock_guard lock(g_mutex);
      g_playlist = std::move(items);
    }
    log::write("Navegador: playlist con " + std::to_string(count) + " canciones.");
  } else if (type == "log") {
    log::write("Extension: " + str(j, "text"));
  }
}

void serveClient(SOCKET s) {
  {
    std::lock_guard lock(g_mutex);
    // La nueva conexión sustituye a la vieja (su hilo verá el cierre y cerrará su socket).
    if (g_client != INVALID_SOCKET) shutdown(g_client, SD_BOTH);
    g_client = s;
  }
  sendJson({{"type", "hello"}, {"mod", "NFS Music Player"}});
  std::string msg;
  while (readMessage(s, msg)) onMessage(msg);
  std::lock_guard lock(g_mutex);
  if (g_client == s) {
    g_client = INVALID_SOCKET;
    g_tabOpen = false;
    log::write("Navegador: extension desconectada.");
  }
  closesocket(s);
}

DWORD WINAPI clientThread(LPVOID param) {
  SOCKET s = (SOCKET)(UINT_PTR)param;
  DWORD timeout = 5000;  // el saludo debe llegar enseguida
  setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char*)&timeout, sizeof(timeout));
  if (!handshake(s)) {
    closesocket(s);
    return 0;
  }
  timeout = 20000;  // la extensión envía su estado cada 2 s: 20 s sin nada = conexión muerta
  setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char*)&timeout, sizeof(timeout));
  serveClient(s);
  return 0;
}

DWORD WINAPI listenThread(LPVOID param) {
  int port = (int)(INT_PTR)param;
  WSADATA wsa;
  if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) return 0;
  SOCKET listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_port = htons((u_short)port);
  addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  if (listener == INVALID_SOCKET || bind(listener, (sockaddr*)&addr, sizeof(addr)) != 0 ||
      listen(listener, 4) != 0) {
    log::write("Navegador: no se pudo abrir el puerto " + std::to_string(port) + " (error " +
               std::to_string(WSAGetLastError()) + ").");
    return 0;
  }
  log::write("Navegador: esperando la extension en 127.0.0.1:" + std::to_string(port));
  for (;;) {
    SOCKET s = accept(listener, nullptr, nullptr);
    if (s == INVALID_SOCKET) {
      Sleep(500);
      continue;
    }
    if (HANDLE h = CreateThread(nullptr, 0, clientThread, (LPVOID)(UINT_PTR)s, 0, nullptr)) CloseHandle(h);
    else closesocket(s);
  }
}
}  // namespace

void start() {
  auto ini = config::modDir() / L"NFSMusicPlayer.ini";
  if (GetPrivateProfileIntW(L"Navegador", L"Extension", 1, ini.c_str()) == 0) {
    log::write("Navegador: desactivado en NFSMusicPlayer.ini.");
    return;
  }
  int port = (int)GetPrivateProfileIntW(L"Navegador", L"Puerto", kDefaultPort, ini.c_str());
  if (HANDLE h = CreateThread(nullptr, 0, listenThread, (LPVOID)(INT_PTR)port, 0, nullptr)) CloseHandle(h);
}

bool active() {
  std::lock_guard lock(g_mutex);
  return g_client != INVALID_SOCKET && g_tabOpen && GetTickCount() - g_lastState < kStateTimeoutMs;
}

std::uint32_t current(TrackInfo& out) {
  std::lock_guard lock(g_mutex);
  out = g_track;
  return g_seq;
}

std::vector<Item> playlist() {
  std::lock_guard lock(g_mutex);
  return g_playlist;
}

void play() { sendJson({{"cmd", "play"}}); }
void pause() { sendJson({{"cmd", "pause"}}); }
void next() { sendJson({{"cmd", "next"}}); }

bool playAllowed(library::Mode mode) {
  std::vector<Item> candidates;
  {
    std::lock_guard lock(g_mutex);
    for (const auto& item : g_playlist) {
      if (item.id == g_trackId) continue;
      TrackInfo t;
      // Si ya sonó, usar el nombre tal como lo informó el reproductor (es el que se clasificó).
      if (auto it = g_seenById.find(item.id); it != g_seenById.end()) t = it->second;
      else {
        t.artist = item.artist;
        t.title = item.title;
      }
      if (library::allowed(library::get(t), mode)) candidates.push_back(item);
    }
    if (candidates.empty()) return false;
    // Evitar repetir las últimas elegidas mientras haya otras.
    std::vector<Item> fresh;
    for (const auto& c : candidates)
      if (std::find(g_recent.begin(), g_recent.end(), c.id) == g_recent.end()) fresh.push_back(c);
    if (!fresh.empty()) candidates.swap(fresh);
  }
  static std::mt19937 rng{GetTickCount()};
  const Item& pick = candidates[std::uniform_int_distribution<size_t>(0, candidates.size() - 1)(rng)];
  {
    std::lock_guard lock(g_mutex);
    g_recent.push_back(pick.id);
    size_t keep = std::max<size_t>(1, std::min<size_t>(10, g_playlist.size() / 2));
    while (g_recent.size() > keep) g_recent.pop_front();
  }
  log::write("Navegador: reproducir directamente " + text::toUtf8(pick.artist) + " - " + text::toUtf8(pick.title));
  sendJson({{"cmd", "playTrack"}, {"id", pick.id}});
  return true;
}
}  // namespace nmp::browser
