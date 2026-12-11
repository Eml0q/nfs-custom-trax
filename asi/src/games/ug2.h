#pragma once
#include <string>

namespace nmp::ug2 {
// Estados de TheGameFlowManager en NFS Underground 2 v1.2.
enum class FlowState : int {
  None = 0,
  LoadingFrontend = 1,
  UnloadingFrontend = 2,
  InFrontend = 3,
  LoadingRegion = 4,
  LoadingTrack = 5,
  Racing = 6,
  UnloadingTrack = 7,
  UnloadingRegion = 8,
  ExitDemoDisc = 9,
};

const char* toString(FlowState state);

// Comprueba que el ejecutable es UG2 v1.2 (las direcciones solo valen para esa versión).
bool isSupportedVersion();

// Lee el estado actual. Devuelve false si no se pudo leer.
bool readFlowState(FlowState& out);

// Bucle de la fase 1: registra en el log cada cambio de estado. No modifica el juego.
void runStateMonitor();
}  // namespace nmp::ug2
