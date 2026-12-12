#pragma once
#include "library.h"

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

// Dónde está el jugador (menús, carrera, drift, drag, mundo libre), para la cola de música.
library::Mode currentMode();

// Instala los ganchos en el juego. Llamar desde DllMain (antes de que arranque el juego).
void installHooks();

// Bucle de diagnóstico: registra en el log cada cambio de estado. No retorna.
void runStateMonitor();
}  // namespace nmp::ug2
