// NFS Underground 2 (speed2.exe v1.2).
// Direcciones tomadas de ECM - External Custom Music (MIT, (c) 2022 BttrDrgn):
// https://github.com/VelocityCL/ecm
#include "games/ug2.h"

#include <windows.h>
#include <cstdint>
#include <string>

#include "log.h"
#include "media/smtc.h"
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

std::uint32_t g_shownSeq = 0;
FlowState g_lastState = FlowState::None;

// Se ejecuta una vez por fotograma en el hilo del juego.
void onGameTick() {
  // Silenciar el EA Trax original: la música la pone la app de streaming.
  *reinterpret_cast<volatile float*>(kMusicVolumeFE) = 0.0f;
  *reinterpret_cast<volatile float*>(kMusicVolumeIG) = 0.0f;

  FlowState state = currentState();
  bool enteredScreen = state != g_lastState && (state == FlowState::InFrontend || state == FlowState::Racing);
  g_lastState = state;
  if (state != FlowState::InFrontend && state != FlowState::Racing) return;

  TrackInfo track;
  std::uint32_t seq = smtc::current(track);
  if (track.empty() || (seq == g_shownSeq && !enteredScreen)) return;
  g_shownSeq = seq;
  showChyron(text::toGameText(track.title), text::toGameText(track.artist), text::toGameText(track.album));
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

bool isSupportedVersion() {
  std::uint8_t opcode = 0;
  std::int32_t rel = 0;
  if (!mem::read(kMainLoopTickerCall, opcode) || !mem::read(kMainLoopTickerCall + 1, rel)) return false;
  return opcode == 0xE8 && kMainLoopTickerCall + 5 + rel == kGetTicker;
}

void installHooks() {
  // Anular el aviso de canción del EA Trax (el nuestro usa otra función).
  const std::uint8_t ret = 0xC3;
  mem::patch(kSummonChyron, &ret, 1);
  // Ejecutar onGameTick() en cada vuelta del bucle principal.
  mem::redirectCall(kMainLoopTickerCall, reinterpret_cast<const void*>(&hookedGetTicker));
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
