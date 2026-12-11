#pragma once
struct IDirect3DDevice9;

namespace nmp::overlay {
bool installD3D9Hooks();
void render(IDirect3DDevice9* device);  // desde Present (hilo del juego)
void beforeReset();
void afterReset();
}  // namespace nmp::overlay
