#pragma once
#include <cstdint>
#include <string>
#include "media/track.h"

// Enlace con la extensión del navegador "NFS Custom Trax" (protocolo v2, ver docs/PROTOCOL.md).
// El .asi abre un servidor WebSocket en 127.0.0.1 y la extensión se conecta a él. La extensión manda
// las playlists completas y el estado del reproductor; el juego decide qué suena y se lo pide con playTrack.
namespace nmp::browser {
void start();
// La extensión está conectada (aunque no haya pestaña de música abierta).
bool connected();
// Hay una pestaña de música que informa su estado.
bool tabOpen();
// Copia lo que suena. Devuelve un contador que aumenta con cada mensaje de estado.
std::uint32_t current(TrackInfo& out);
// Ejecutable del navegador (para el mezclador de volumen de Windows).
std::wstring browserExe();
// Última respuesta fallida de la extensión a playTrack (id de la canción); se borra al leerla.
bool takeFailedTrack(std::string& id);

void playTrack(const std::string& service, const std::string& playlistId, const std::string& id);
// La siguiente canción de la cola: la extensión la pone en cuanto termine la actual, sin esperar al juego.
// Con id vacío se borra.
void setNext(const std::string& service, const std::string& playlistId, const std::string& id);
void play();
void pause();
void refresh();
}  // namespace nmp::browser
