#pragma once
#include <string>

// Controla el audio de la app que reproduce la música (mezclador de volumen de Windows).
// Llamar siempre desde un hilo con COM iniciado (el del director o el del explorador).
namespace nmp::audio {
// Silencia o devuelve el sonido. Si no encuentra la app, silencia todo menos el juego.
void setAppMuted(const std::wstring& appId, bool muted);
// Baja el volumen de la app a `level` (0..1) o lo restaura (level < 0).
void setAppDucked(const std::wstring& appId, float level);
}  // namespace nmp::audio
