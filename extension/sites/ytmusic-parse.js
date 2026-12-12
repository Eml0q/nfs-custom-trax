// Lectura de las respuestas internas de YouTube Music (InnerTube "browse") para una playlist.
// Separado de ytmusic.js para poder probarlo sin navegador (extension/test/).
// Solo se leen las filas de la propia playlist (musicPlaylistShelfRenderer), nunca las "Sugerencias"
// que YouTube Music pone debajo ni lo que añade el automix.
(() => {
  function walk(obj, visit) {
    const stack = [obj];
    while (stack.length) {
      const cur = stack.pop();
      if (!cur || typeof cur !== "object") continue;
      if (visit(cur) === false) return;
      for (const v of Array.isArray(cur) ? cur : Object.values(cur)) if (v && typeof v === "object") stack.push(v);
    }
  }

  function findFirst(obj, key) {
    let found;
    walk(obj, (o) => {
      if (!Array.isArray(o) && Object.prototype.hasOwnProperty.call(o, key)) {
        found = o[key];
        return false;
      }
    });
    return found;
  }

  const text = (t) => (t?.runs ? t.runs.map((r) => r.text).join("") : t?.simpleText || "").replace(/\s+/g, " ").trim();

  function parseTime(s) {
    const m = String(s || "").trim().match(/^(\d+):(\d{2})(?::(\d{2}))?$/);
    if (!m) return 0;
    const [h, mm, ss] = m[3] !== undefined ? [+m[1], +m[2], +m[3]] : [0, +m[1], +m[2]];
    return ((h * 60 + mm) * 60 + ss) * 1000;
  }

  function trackFromItem(r) {
    if (!r) return null;
    if (String(r.musicItemRendererDisplayPolicy || "").includes("GREY_OUT")) return null; // no disponible
    const videoId = r.playlistItemData?.videoId || findFirst(r.overlay, "watchEndpoint")?.videoId || "";
    const cols = (r.flexColumns || []).map((c) => c.musicResponsiveListItemFlexColumnRenderer?.text);
    const title = text(cols[0]);
    if (!videoId || !title) return null;
    const artist = text(cols[1]).split(" • ")[0];
    const album = text(cols[2]);
    const fixed = (r.fixedColumns || []).map((c) => text(c.musicResponsiveListItemFixedColumnRenderer?.text));
    return { id: videoId, title, artist, album, durationMs: parseTime(fixed.find((f) => /^\d+:\d{2}/.test(f))) };
  }

  function continuationOf(list, shelf) {
    for (const it of list || []) {
      const token = it?.continuationItemRenderer?.continuationEndpoint?.continuationCommand?.token;
      if (token) return token;
    }
    return shelf?.continuations?.[0]?.nextContinuationData?.continuation || "";
  }

  function tracksOf(list) {
    const out = [];
    for (const it of list || []) {
      const t = trackFromItem(it?.musicResponsiveListItemRenderer);
      if (t) out.push(t);
    }
    return out;
  }

  // Primera página: { name, tracks, continuation }
  function parsePlaylistPage(json) {
    const shelf = findFirst(json, "musicPlaylistShelfRenderer");
    if (!shelf) return { name: playlistName(json), tracks: [], continuation: "" };
    return { name: playlistName(json), tracks: tracksOf(shelf.contents), continuation: continuationOf(shelf.contents, shelf) };
  }

  // Páginas siguientes: { tracks, continuation }
  function parseContinuation(json) {
    const old = json?.continuationContents?.musicPlaylistShelfContinuation;
    if (old) return { tracks: tracksOf(old.contents), continuation: continuationOf(old.contents, old) };
    for (const action of json?.onResponseReceivedActions || []) {
      const items = action?.appendContinuationItemsAction?.continuationItems;
      if (items) return { tracks: tracksOf(items), continuation: continuationOf(items) };
    }
    return { tracks: [], continuation: "" };
  }

  function playlistName(json) {
    for (const key of ["musicResponsiveHeaderRenderer", "musicEditablePlaylistDetailHeaderRenderer", "musicDetailHeaderRenderer", "musicImmersiveHeaderRenderer"]) {
      const h = findFirst(json, key);
      const t = text(h?.title) || text(findFirst(h, "title"));
      if (t) return t;
    }
    return json?.microformat?.microformatDataRenderer?.title || "";
  }

  globalThis.NFSCT_YT = { parsePlaylistPage, parseContinuation, trackFromItem };
})();
