#pragma once
#include <string>

// Explorador de playlist: salta canción por canción apuntando todas en la lista de Custom Trax,
// hasta que la playlist da la vuelta (vuelven a sonar las 3 primeras canciones).
namespace nmp::scanner {
struct Progress {
  bool running = false;
  bool finished = false;  // terminó (con éxito o no) y aún no se ha cerrado el aviso
  int seen = 0;           // canciones recorridas
  int added = 0;          // canciones nuevas añadidas
  std::string message;    // resultado final
};

void start();
void cancel();
void dismiss();  // cerrar el aviso de resultado
Progress progress();
bool isRunning();
}  // namespace nmp::scanner
