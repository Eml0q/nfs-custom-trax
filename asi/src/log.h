#pragma once
#include <string>

namespace nmp::log {
// Abre NFSMusicPlayer.log junto al ejecutable del juego.
void init();
void write(const std::string& message);
}
