// Detecta la plataforma y el id de una playlist usando solo el enlace.
// Módulo sin dependencias: lo usan el service worker, el popup y las pruebas (node --test).

export const SERVICES = {
  spotify: { name: "Spotify", origin: "https://open.spotify.com", match: "https://open.spotify.com/*" },
  ytmusic: { name: "YouTube Music", origin: "https://music.youtube.com", match: "https://music.youtube.com/*" },
  tidal: { name: "TIDAL", origin: "https://listen.tidal.com", match: "https://listen.tidal.com/*" },
};

const UUID = /^[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}$/i;
const SPOTIFY_ID = /^[A-Za-z0-9]{22}$/;
const YT_LIST = /^[A-Za-z0-9_-]{2,}$/;

// Devuelve { ok:true, service, playlistId, url } o { ok:false, error }.
export function parsePlaylistLink(input) {
  const text = String(input || "").trim();
  if (!text) return fail("Pega el enlace de una playlist.");

  // URIs de Spotify: spotify:playlist:ID o spotify:user:x:playlist:ID
  const uri = text.match(/^spotify:(?:user:[^:]+:)?playlist:([A-Za-z0-9]{22})$/);
  if (uri) return spotify(uri[1]);

  let url;
  try {
    url = new URL(/^[a-z]+:\/\//i.test(text) ? text : "https://" + text);
  } catch (e) {
    return fail("Eso no parece un enlace.");
  }
  const host = url.hostname.toLowerCase().replace(/^www\./, "");
  const parts = url.pathname.split("/").filter(Boolean);

  if (host === "open.spotify.com" || host === "play.spotify.com") {
    const i = parts.indexOf("playlist");
    const id = i >= 0 ? parts[i + 1] : "";
    if (id && SPOTIFY_ID.test(id)) return spotify(id);
    if (parts.includes("album") || parts.includes("track") || parts.includes("artist")) {
      return fail("Ese enlace de Spotify no es de una playlist (es un álbum, canción o artista).");
    }
    return fail("No encuentro el id de la playlist en ese enlace de Spotify.");
  }
  if (host === "spotify.link" || host === "spotify.app.link") {
    return fail("Es un enlace corto de Spotify: ábrelo en el navegador y copia el enlace largo (open.spotify.com/playlist/...).");
  }

  if (host === "music.youtube.com" || host === "youtube.com" || host === "m.youtube.com") {
    let list = url.searchParams.get("list") || "";
    if (!list && parts[0] === "browse" && parts[1]) list = parts[1];
    if (list.startsWith("VL")) list = list.slice(2);
    if (!list || !YT_LIST.test(list)) return fail("No encuentro el id de la playlist (el enlace debe tener ?list=...).");
    // RD... son radios/mixes que YouTube genera y cambia solo. RDCLAK5uy_ son playlists oficiales fijas.
    if (list.startsWith("RD") && !list.startsWith("RDCLAK5uy_")) {
      return fail("Ese enlace es una radio o mix automático de YouTube, no una playlist fija. Guárdala como playlist y usa ese enlace.");
    }
    return ok("ytmusic", list, `https://music.youtube.com/playlist?list=${encodeURIComponent(list)}`);
  }
  if (host === "youtu.be") {
    const list = url.searchParams.get("list");
    if (list && YT_LIST.test(list) && !(list.startsWith("RD") && !list.startsWith("RDCLAK5uy_"))) {
      return ok("ytmusic", list, `https://music.youtube.com/playlist?list=${encodeURIComponent(list)}`);
    }
    return fail("Ese enlace de YouTube no tiene una playlist (?list=...).");
  }

  if (host === "tidal.com" || host.endsWith(".tidal.com")) {
    const i = parts.indexOf("playlist");
    const id = i >= 0 ? parts[i + 1] : "";
    if (id && UUID.test(id)) return ok("tidal", id.toLowerCase(), `https://listen.tidal.com/playlist/${id.toLowerCase()}`);
    if (parts.includes("mix")) return fail("Los mixes de TIDAL cambian solos; usa una playlist.");
    return fail("No encuentro el id de la playlist en ese enlace de TIDAL.");
  }

  return fail("No reconozco ese enlace. Usa una playlist de Spotify, YouTube Music o TIDAL.");
}

function spotify(id) {
  return ok("spotify", id, `https://open.spotify.com/playlist/${id}`);
}
function ok(service, playlistId, url) {
  return { ok: true, service, playlistId, url };
}
function fail(error) {
  return { ok: false, error };
}

// Clave para comparar canciones por texto cuando la página no da el id.
export function textKey(title, artist) {
  const norm = (s) =>
    String(s || "")
      .toLowerCase()
      .normalize("NFD")
      .replace(/[̀-ͯ]/g, "")
      .replace(/\(.*?\)|\[.*?\]/g, "")
      .replace(/[^a-z0-9]+/g, " ")
      .trim();
  const firstArtist = String(artist || "").split(/,|&| feat\.? | ft\.? | x |·|•/i)[0];
  return norm(title) + "|" + norm(firstArtist);
}
