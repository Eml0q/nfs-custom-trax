#pragma once
#include <string>

namespace nmp {
struct TrackInfo {
  std::wstring title;
  std::wstring artist;
  std::wstring album;
  std::wstring appId;  // app que reproduce (p. ej. Spotify.exe)
  bool playing = false;

  bool sameSong(const TrackInfo& o) const { return title == o.title && artist == o.artist; }
  bool empty() const { return title.empty(); }
};
}  // namespace nmp
