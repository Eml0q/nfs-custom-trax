// YouTube Music (music.youtube.com). Usa el reproductor interno (#movie_player) y la API interna de la página
// (InnerTube) para leer la playlist completa. Lo frágil (selectores) está aquí y en ytmusic-parse.js.
//
// Automix: YouTube Music añade canciones al final de la cola aunque el autoplay esté desactivado. Por eso
// la biblioteca NO se lee de la cola sino de la playlist guardada, y al acabar cada canción se pausa
// (common.js) para que YouTube no pase sola a otra: el juego manda la siguiente.
(() => {
  const N = window.NFSCT;
  const P = window.NFSCT_YT;
  if (!N || !P) return;
  const { clean, sleep, waitFor, log } = N;
  let context = "";

  const player = () => document.getElementById("movie_player");
  const video = () => document.querySelector("video");

  function currentId() {
    try {
      const id = player()?.getVideoData?.()?.video_id;
      if (id) return id;
    } catch (e) {}
    return new URLSearchParams(location.search).get("v") || "";
  }

  function isPlaying() {
    const p = player();
    if (p?.getPlayerState) return p.getPlayerState() === 1;
    const v = video();
    return !!v && !v.paused && !v.ended;
  }

  function state() {
    const md = navigator.mediaSession?.metadata;
    const v = video();
    let positionMs = 0;
    let durationMs = 0;
    try {
      const p = player();
      if (p?.getCurrentTime) positionMs = p.getCurrentTime() * 1000;
      if (p?.getDuration) durationMs = p.getDuration() * 1000;
    } catch (e) {}
    if (!durationMs && v && isFinite(v.duration)) durationMs = v.duration * 1000;
    if (!positionMs && v) positionMs = v.currentTime * 1000;
    return {
      id: currentId(),
      title: md?.title || "",
      artist: md?.artist || "",
      album: md?.album || "",
      playing: isPlaying(),
      positionMs,
      durationMs,
      playlistId: context || new URLSearchParams(location.search).get("list") || "",
    };
  }

  function play() {
    const p = player();
    if (p?.playVideo) p.playVideo();
    else video()?.play();
  }

  function pause() {
    const p = player();
    if (p?.pauseVideo) p.pauseVideo();
    else video()?.pause();
  }

  // Volumen propio del reproductor (0..100). Se guarda el del usuario para devolverlo al terminar.
  let userVolume = null;
  function setVolume(factor) {
    const p = player();
    if (!p?.setVolume || !p?.getVolume) return;
    if (factor >= 0.999) {
      if (userVolume !== null) p.setVolume(userVolume);
      userVolume = null;
      return;
    }
    if (userVolume === null) userVolume = p.getVolume();
    const want = Math.round(userVolume * factor);
    if (p.getVolume() !== want) p.setVolume(want);
  }

  // ---------- leer la playlist (InnerTube) ----------
  async function sapisidHash() {
    const cookie = document.cookie.split("; ").find((c) => c.startsWith("SAPISID=") || c.startsWith("__Secure-3PAPISID="));
    if (!cookie) return "";
    const sapisid = cookie.split("=")[1];
    const ts = Math.floor(Date.now() / 1000);
    const buf = await crypto.subtle.digest("SHA-1", new TextEncoder().encode(`${ts} ${sapisid} ${location.origin}`));
    const hex = [...new Uint8Array(buf)].map((b) => b.toString(16).padStart(2, "0")).join("");
    return `SAPISIDHASH ${ts}_${hex}`;
  }

  async function browse(body) {
    const cfg = window.ytcfg;
    const ctx = cfg?.get?.("INNERTUBE_CONTEXT") || (await waitFor(() => window.ytcfg?.get?.("INNERTUBE_CONTEXT"), 10000));
    if (!ctx) throw new Error("no encuentro la configuración interna de YouTube Music");
    const captured = N.token("music.youtube.com");
    const headers = {
      "content-type": "application/json",
      "x-origin": location.origin,
      "x-goog-authuser": String(captured?.headers["x-goog-authuser"] ?? cfg.get("SESSION_INDEX") ?? 0),
      "x-youtube-client-name": String(cfg.get("INNERTUBE_CONTEXT_CLIENT_NAME") || 67),
      "x-youtube-client-version": String(cfg.get("INNERTUBE_CLIENT_VERSION") || ctx.client?.clientVersion || ""),
    };
    const authorization = captured?.authorization || (await sapisidHash());
    if (authorization) headers.authorization = authorization;
    if (captured?.headers["x-goog-visitor-id"]) headers["x-goog-visitor-id"] = captured.headers["x-goog-visitor-id"];
    const key = cfg.get("INNERTUBE_API_KEY");
    const res = await fetch(`/youtubei/v1/browse?prettyPrint=false${key ? `&key=${key}` : ""}`, {
      method: "POST",
      credentials: "include",
      headers,
      body: JSON.stringify({ context: ctx, ...body }),
    });
    if (!res.ok) throw new Error(`InnerTube ${res.status}`);
    return res.json();
  }

  async function readViaApi(listId) {
    const first = await browse({ browseId: "VL" + listId });
    const page = P.parsePlaylistPage(first);
    const tracks = [...page.tracks];
    let token = page.continuation;
    for (let i = 0; token && i < 200; i++) {
      const next = P.parseContinuation(await browse({ continuation: token }));
      tracks.push(...next.tracks);
      token = next.continuation;
    }
    return { name: page.name, tracks, via: "api" };
  }

  // Plan B: desplazar la página /playlist?list=... (YouTube Music carga más filas al bajar).
  const pageRows = () => [...document.querySelectorAll("ytmusic-playlist-shelf-renderer ytmusic-responsive-list-item-renderer")];
  const dataOf = (el) => el?.data || el?.__data?.data || el?.polymerController?.data || null;

  function rowData(el) {
    const t = P.trackFromItem(dataOf(el));
    if (t) return t;
    const a = el.querySelector('a[href*="watch?v="]');
    const id = a ? new URL(a.href, location.origin).searchParams.get("v") : "";
    return { id, title: clean(el.querySelector(".title")?.textContent), artist: clean(el.querySelector(".secondary-flex-columns yt-formatted-string")?.textContent) };
  }

  async function readViaPage(msg) {
    const here = location.pathname === "/playlist" && new URLSearchParams(location.search).get("list") === msg.playlistId;
    if (!here) N.navigateAndResume(`/playlist?list=${encodeURIComponent(msg.playlistId)}`, msg);
    const first = await waitFor(() => pageRows()[0], 20000);
    if (!first) throw new Error("la página de la playlist no muestra canciones");
    const name = clean(document.querySelector("ytmusic-responsive-header-renderer h1, ytmusic-detail-header-renderer .title")?.textContent);
    const tracks = await N.scrollCollect(document.scrollingElement, () => pageRows().map(rowData), { stableRounds: 8 });
    return { name, tracks, via: "página" };
  }

  async function readPlaylist(msg) {
    try {
      const data = await readViaApi(msg.playlistId);
      if (data.tracks.length) return data;
      log("InnerTube no devolvió canciones; leyendo la página");
    } catch (e) {
      log(`no pude leer con InnerTube (${e.message}); leyendo la página`);
    }
    return readViaPage(msg);
  }

  // ---------- reproducir una canción concreta ----------
  const queueItems = () => [...document.querySelectorAll("ytmusic-player-queue-item")];
  const queueItemId = (el) => dataOf(el)?.videoId || "";

  async function playTrack(msg) {
    if (msg.playlistId) context = msg.playlistId;
    const { id } = msg;
    if (id === currentId()) return play();

    // 1) Desde la cola, si la canción está (no recarga nada).
    const item = queueItems().find((el) => queueItemId(el) === id);
    if (item) {
      (item.querySelector("ytmusic-play-button-renderer") || item).click();
      if (await waitFor(() => currentId() === id, 2500)) return;
    }

    // 2) Navegación interna de la app (como un clic en un enlace de YouTube Music).
    const endpoint = { watchEndpoint: { videoId: id, ...(msg.playlistId ? { playlistId: msg.playlistId } : {}) } };
    const app = document.querySelector("ytmusic-app");
    if (app) {
      app.dispatchEvent(new CustomEvent("yt-navigate", { bubbles: true, composed: true, detail: { endpoint } }));
      if (await waitFor(() => currentId() === id, 3000)) return;
    }

    // 3) Último recurso: cargar la página de la canción dentro de la playlist.
    log(`navegando a ${id} (recarga la página)`);
    const list = msg.playlistId ? `&list=${encodeURIComponent(msg.playlistId)}` : "";
    sessionStorage.setItem("nfsct-autoplay", id);
    location.assign(`/watch?v=${encodeURIComponent(id)}${list}`);
    await sleep(10000);
  }

  // Tras recargar por el paso 3, asegurarse de que arranca.
  const pendingAutoplay = sessionStorage.getItem("nfsct-autoplay");
  if (pendingAutoplay) {
    sessionStorage.removeItem("nfsct-autoplay");
    waitFor(() => currentId() === pendingAutoplay && player()?.playVideo, 15000).then((ok) => ok && play());
  }

  N.register({ service: "ytmusic", state, play, pause, setVolume, playTrack, readPlaylist });
})();
