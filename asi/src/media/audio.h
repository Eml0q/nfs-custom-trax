#pragma once
#include <string>

// Silencia/activa el audio de la app que reproduce la música (mezclador de volumen de Windows).
namespace nmp::audio {
// appId: SourceAppUserModelId de SMTC (p. ej. "Spotify.exe"). Llamar desde un hilo con COM iniciado.
void setAppMuted(const std::wstring& appId, bool muted);
}  // namespace nmp::audio
