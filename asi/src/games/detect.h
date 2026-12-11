#pragma once
#include <string>

namespace nmp {
enum class Game { Unknown, Underground, Underground2, MostWanted, Carbon };

struct GameInfo {
  Game game = Game::Unknown;
  std::string id;           // "ug1", "ug2", "mw", "carbon" (se usa en el protocolo)
  std::string name;         // nombre legible para el log
  std::string exeName;      // p. ej. "speed2.exe"
  std::string productName;  // del recurso de versión del .exe
};

// Identifica el juego por el nombre del ejecutable y su recurso de versión.
// UG1 y MW se llaman ambos speed.exe, así que se distinguen por ProductName.
GameInfo detectGame();
}  // namespace nmp
