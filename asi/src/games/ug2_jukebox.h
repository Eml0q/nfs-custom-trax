#pragma once

// Pantalla Custom Trax nativa: la propia pantalla del EA Trax (EA_Trax_Jukebox.fng) llenada con las
// canciones de la extensión. Cada fila tiene un valor que se cambia con izquierda/derecha, como en el
// EA Trax original, pero con combinaciones de contextos (Todas, Menús, Carreras + Libre, Drift...).
namespace nmp::ug2::jukebox {
// Instala los ganchos (desde DllMain, junto a los del menú).
bool install();
// Marca que la próxima pantalla del EA Trax es la nuestra. false si no hay canciones que mostrar.
bool prepare();
// La pantalla del EA Trax abierta ahora es la nuestra.
bool active();
void setActive(bool on);
}  // namespace nmp::ug2::jukebox
