#pragma once
#include "media/track.h"

// Clasificación de canciones (como el EA Trax): dónde puede sonar cada una.
// Se guarda en NFSMusicPlayer_canciones.txt junto al .asi, una línea por canción:
//   categoria<TAB>artista<TAB>titulo
// Las canciones que no están en el archivo cuentan como "ambos".
namespace nmp::library {
enum class Category { Both = 0, Menus, Races, Never };
enum class Mode { Menus, Race, Other };

const char* toString(Category c);  // texto que se muestra en el juego
void load();
Category get(const TrackInfo& track);
void set(const TrackInfo& track, Category c);  // guarda el archivo
bool allowed(Category c, Mode mode);
}  // namespace nmp::library
