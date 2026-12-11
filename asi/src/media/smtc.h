#pragma once
#include <cstdint>
#include "media/track.h"

// Lectura y control de la música mediante los controles multimedia de Windows (SMTC).
// Funciona con Spotify, Tidal, YouTube Music (navegador o Pear) y cualquier app que los use.
namespace nmp::smtc {
// Arranca el hilo que vigila la sesión multimedia actual.
void start();

// Copia la canción actual. Devuelve un contador que aumenta cada vez que cambia de canción.
std::uint32_t current(TrackInfo& out);

// true cuando ya se consultó Windows al menos una vez.
bool ready();
// true si hay alguna app de música registrada en Windows (aunque esté en pausa).
bool hasPlayer();

// Comandos (asíncronos, se ejecutan en el hilo de SMTC).
void next();
void play();
void pause();
}  // namespace nmp::smtc
