// Spotify (open.spotify.com). Usa la Web API de Spotify con el mismo token que usa la propia página
// (no hace falta registrar ninguna app de desarrollador). Si la API falla, usa la página directamente.
// Todo lo que depende del diseño de la página está en este archivo.
(() => {
  const N = window.NFSCT;
  if (!N) return;
  const { clean, sleep, waitFor, parseTime, log } = N;
  const API = "https://api.spotify.com/v1";
  let context = ""; // playlist que pidió el juego por última vez

  // ---------- API ----------
  function bearer() {
    const t = N.token((host) => /(^|\.)spotify\.com$/.test(host) && !host.startsWith("open."));
    return t?.authorization || "";
  }

  async function api(path, { method = "GET", body, allow = [] } = {}) {
    const authorization = bearer() || (await waitFor(bearer, 15000));
    if (!authorization) throw new Error("todavía no tengo el token de Spotify (¿sesión iniciada?)");
    const res = await fetch(API + path, {
      method,
      headers: { authorization, ...(body ? { "content-type": "application/json" } : {}) },
      body: body ? JSON.stringify(body) : undefined,
    });
    if (res.status === 204 || allow.includes(res.status)) return { status: res.status, data: null };
    if (!res.ok) {
      const err = new Error(`API ${res.status} en ${path.split("?")[0]}`);
      err.status = res.status;
      throw err;
    }
    const text = await res.text();
    return { status: res.status, data: text ? JSON.parse(text) : null };
  }

  function trackFromApi(t) {
    if (!t || !t.id || (t.type && t.type !== "track") || t.is_local) return null;
    return {
      id: t.id,
      title: t.name,
      artist: (t.artists || []).map((a) => a.name).join(", "),
      album: t.album?.name || "",
      durationMs: t.duration_ms || 0,
    };
  }

  async function readViaApi(playlistId) {
    const meta = (await api(`/playlists/${playlistId}?fields=name`)).data;
    const tracks = [];
    // Desde febrero de 2026 la ruta es /items (antes /tracks). Probar las dos.
    for (const route of ["items", "tracks"]) {
      try {
        let offset = 0;
        for (;;) {
          const page = (await api(`/playlists/${playlistId}/${route}?limit=100&offset=${offset}`)).data;
          const items = page?.items || [];
          for (const it of items) {
            const t = trackFromApi(it.item || it.track);
            if (t) tracks.push(t);
          }
          offset += items.length;
          if (!page?.next || !items.length) break;
        }
        break;
      } catch (e) {
        if (route === "tracks" || ![403, 404].includes(e.status)) throw e;
      }
    }
    return { name: meta?.name || "", tracks, via: "api" };
  }

  // ---------- página ----------
  const onPlaylistPage = (id) => location.pathname.replace(/^\/intl-[a-z-]+/i, "") === `/playlist/${id}`;

  function rowData(row) {
    const link = row.querySelector('a[href*="/track/"]');
    const id = link?.getAttribute("href")?.match(/\/track\/([A-Za-z0-9]{22})/)?.[1];
    if (!id) return null;
    const index = Number(row.closest('[role="row"]')?.getAttribute("aria-rowindex")) || undefined;
    const artist = [...row.querySelectorAll('a[href*="/artist/"]')].map((a) => clean(a.textContent)).filter(Boolean);
    const album = clean(row.querySelector('a[href*="/album/"]')?.textContent);
    const times = [...row.querySelectorAll("div, span")].map((el) => el.childElementCount === 0 && clean(el.textContent)).filter((t) => t && /^\d+:\d{2}$/.test(t));
    return { index, id, title: clean(link.textContent), artist: [...new Set(artist)].join(", "), album, durationMs: parseTime(times.at(-1)) };
  }

  const rows = () => [...document.querySelectorAll('[data-testid="tracklist-row"]')];

  async function readViaPage(msg) {
    if (!onPlaylistPage(msg.playlistId)) N.navigateAndResume(`/playlist/${msg.playlistId}`, msg);
    const first = await waitFor(() => rows()[0], 20000);
    if (!first) throw new Error("la página de la playlist no muestra canciones");
    const name = clean(document.querySelector('[data-testid="entityTitle"], main h1')?.textContent);
    const tracks = await N.scrollCollect(N.scrollParent(first), () => rows().map(rowData));
    return { name, tracks, via: "página" };
  }

  async function readPlaylist(msg) {
    try {
      const data = await readViaApi(msg.playlistId);
      if (data.tracks.length) return data;
      log("la API no devolvió canciones; leyendo la página");
    } catch (e) {
      log(`API no disponible para leer la playlist (${e.message}); leyendo la página`);
    }
    return readViaPage(msg);
  }

  // ---------- reproductor ----------
  function nowPlayingId() {
    const scope = document.querySelector('[data-testid="now-playing-widget"]') || document.querySelector("footer") || document;
    for (const a of scope.querySelectorAll('a[href*="track"]')) {
      const href = decodeURIComponent(a.getAttribute("href") || "");
      const m = href.match(/spotify:track:([A-Za-z0-9]{22})/) || href.match(/\/track\/([A-Za-z0-9]{22})/);
      if (m) return m[1];
    }
    return "";
  }

  function isPlaying() {
    const ps = navigator.mediaSession?.playbackState;
    if (ps === "playing") return true;
    if (ps === "paused") return false;
    const m = N.mainMedia();
    if (m) return !m.paused && !m.ended;
    const label = document.querySelector('[data-testid="control-button-playpause"]')?.getAttribute("aria-label") || "";
    return /paus/i.test(label);
  }

  function state() {
    const md = navigator.mediaSession?.metadata;
    const pos = document.querySelector('[data-testid="playback-position"]')?.textContent;
    const dur = document.querySelector('[data-testid="playback-duration"]')?.textContent;
    const fromPage = location.pathname.match(/\/playlist\/([A-Za-z0-9]{22})/)?.[1] || "";
    return {
      id: nowPlayingId(),
      title: md?.title || clean(document.querySelector('[data-testid="context-item-link"]')?.textContent),
      artist: md?.artist || "",
      album: md?.album || "",
      playing: isPlaying(),
      positionMs: parseTime(pos),
      durationMs: parseTime(dur),
      playlistId: context || fromPage,
    };
  }

  function clickPlayPause(wantPlaying) {
    if (isPlaying() === wantPlaying) return true;
    const b = document.querySelector('[data-testid="control-button-playpause"]');
    if (b) {
      b.click();
      return true;
    }
    return false;
  }

  async function play() {
    if (!clickPlayPause(true)) await api("/me/player/play", { method: "PUT", allow: [404] }).catch(() => {});
  }
  async function pause() {
    if (!clickPlayPause(false)) await api("/me/player/pause", { method: "PUT", allow: [404] }).catch(() => {});
  }

  // Dispositivo de Spotify Connect de esta pestaña.
  async function webPlayerDevice() {
    const devices = (await api("/me/player/devices")).data?.devices || [];
    const web = devices.filter((d) => /web player/i.test(d.name));
    return (web.find((d) => d.is_active) || web[0] || null)?.id || null;
  }

  async function playViaApi(msg) {
    const device = await webPlayerDevice();
    if (!device) throw new Error("no veo este reproductor web en Spotify Connect");
    const path = `/me/player/play?device_id=${encodeURIComponent(device)}`;
    try {
      await api(path, {
        method: "PUT",
        body: msg.playlistId
          ? { context_uri: `spotify:playlist:${msg.playlistId}`, offset: { uri: `spotify:track:${msg.id}` }, position_ms: 0 }
          : { uris: [`spotify:track:${msg.id}`] },
      });
    } catch (e) {
      // La canción ya no está en la playlist (o la playlist no deja usarse como contexto): tocarla suelta.
      await api(path, { method: "PUT", body: { uris: [`spotify:track:${msg.id}`] } });
    }
  }

  async function playViaPage(msg) {
    if (msg.playlistId && !onPlaylistPage(msg.playlistId)) N.navigateAndResume(`/playlist/${msg.playlistId}`, msg);
    const first = await waitFor(() => rows()[0], 20000);
    if (!first) throw new Error("la página de la playlist no muestra canciones");
    const scroller = N.scrollParent(first);
    const find = () => rows().find((r) => r.querySelector(`a[href*="/track/${msg.id}"]`));
    let row = find();
    scroller.scrollTop = 0;
    for (let i = 0; !row && i < 400; i++) {
      const before = scroller.scrollTop;
      scroller.scrollTop += scroller.clientHeight * 0.8;
      await sleep(250);
      row = find();
      if (scroller.scrollTop === before) break;
    }
    if (!row) throw new Error("no encuentro la canción en la página de la playlist");
    row.scrollIntoView({ block: "center" });
    await sleep(200);
    N.dblclick(row);
  }

  async function playTrack(msg) {
    if (msg.playlistId) context = msg.playlistId;
    if (nowPlayingId() === msg.id) return play();
    try {
      await playViaApi(msg);
    } catch (e) {
      if (e.navigating) throw e;
      log(`API no pudo reproducir (${e.message}); usando la página`);
      await playViaPage(msg);
    }
  }

  N.register({ service: "spotify", state, play, pause, playTrack, readPlaylist });
})();
