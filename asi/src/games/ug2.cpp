// NFS Underground 2 (speed2.exe v1.2).
// Direcciones tomadas de ECM - External Custom Music (MIT, (c) 2022 BttrDrgn):
// https://github.com/VelocityCL/ecm
#include "games/ug2.h"
#include "games/ug2_menu.h"

#include <windows.h>
#include <cstdint>
#include <iterator>
#include <string>

#include "config.h"
#include "director.h"
#include "library.h"
#include "log.h"
#include "media/smtc.h"
#include "overlay/overlay.h"
#include "scanner.h"
#include "memory.h"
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

// Qué debe hacer la música ahora mismo; lo aplica el director en su hilo.
director::Hold g_lastHold = director::Hold::None;
void updateHold(FlowState state) {
  const auto& cfg = config::get();
  director::Hold hold = director::Hold::None;
  if (cfg.pauseWithGame && !scanner::isRunning()) {
    if (isLoading(state)) {
      hold = director::Hold::Pause;
    } else if (state == FlowState::Racing || state == FlowState::InFrontend) {
      if (anyPushed(kPauseScreens, std::size(kPauseScreens)))
        hold = director::Hold::Pause;
      else if (anyPushed(kInterruptScreens, std::size(kInterruptScreens)))
        hold = cfg.duckInterruptions ? director::Hold::Duck : director::Hold::Pause;
    }
  }
  if (hold != g_lastHold) g_lastHold = hold;
  director::setHold(hold);
}

// EA Trax original: se silencia mientras haya una app de música; si no hay ninguna, vuelve a sonar.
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
  log::write(silenced ? "EA Trax silenciado (hay una app de musica)." : "Sin app de musica: suena el EA Trax.");
}

std::uint32_t g_shownSeq = 0;
FlowState g_lastState = FlowState::None;
bool g_keyDown[config::kActionCount] = {};

bool gameHasFocus() {
  DWORD pid = 0;
  GetWindowThreadProcessId(GetForegroundWindow(), &pid);
  return pid == GetCurrentProcessId();
}

void showTrack(const TrackInfo& track, const std::string& thirdLine) {
  showChyron(text::toGameText(track.title), text::toGameText(track.artist), thirdLine);
}

// Teclas para clasificar la canción actual o saltarla.
void handleKeys(const TrackInfo& track) {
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
      log::write("Tecla: siguiente cancion");
      smtc::next();
      continue;
    }
    if (track.empty()) continue;
    library::Category cat = i == config::kMenus   ? library::Category::Menus
                            : i == config::kRaces ? library::Category::Races
                            : i == config::kBoth  ? library::Category::Both
                                                  : library::Category::Never;
    library::set(track, cat);
    showTrack(track, std::string("EA Trax: ") + library::toString(cat));
  }
}

// Se ejecuta una vez por fotograma en el hilo del juego.
void onGameTick() {
  // Mientras Windows no ha respondido se asume que hay app de música (evita un golpe de EA Trax al arrancar).
  bool player = !smtc::ready() || smtc::hasPlayer() || !config::get().eaTraxFallback;
  setEaTraxSilenced(player);

  FlowState state = currentState();
  updateHold(state);
  bool enteredScreen = state != g_lastState && (state == FlowState::InFrontend || state == FlowState::Racing);
  g_lastState = state;
  if (state != FlowState::InFrontend && state != FlowState::Racing) return;

  TrackInfo track;
  std::uint32_t seq = smtc::current(track);
  handleKeys(track);

  if (track.empty() || (seq == g_shownSeq && !enteredScreen)) return;
  // No anunciar canciones que el director va a saltar.
  if (scanner::isRunning() || director::isSkipping() || !library::allowed(library::get(track), currentMode())) return;
  g_shownSeq = seq;
  showTrack(track, text::toGameText(track.album));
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

library::Mode currentMode() {
  switch (currentState()) {
    case FlowState::InFrontend: return library::Mode::Menus;
    case FlowState::Racing: return library::Mode::Race;
    default: return library::Mode::Other;
  }
}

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
