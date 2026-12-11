// Control de YouTube Music. Se ejecuta en el mundo de la página para poder usar el reproductor interno.
// Todo lo frágil (selectores) está aquí; si YouTube Music cambia su página, solo hay que tocar este archivo.
(() => {
  const SITE = "ytmusic";
  const send = (msg) => window.postMessage({ source: "nfsct-page", msg }, location.origin);
  const log = (text) => send({ type: "log", text: `[${SITE}] ${text}` });

  const player = () => document.getElementById("movie_player");
  const video = () => document.querySelector("video");
  const clean = (s) => (s || "").replace(/\s+/g, " ").trim();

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
    return {
      type: "state",
      site: SITE,
      title: clean(md?.title),
      artist: clean(md?.artist),
      album: clean(md?.album),
      playing: isPlaying(),
      id: currentId(),
      list: new URLSearchParams(location.search).get("list") || "",
    };
  }

  // Datos internos de un elemento de Polymer (YouTube Music los guarda en .data o .__data.data).
  const dataOf = (el) => el?.data || el?.__data?.data || el?.polymerController?.data || null;

  function idFromHref(el) {
    const a = el.querySelector('a[href*="watch?v="]');
    if (!a) return "";
    return new URL(a.href, location.origin).searchParams.get("v") || "";
  }

  // Cola de reproducción (panel "A continuación"): es la playlist que está sonando.
  function queueItems() {
    return [...document.querySelectorAll("ytmusic-player-queue-item")];
  }

  function queueItemId(el) {
    return dataOf(el)?.videoId || idFromHref(el) || "";
  }

  function readTracks() {
    const tracks = [];
    const seen = new Set();
    for (const el of queueItems()) {
      const id = queueItemId(el);
      const title = clean(el.querySelector(".song-title")?.textContent);
      const artist = clean(el.querySelector(".byline")?.textContent);
      if (!id || !title || seen.has(id)) continue;
      seen.add(id);
      tracks.push({ id, title, artist });
    }
    // En la página de la playlist (/playlist?list=...) se leen también sus filas.
    for (const el of document.querySelectorAll("ytmusic-playlist-shelf-renderer ytmusic-responsive-list-item-renderer")) {
      const id = dataOf(el)?.playlistItemData?.videoId || idFromHref(el);
      const title = clean(el.querySelector(".title")?.textContent);
      const artist = clean(el.querySelector(".secondary-flex-columns yt-formatted-string")?.textContent);
      if (!id || !title || seen.has(id)) continue;
      seen.add(id);
      tracks.push({ id, title, artist });
    }
    return tracks;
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

  function next() {
    const p = player();
    if (p?.nextVideo) p.nextVideo();
    else document.querySelector("ytmusic-player-bar .next-button")?.click();
  }

  // Reproduce una canción concreta. Primero desde la cola (mantiene la playlist),
  // y si no funciona, navegando a la canción dentro de la playlist.
  function playTrack(id) {
    if (!id || id === currentId()) return play();
    const item = queueItems().find((el) => queueItemId(el) === id);
    if (item) {
      const button = item.querySelector("ytmusic-play-button-renderer");
      (button || item).click();
    } else {
      navigate(id);
      return;
    }
    setTimeout(() => {
      if (currentId() !== id) {
        log(`la cola no respondio para ${id}, navegando a la cancion`);
        navigate(id);
      } else if (!isPlaying()) {
        play();
      }
    }, 1500);
  }

  function navigate(id) {
    const list = new URLSearchParams(location.search).get("list");
    location.assign(`/watch?v=${encodeURIComponent(id)}${list ? `&list=${encodeURIComponent(list)}` : ""}`);
  }

  window.addEventListener("message", (event) => {
    if (event.source !== window || event.data?.source !== "nfsct-ext") return;
    const msg = event.data.msg || {};
    try {
      switch (msg.cmd) {
        case "play": play(); break;
        case "pause": pause(); break;
        case "next": next(); break;
        case "playTrack": playTrack(msg.id); break;
        case "refresh": lastTracks = ""; break;
      }
    } catch (e) {
      log(`error en ${msg.cmd}: ${e.message}`);
    }
  });

  // Estado cada segundo (el service worker reenvía al juego solo lo que cambie, más un latido).
  let lastTracks = "";
  setInterval(() => {
    try {
      send(state());
      const tracks = readTracks();
      const key = tracks.map((t) => t.id).join(",");
      if (key !== lastTracks) {
        lastTracks = key;
        send({ type: "playlist", site: SITE, tracks });
      }
    } catch (e) {
      log(`error leyendo la pagina: ${e.message}`);
    }
  }, 1000);
})();
