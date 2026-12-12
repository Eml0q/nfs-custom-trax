#pragma once
#include <string>

namespace nmp {
// Lo que suena ahora en la pestaña de música (según la extensión).
struct TrackInfo {
  std::string service;     // "spotify", "ytmusic", "tidal"
  std::string playlistId;
  std::string id;          // id de la canción en el servicio (puede ir vacío)
  std::wstring title;
  std::wstring artist;
  std::wstring album;
  bool playing = false;
  bool ended = false;
  int positionMs = 0;
  int durationMs = 0;

  bool empty() const { return title.empty() && id.empty(); }
};
}  // namespace nmp
