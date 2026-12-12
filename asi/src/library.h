#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "media/track.h"

// Biblioteca Custom Trax: las canciones de las playlists que manda la extensión y dónde puede sonar cada una.
// Se guarda en NFSMusicPlayer_canciones.txt junto al .asi:
//   contextos<TAB>servicio:id<TAB>artista<TAB>titulo[<TAB>propia]
// "propia" = clasificada a mano en el juego; si no, la canción usa los contextos de su playlist.
// contextos = lista separada por comas de: menus, carreras, drift, drag, libre   (o "nunca").
namespace nmp::library {
// Dónde está el jugador. Cada uno es un bit de Contexts.
enum class Mode { Menus = 0, Race, Drift, Drag, FreeRoam, Other };
constexpr int kModeCount = 5;  // sin contar Other
using Contexts = std::uint8_t;
constexpr Contexts kAll = 0x1F;
constexpr Contexts kNever = 0;
constexpr Contexts bit(Mode m) { return Contexts(1u << int(m)); }

const char* modeName(Mode m);          // "Menus", "Carreras", ...
std::string contextsText(Contexts c);  // "Menus, Carreras" / "Todas" / "Nunca" (para el juego)
// "todas", "nunca", "menus,drift", ... (también las categorías antiguas menus/carreras/ambos).
bool parseContexts(const std::string& s, Contexts& out);

struct Song {
  std::string key;  // "servicio:id"
  std::string service, playlistId, id;
  std::wstring artist, title, album;
  Contexts contexts = kAll;
  bool inPlaylist = false;  // está en alguna playlist que la extensión mandó en esta sesión
  int order = 0;            // posición en las playlists (para el orden no aleatorio)
  bool custom = false;      // el jugador la clasificó en el juego (si no, sigue a su playlist)
  Contexts playlistContexts = kAll;  // lo que dicen sus playlists (para mandar o no en la extensión)
};

void load();
// Sustituye las canciones disponibles por las de la extensión (mensaje "library"). Cada Song trae en
// playlistContexts los contextos de su playlist. Las clasificadas a mano conservan su clasificación.
void setPlaylists(std::vector<Song> songs);
// Canción de la biblioteca que corresponde a lo que suena (por id, o por artista+título).
bool find(const TrackInfo& t, Song& out);
bool allowed(Contexts c, Mode mode);
void setContexts(const std::string& key, Contexts c);
// Igual para varias canciones a la vez.
void setContexts(const std::vector<std::string>& keys, Contexts c);
// A cada canción de `keys` le pone los contextos `add` y le quita los `remove`.
void changeContexts(const std::vector<std::string>& keys, Contexts add, Contexts remove);
// Añade estos contextos a todas las canciones (sin quitar los que ya tengan).
void addToAll(Contexts c);
// Vuelven a seguir los contextos de su playlist.
void resetToPlaylist(const std::vector<std::string>& keys);
// Copia de las canciones de las playlists actuales, ordenadas por artista y título.
std::vector<Song> snapshot();
size_t availableCount();
// Canciones de las playlists actuales que pueden sonar en `mode`, en el orden de las playlists.
std::vector<Song> playable(Mode mode);
// Aumenta cada vez que cambia la biblioteca (playlists o clasificación).
unsigned revision();
}  // namespace nmp::library
