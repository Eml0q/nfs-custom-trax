#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "library.h"
#include "media/track.h"

// Enlace con la extensión del navegador "NFS Custom Trax" (prototipo, de momento solo YouTube Music).
// El .asi abre un servidor WebSocket en 127.0.0.1 y la extensión se conecta a él. Mientras la extensión
// está conectada y tiene una pestaña de música abierta, sustituye a los controles de Windows (SMTC):
// lee la canción, pausa/reanuda y, sobre todo, puede reproducir directamente una canción concreta de la
// playlist en vez de ir saltando a ciegas.
namespace nmp::browser {
struct Item {
  std::string id;  // id del vídeo en YouTube Music
  std::wstring artist;
  std::wstring title;
};

void start();
// true si la extensión está conectada y tiene una pestaña de música que informa su estado.
bool active();
// Copia la canción actual. Devuelve un contador que aumenta cada vez que cambia de canción.
std::uint32_t current(TrackInfo& out);
std::vector<Item> playlist();

void play();
void pause();
void next();
// Reproduce directamente una canción de la playlist que pueda sonar en `mode`.
// Devuelve false si no hay playlist o ninguna canción válida (entonces se usa "siguiente").
bool playAllowed(library::Mode mode);
}  // namespace nmp::browser
