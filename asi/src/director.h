#pragma once
#include "library.h"

// Decide qué hacer con la canción actual según el estado del juego:
// si no le toca sonar (p. ej. una canción "solo menus" durante una carrera), la salta.
namespace nmp::director {
using ModeFn = library::Mode (*)();
void start(ModeFn modeFn);
bool isSkipping();
}  // namespace nmp::director
