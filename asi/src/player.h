#pragma once
#include <cstdint>
#include <string>
#include "library.h"

// La cola de música del juego. La extensión solo informa y obedece: aquí se decide qué canción suena
// según dónde está el jugador (menús, carrera, drift, drag, mundo libre) y la clasificación de cada canción.
// Si no hay ninguna canción para el estado actual, no suena nada.
namespace nmp::player {
using ModeFn = library::Mode (*)();
// Load = pantalla de carga: al terminar siempre empieza una canción nueva (que cada prueba arranque con una).
enum class Hold { None, Pause, Duck, Load };

void start(ModeFn modeFn);
// Lo llama el juego en cada fotograma con lo que pide el estado actual.
void setHold(Hold hold);
// La extensión está conectada, con una pestaña de música abierta y canciones: el EA Trax debe callar.
bool active();
// Canción que suena (ya confirmada por el reproductor). Devuelve un contador que aumenta con cada canción
// nueva; `has` es false si no suena nada nuestro.
std::uint32_t nowPlaying(library::Song& out, bool& has);
// Texto de estado para el menú ("Sin canciones para Drift", ...). Vacío si todo va bien.
std::string status();

void skip();                             // pasar a otra canción
void playSong(const std::string& key);   // reproducir esta canción ahora (desde el menú)
}  // namespace nmp::player
