// NFS Underground 2 (speed2.exe v1.2).
// Direcciones tomadas de ECM - External Custom Music (MIT, (c) 2022 BttrDrgn):
// https://github.com/VelocityCL/ecm
#include "games/ug2.h"
#include <windows.h>
#include <cstdint>
#include "log.h"
#include "memory.h"

namespace nmp::ug2 {
namespace {
constexpr std::uintptr_t kGameFlowState = 0x008654A4;  // TheGameFlowManager.CurrentState (int)

// Firma de versión: en el bucle principal hay un `call bGetTicker` (0x0043BDF0) en 0x005811E4.
constexpr std::uintptr_t kSigAddress = 0x005811E4;
constexpr std::uintptr_t kSigCallTarget = 0x0043BDF0;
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
  if (!mem::read(kSigAddress, opcode) || !mem::read(kSigAddress + 1, rel)) return false;
  return opcode == 0xE8 && kSigAddress + 5 + rel == kSigCallTarget;
}

bool readFlowState(FlowState& out) {
  int raw = 0;
  if (!mem::read(kGameFlowState, raw)) return false;
  out = static_cast<FlowState>(raw);
  return true;
}

void runStateMonitor() {
  bool hasLast = false;
  FlowState last{};
  for (;;) {
    FlowState current{};
    if (readFlowState(current) && (!hasLast || current != last)) {
      nmp::log::write(std::string("Estado: ") + toString(current) + " (" +
                      std::to_string(static_cast<int>(current)) + ")");
      last = current;
      hasLast = true;
    }
    Sleep(50);
  }
}
}  // namespace nmp::ug2
