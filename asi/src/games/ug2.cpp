// NFS Underground 2 (speed2.exe v1.2).
// Direcciones tomadas de ECM - External Custom Music (MIT, (c) 2022 BttrDrgn):
// https://github.com/VelocityCL/ecm
#include "games/ug2.h"
#include "games/ug2_menu.h"

#include <windows.h>
#include <cstdint>
#include <iterator>
#include <string>

#include <atomic>

#include "config.h"
#include "library.h"
#include "log.h"
#include "memory.h"
#include "overlay/overlay.h"
#include "player.h"
#include "text.h"

namespace nmp::ug2 {
namespace {
constexpr std::uintptr_t kGameFlowState = 0x008654A4;  // TheGameFlowManager.CurrentState (int)
constexpr std::uintptr_t kMusicVolumeFE = 0x0083AA30;  // float, volumen de música en menús
constexpr std::uintptr_t kMusicVolumeIG = 0x0083AA34;  // float, volumen de música en carrera

constexpr std::uintptr_t kMainLoopTickerCall = 0x005811E4;  // `call bGetTicker` en el bucle principal
constexpr std::uintptr_t kGetTicker = 0x0043BDF0;           // bGetTicker()
constexpr std::uintptr_t kSummonChyron = 0x004AC950;        // aviso de canción del EA Trax
constexpr std::uintptr_t kIsPackagePushed = 0x0052CF60;     // bool(const char* package)
constexpr std::uintptr_t kPushPackage = 0x00555F50;         // void(int, const char*, int, int, int)
constexpr std::uintptr_t kFindPackage = 0x0051BD10;         // void*(const char* package)
constexpr std::uintptr_t kChyronSetText = 0x004AC880;       // __thiscall (chyron, title, artist, album)

// Pantallas del juego (nombres sacados de speed2.exe y de nfsu2-re).
// Pausan la música: menú de pausa, mapa y vídeos.
const char* const kPauseScreens[] = {"UI_Pause.fng", "UI_PauseOptions.fng", "UI_PauseOptionsMain.fng",
                                     "UI_InGame_WorldMap.fng", "IG_PlayMovie.fng"};
// Interrupciones: bajan el volumen (o pausan, según el .ini). Diálogos al aceptar carreras o entrar a
// tiendas en el mundo libre, y mensajes.
const char* const kInterruptScreens[] = {"UI_EngageRaceDialog.fng", "UI_EngageEventDialog.fng",
                                         "UI_EngageShopDialog.fng", "UI_EngageMessageDialog.fng",
                                         "UI_SMS_Mailbox.fng"};
// Tipo de carrera según el marcador (HUD) que hay en pantalla. Sin ninguno = mundo libre.
const char* const kHudDrift = "HUD_Drift.fng";
const char* const kHudDrag = "HUD_Drag.fng";
const char* const kRaceHuds[] = {"HUD_SingleRace.fng", "HUD_Short_Track.fng"};

FlowState currentState() {
  return static_cast<FlowState>(*reinterpret_cast<volatile int*>(kGameFlowState));
}

// Muestra el aviso de canción del juego. Solo desde el hilo del juego.
void showChyron(const std::string& title, const std::string& artist, const std::string& album) {
  const char* package = currentState() == FlowState::InFrontend ? "Chyron_FE.fng" : "Chyron_IG.fng";
  using IsPushedFn = bool(__cdecl*)(const char*);
  using PushFn = void(__cdecl*)(int, const char*, int, int, int);
  using FindFn = void*(__cdecl*)(const char*);
  using SetTextFn = void(__thiscall*)(void*, const char*, const char*, const char*);

  if (!reinterpret_cast<IsPushedFn>(kIsPackagePushed)(package))
    reinterpret_cast<PushFn>(kPushPackage)(14, package, 0, 0, 0);
  if (void* chyron = reinterpret_cast<FindFn>(kFindPackage)(package))
    reinterpret_cast<SetTextFn>(kChyronSetText)(chyron, title.c_str(), artist.c_str(), album.c_str());
}

bool anyPushed(const char* const* screens, size_t count) {
  using IsPushedFn = bool(__cdecl*)(const char*);
  for (size_t i = 0; i < count; ++i)
    if (reinterpret_cast<IsPushedFn>(kIsPackagePushed)(screens[i])) return true;
  return false;
}

bool isLoading(FlowState s) {
  return s == FlowState::LoadingFrontend || s == FlowState::UnloadingFrontend || s == FlowState::LoadingRegion ||
         s == FlowState::LoadingTrack || s == FlowState::UnloadingTrack || s == FlowState::UnloadingRegion;
}

bool pushed(const char* screen) {
  return reinterpret_cast<bool(__cdecl*)(const char*)>(kIsPackagePushed)(screen);
}

// Qué debe hacer la música ahora mismo; lo aplica la cola (player) en su hilo.
void updateHold(FlowState state) {
  const auto& cfg = config::get();
  player::Hold hold = player::Hold::None;
  if (cfg.pauseWithGame) {
    if (isLoading(state)) {
      hold = player::Hold::Pause;
    } else if (state == FlowState::Racing || state == FlowState::InFrontend) {
      if (anyPushed(kPauseScreens, std::size(kPauseScreens)))
        hold = player::Hold::Pause;
      else if (anyPushed(kInterruptScreens, std::size(kInterruptScreens)))
        hold = cfg.duckInterruptions ? player::Hold::Duck : player::Hold::Pause;
    }
  }
  player::setHold(hold);
}

// Dónde está el jugador. Se calcula en el hilo del juego (las listas de pantallas no se pueden leer desde
// otro hilo) y lo lee la cola. Dentro de "Racing" el tipo se deduce del marcador en pantalla; un cambio
// tiene que durar 1,5 s para contar (al empezar una carrera el marcador tarda un poco en salir).
std::atomic<int> g_mode{(int)library::Mode::Other};
library::Mode g_candidate = library::Mode::Other;
DWORD g_candidateSince = 0;
std::string g_lastHudLog;

library::Mode detectMode(FlowState state) {
  if (state == FlowState::InFrontend) return library::Mode::Menus;
  if (state != FlowState::Racing) return library::Mode::Other;
  bool drift = pushed(kHudDrift), drag = pushed(kHudDrag), race = anyPushed(kRaceHuds, std::size(kRaceHuds));
  std::string hud = std::string(drift ? "Drift " : "") + (drag ? "Drag " : "") + (race ? "Carrera " : "");
  if (hud != g_lastHudLog) {  // diagnóstico para comprobar la detección en el PC del jugador
    g_lastHudLog = hud;
    log::write("Marcador en pantalla: " + (hud.empty() ? std::string("ninguno (mundo libre)") : hud));
  }
  if (drift) return library::Mode::Drift;
  if (drag) return library::Mode::Drag;
  if (race) return library::Mode::Race;
  return library::Mode::FreeRoam;
}

void updateMode(FlowState state) {
  library::Mode m = detectMode(state);
  DWORD now = GetTickCount();
  if (m != g_candidate) {
    g_candidate = m;
    g_candidateSince = now;
  }
  bool immediate = m == library::Mode::Other || m == library::Mode::Menus ||
                   (library::Mode)g_mode.load() == library::Mode::Other;
  if ((int)m != g_mode && (immediate || now - g_candidateSince >= 1500)) {
    g_mode = (int)m;
    if (m != library::Mode::Other) log::write(std::string("Modo de musica: ") + library::modeName(m));
  }
}

// EA Trax original: se silencia mientras la extensión lleva la música; si no, vuelve a sonar.
float g_savedVolFE = -1.0f, g_savedVolIG = -1.0f;
std::uint8_t g_chyronOriginalByte = 0;
bool g_eaTraxSilenced = false;

void setEaTraxSilenced(bool silenced) {
  auto& fe = *reinterpret_cast<volatile float*>(kMusicVolumeFE);
  auto& ig = *reinterpret_cast<volatile float*>(kMusicVolumeIG);
  if (silenced) {
    // Guardar el volumen del jugador (también si lo cambia en Opciones mientras está silenciado).
    if (fe != 0.0f) g_savedVolFE = fe;
    if (ig != 0.0f) g_savedVolIG = ig;
    fe = 0.0f;
    ig = 0.0f;
  }
  if (silenced == g_eaTraxSilenced) return;
  g_eaTraxSilenced = silenced;
  if (!silenced) {
    if (g_savedVolFE >= 0) fe = g_savedVolFE;
    if (g_savedVolIG >= 0) ig = g_savedVolIG;
  }
  // Aviso de canción del EA Trax: anulado mientras usamos el nuestro.
  const std::uint8_t ret = 0xC3;
  mem::patch(kSummonChyron, silenced ? &ret : &g_chyronOriginalByte, 1);
  log::write(silenced ? "EA Trax silenciado (la extension lleva la musica)." : "Sin extension: suena el EA Trax.");
}

std::uint32_t g_shownSeq = 0;
FlowState g_lastState = FlowState::None;
bool g_keyDown[config::kActionCount] = {};
DWORD g_startTick = 0;

bool gameHasFocus() {
  DWORD pid = 0;
  GetWindowThreadProcessId(GetForegroundWindow(), &pid);
  return pid == GetCurrentProcessId();
}

void showSong(const library::Song& s, const std::string& thirdLine) {
  showChyron(text::toGameText(s.title), text::toGameText(s.artist), thirdLine);
}

// Teclas para clasificar la canción actual o pasar a otra.
void handleKeys() {
  const auto& cfg = config::get();
  bool focus = gameHasFocus();
  for (int i = 0; i < config::kActionCount; ++i) {
    bool down = focus && (GetAsyncKeyState(cfg.keys[i]) & 0x8000) != 0;
    bool pressed = down && !g_keyDown[i];
    g_keyDown[i] = down;
    if (!pressed) continue;

    if (i == config::kMenu) {
      if (cfg.overlay) overlay::toggle();
      continue;
    }
    if (i == config::kNext) {
      player::skip();
      continue;
    }
    library::Song song;
    bool has = false;
    player::nowPlaying(song, has);
    if (!has) continue;
    using library::bit;
    using library::Mode;
    library::Contexts c = i == config::kMenus   ? bit(Mode::Menus)
                          : i == config::kRaces ? library::Contexts(bit(Mode::Race) | bit(Mode::Drift) | bit(Mode::Drag) |
                                                                    bit(Mode::FreeRoam))
                          : i == config::kAll   ? library::kAll
                                                : library::kNever;
    library::setContexts(song.key, c);
    showSong(song, "Custom Trax: " + library::contextsText(c));
    // Si ya no toca aquí, la cola la cambia sola (ve el cambio de clasificación).
  }
}

// Se ejecuta una vez por fotograma en el hilo del juego.
void onGameTick() {
  if (!g_startTick) g_startTick = GetTickCount();
  // Los primeros segundos se asume que la extensión va a conectar (evita un golpe de EA Trax al arrancar).
  bool starting = GetTickCount() - g_startTick < 4000;
  setEaTraxSilenced(player::active() || starting || !config::get().eaTraxFallback);

  FlowState state = currentState();
  updateHold(state);
  updateMode(state);
  bool enteredScreen = state != g_lastState && (state == FlowState::InFrontend || state == FlowState::Racing);
  g_lastState = state;
  if (state != FlowState::InFrontend && state != FlowState::Racing) return;

  handleKeys();
  library::Song song;
  bool has = false;
  std::uint32_t seq = player::nowPlaying(song, has);
  if (!has || (seq == g_shownSeq && !enteredScreen)) return;
  g_shownSeq = seq;
  showSong(song, text::toGameText(song.album));
}

unsigned int __cdecl hookedGetTicker() {
  unsigned int ticks = reinterpret_cast<unsigned int(__cdecl*)()>(kGetTicker)();
  onGameTick();
  return ticks;
}
}  // namespace

const char* toString(FlowState state) {
  switch (state) {
    case FlowState::None: return "None";
    case FlowState::LoadingFrontend: return "LoadingFrontend";
    case FlowState::UnloadingFrontend: return "UnloadingFrontend";
    case FlowState::InFrontend: return "InFrontend (menus)";
    case FlowState::LoadingRegion: return "LoadingRegion";
    case FlowState::LoadingTrack: return "LoadingTrack";
    case FlowState::Racing: return "Racing (carrera)";
    case FlowState::UnloadingTrack: return "UnloadingTrack";
    case FlowState::UnloadingRegion: return "UnloadingRegion";
    case FlowState::ExitDemoDisc: return "ExitDemoDisc";
  }
  return "Desconocido";
}

library::Mode currentMode() { return (library::Mode)g_mode.load(); }

bool isSupportedVersion() {
  std::uint8_t opcode = 0;
  std::int32_t rel = 0;
  if (!mem::read(kMainLoopTickerCall, opcode) || !mem::read(kMainLoopTickerCall + 1, rel)) return false;
  return opcode == 0xE8 && kMainLoopTickerCall + 5 + rel == kGetTicker;
}

void installHooks() {
  // Anular el aviso de canción del EA Trax (el nuestro usa otra función).
  g_chyronOriginalByte = *reinterpret_cast<std::uint8_t*>(kSummonChyron);
  setEaTraxSilenced(true);
  // Ejecutar onGameTick() en cada vuelta del bucle principal.
  mem::redirectCall(kMainLoopTickerCall, reinterpret_cast<const void*>(&hookedGetTicker));
  // Opción CUSTOM TRAX en el menú de Opciones.
  menu::install();
}

void runStateMonitor() {
  bool hasLast = false;
  FlowState last{};
  for (;;) {
    int raw = 0;
    if (mem::read(kGameFlowState, raw) && (!hasLast || static_cast<FlowState>(raw) != last)) {
      last = static_cast<FlowState>(raw);
      hasLast = true;
      log::write(std::string("Estado: ") + toString(last) + " (" + std::to_string(raw) + ")");
    }
    Sleep(50);
  }
}
}  // namespace nmp::ug2
