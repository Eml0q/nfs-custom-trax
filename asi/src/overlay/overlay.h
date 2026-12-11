#pragma once

// Menú "Custom Trax" dibujado encima del juego (Direct3D 9 + Dear ImGui).
namespace nmp::overlay {
// Engancha Direct3D 9. Llamar desde un hilo propio (no desde DllMain).
bool install();
void toggle();
void open();
bool isOpen();
}  // namespace nmp::overlay
