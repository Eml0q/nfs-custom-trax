#include "config.h"
#include <cstdio>
#include <string>
#include "log.h"
#include "text.h"

namespace nmp::config {
namespace {
HMODULE g_module = nullptr;
Settings g_settings;

const wchar_t* kKeyNames[kActionCount] = {L"Menus", L"Carreras", L"Todas", L"Nunca", L"Siguiente", L"MenuCustomTrax"};

const char* kDefaultIni =
    "; NFS Music Player - configuracion\r\n"
    "; Teclas: nombre de tecla (F1-F12, A-Z, 0-9, NUMPAD0-NUMPAD9) o codigo virtual en hex (0x74).\r\n"
    "[Teclas]\r\n"
    "Menus=F5      ; la cancion actual solo suena en menus\r\n"
    "Carreras=F6   ; solo suena en carreras (normales, drift, drag) y mundo libre\r\n"
    "Todas=F7      ; suena en todas partes\r\n"
    "Nunca=F8      ; no suena nunca dentro del juego\r\n"
    "Siguiente=F9  ; pasar a otra cancion\r\n"
    "MenuCustomTrax=F10 ; abrir/cerrar el menu Custom Trax\r\n"
    "\r\n"
    "[Reproduccion]\r\n"
    "Aleatorio=1           ; 1 = orden aleatorio, 0 = orden de la playlist\r\n"
    "CancionesNuevas=menus,carreras,libre ; si la extension no indica contextos: todas, nunca o lista (menus,carreras,drift,drag,libre)\r\n"
    "PausarConElJuego=1    ; pausar la musica en la pausa del juego, cargas y videos\r\n"
    "Interrupciones=bajar  ; dialogos de carrera, tiendas y mensajes: bajar (volumen) o pausar\r\n"
    "VolumenInterrupciones=25 ; volumen en % durante las interrupciones\r\n"
    "EATraxSinExtension=1  ; si la extension del navegador no esta conectada, suena el EA Trax original\r\n"
    "\r\n"
    "[Menu]\r\n"
    "CustomTrax=1          ; 0 desactiva el menu superpuesto (F10) (por si choca con otro mod grafico)\r\n"
    "PantallaNativa=1      ; CUSTOM TRAX en Opciones abre una pantalla igual que la del EA Trax\r\n"
    "\r\n"
    "[Navegador]\r\n"
    "Extension=1           ; aceptar la extension NFS Custom Trax (Spotify, YouTube Music, TIDAL)\r\n"
    "Puerto=26541          ; debe coincidir con el de la extension\r\n";

int parseKey(std::wstring s) {
  // Quitar comentarios y espacios.
  if (auto p = s.find(L';'); p != std::wstring::npos) s.erase(p);
  while (!s.empty() && iswspace(s.back())) s.pop_back();
  while (!s.empty() && iswspace(s.front())) s.erase(s.begin());
  for (auto& c : s) c = towupper(c);
  if (s.empty()) return 0;
  if (s.size() > 2 && s[0] == L'0' && s[1] == L'X') return (int)wcstol(s.c_str(), nullptr, 16);
  if (s[0] == L'F' && s.size() <= 3) {
    int n = _wtoi(s.c_str() + 1);
    if (n >= 1 && n <= 24) return VK_F1 + n - 1;
  }
  if (s.rfind(L"NUMPAD", 0) == 0 && s.size() == 7 && iswdigit(s[6])) return VK_NUMPAD0 + (s[6] - L'0');
  if (s.size() == 1 && (iswalnum(s[0]))) return (int)s[0];
  return 0;
}
}  // namespace

void setModule(HMODULE module) { g_module = module; }

std::filesystem::path modDir() {
  wchar_t path[MAX_PATH]{};
  GetModuleFileNameW(g_module, path, MAX_PATH);
  return std::filesystem::path(path).parent_path();
}

void load() {
  auto ini = modDir() / L"NFSMusicPlayer.ini";
  if (!std::filesystem::exists(ini)) {
    if (FILE* f = _wfopen(ini.c_str(), L"wb")) {
      std::fputs(kDefaultIni, f);
      std::fclose(f);
      log::write("Creado NFSMusicPlayer.ini con la configuracion por defecto.");
    }
  }
  for (int i = 0; i < kActionCount; ++i) {
    wchar_t buf[64]{};
    GetPrivateProfileStringW(L"Teclas", kKeyNames[i], L"", buf, 64, ini.c_str());
    if (int vk = parseKey(buf)) g_settings.keys[i] = vk;
  }
  auto readInt = [&](const wchar_t* key, int def) {
    return (int)GetPrivateProfileIntW(L"Reproduccion", key, def, ini.c_str());
  };
  auto readStr = [&](const wchar_t* section, const wchar_t* key, const wchar_t* def) {
    wchar_t buf[128]{};
    GetPrivateProfileStringW(section, key, def, buf, 128, ini.c_str());
    std::wstring v = buf;
    if (auto p = v.find(L';'); p != std::wstring::npos) v.erase(p);
    while (!v.empty() && iswspace(v.back())) v.pop_back();
    return v;
  };
  g_settings.shuffle = readInt(L"Aleatorio", 1) != 0;
  {
    library::Contexts c;
    if (library::parseContexts(text::toUtf8(readStr(L"Reproduccion", L"CancionesNuevas", L"menus,carreras,libre")), c))
      g_settings.defaultContexts = c;
  }
  g_settings.pauseWithGame = readInt(L"PausarConElJuego", 1) != 0;
  g_settings.duckInterruptions = _wcsnicmp(readStr(L"Reproduccion", L"Interrupciones", L"bajar").c_str(), L"pausar", 6) != 0;
  g_settings.duckLevel = readInt(L"VolumenInterrupciones", 25) / 100.0f;
  // EATraxSinReproductor es el nombre antiguo (v0.7).
  g_settings.eaTraxFallback = readInt(L"EATraxSinExtension", readInt(L"EATraxSinReproductor", 1)) != 0;
  g_settings.overlay = GetPrivateProfileIntW(L"Menu", L"CustomTrax", 1, ini.c_str()) != 0;
  g_settings.nativeScreen = GetPrivateProfileIntW(L"Menu", L"PantallaNativa", 1, ini.c_str()) != 0;
  g_settings.browser = GetPrivateProfileIntW(L"Navegador", L"Extension", 1, ini.c_str()) != 0;
  g_settings.port = (int)GetPrivateProfileIntW(L"Navegador", L"Puerto", 26541, ini.c_str());
  log::write("Configuracion cargada (canciones nuevas: " + library::contextsText(g_settings.defaultContexts) +
             ", aleatorio " + (g_settings.shuffle ? "si" : "no") + ").");
}

const Settings& get() { return g_settings; }

const char* actionName(Action a) {
  static const char* names[] = {"Menus", "Carreras", "Todas", "Nunca", "Siguiente", "MenuCustomTrax"};
  return names[a];
}
}  // namespace nmp::config
