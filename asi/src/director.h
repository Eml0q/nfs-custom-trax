#pragma once
#include "library.h"

// Decide qué hacer con la música según el estado del juego:
// - salta las canciones que no tocan (p. ej. una "solo menus" durante una carrera), en silencio;
// - pausa la música (pausa del juego, cargas, vídeos) o baja su volumen (diálogos, mensajes).
namespace nmp::director {
using ModeFn = library::Mode (*)();
enum class Hold { None, Pause, Duck };

void start(ModeFn modeFn);
// Lo llama el juego en cada fotograma con lo que pide el estado actual.
void setHold(Hold hold);
bool isSkipping();
}  // namespace nmp::director
