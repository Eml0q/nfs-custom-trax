// TIDAL (listen.tidal.com). Lee las playlists con la API de TIDAL usando el token de la propia página,
// y reproduce haciendo doble clic en la fila de la canción. Todo lo que depende de la página está aquí.
(() => {
  const N = window.NFSCT;
  if (!N) return;
  const { clean, sleep, waitFor, parseTime, log } = N;
  let context = "";

  // ---------- API ----------
  const tidalHost = (host) => /(^|\.)tidal\.com$/.test(host);

  function apiBase() {
    for (const url of [...N.seenUrls].reverse()) {
      const m = url.match(/^(https:\/\/[a-z0-9.-]*tidal\.com)\/v1\//i);
      if (m) return m[1] + "/v1";
    }
    return "https://api.tidal.com/v1";
  }

  function countryCode() {
    for (const url of [...N.seenUrls].reverse()) {
      try {
        const cc = new URL(url).searchParams.get("countryCode");
        if (cc) return cc;
      } catch (e) {}
    }
    return "";
  }

  async function api(path, params = {}) {
    const auth = N.token(tidalHost) || (await waitFor(() => N.token(tidalHost), 15000));
    if (!auth) throw new Error("todavía no tengo el token de TIDAL (¿sesión iniciada?)");
    let cc = countryCode();
    if (!cc) {
      const s = await fetch(`${apiBase()}/sessions`, { headers: { authorization: auth.authorization } }).then((r) => (r.ok ? r.json() : null)).catch(() => null);
      cc = s?.countryCode || "US";
    }
    const q = new URLSearchParams({ countryCode: cc, locale: navigator.language || "en_US", deviceType: "BROWSER", ...params });
    const res = await fetch(`${apiBase()}${path}?${q}`, { headers: { authorization: auth.authorization } });
    if (!res.ok) {
      const err = new Error(`API ${res.status} en ${path}`);
      err.status = res.status;
      throw err;
    }
    return res.json();
  }

  function trackFromApi(t) {
    if (!t || t.id == null || !t.title) return null;
    const title = t.version ? `${t.title} (${t.version})` : t.title;
    return {
      id: String(t.id),
      title,
      artist: (t.artists || []).map((a) => a.name).join(", ") || t.artist?.name || "",
      album: t.album?.title || "",
      durationMs: (t.duration || 0) * 1000,
    };
  }

  async function readViaApi(uuid) {
    const meta = await api(`/playlists/${uuid}`);
    const tracks = [];
    // /items trae canciones y vídeos; /tracks solo canciones. Probar /items primero.
    for (const route of ["items", "tracks"]) {
      try {
        let offset = 0;
        for (;;) {
          const page = await api(`/playlists/${uuid}/${route}`, { offset, limit: 100 });
          const items = page?.items || [];
          for (const it of items) {
            if (it.type && it.type !== "track") continue;
            const t = trackFromApi(it.item || it);
            if (t) tracks.push(t);
          }
          offset += items.length;
          if (!items.length || offset >= (page.totalNumberOfItems || 0)) break;
        }
        break;
      } catch (e) {
        if (route === "tracks" || ![400, 404].includes(e.status)) throw e;
      }
    }
    return { name: meta?.title || "", tracks, via: "api" };
  }

  // ---------- página ----------
  // El reproductor puede estar en listen.tidal.com/playlist/... o en tidal.com/browse/playlist/...
  const onPlaylistPage = (uuid) => new RegExp(`^(/browse)?/playlist/${uuid}/?$`, "i").test(location.pathname);
  const playerPath = (kind, id) => `${location.pathname.startsWith("/browse") || location.hostname !== "listen.tidal.com" ? "/browse" : ""}/${kind}/${id}`;
  const rows = () => [...document.querySelectorAll("[data-track-id]")].filter((r) => !r.closest('[data-test="footer-player"], #footerPlayer'));

  function rowData(row) {
    const id = row.getAttribute("data-track-id");
    if (!id) return null;
    const index = Number(row.getAttribute("data-index") ?? row.closest("[data-index]")?.getAttribute("data-index"));
    const title = clean(row.querySelector('[data-test="table-cell-title"]')?.textContent || row.querySelector('a[href*="/track/"], [class*="title"]')?.textContent);
    const artist = [...row.querySelectorAll('a[href*="/artist/"]')].map((a) => clean(a.textContent));
    const album = clean(row.querySelector('a[href*="/album/"]')?.textContent);
    const time = clean(row.querySelector('[data-test="duration"], time')?.textContent);
    return { index: Number.isFinite(index) ? index : undefined, id, title, artist: [...new Set(artist)].join(", "), album, durationMs: parseTime(time) };
  }

  async function goToPlaylist(msg) {
    if (onPlaylistPage(msg.playlistId)) return;
    // TIDAL es una SPA con react-router: intentar sin recargar.
    history.pushState({}, "", playerPath("playlist", msg.playlistId));
    window.dispatchEvent(new PopStateEvent("popstate", { state: {} }));
    if (await waitFor(() => onPlaylistPage(msg.playlistId) && rows()[0], 6000)) return;
    N.navigateAndResume(playerPath("playlist", msg.playlistId), msg);
  }

  async function readViaPage(msg) {
    await goToPlaylist(msg);
    const first = await waitFor(() => rows()[0], 20000);
    if (!first) throw new Error("la página de la playlist no muestra canciones");
    const name = clean(document.querySelector('[data-test="playlist-title"], main h1, h1')?.textContent);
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
  const footer = () => document.querySelector('[data-test="footer-player"], #footerPlayer, footer');

  function nowPlayingId() {
    const f = footer();
    const a = f?.querySelector('a[href*="/track/"]');
    const m = a?.getAttribute("href")?.match(/\/track\/(\d+)/);
    if (m) return m[1];
    return f?.querySelector("[data-track-id]")?.getAttribute("data-track-id") || "";
  }

  function isPlaying() {
    const ps = navigator.mediaSession?.playbackState;
    if (ps === "playing") return true;
    if (ps === "paused") return false;
    const m = N.mainMedia();
    if (m) return !m.paused && !m.ended;
    return !!footer()?.querySelector('[data-test="pause"]');
  }

  function state() {
    const md = navigator.mediaSession?.metadata;
    const f = footer();
    const fromPage = location.pathname.match(/\/playlist\/([0-9a-f-]{36})/i)?.[1] || "";
    return {
      id: nowPlayingId(),
      title: md?.title || clean(f?.querySelector('[data-test="footer-track-title"]')?.textContent),
      artist: md?.artist || "",
      album: md?.album || "",
      playing: isPlaying(),
      positionMs: parseTime(f?.querySelector('[data-test="current-time"]')?.textContent),
      durationMs: parseTime(f?.querySelector('[data-test="duration"]')?.textContent),
      playlistId: context || fromPage,
    };
  }

  function clickControl(wantPlaying) {
    if (isPlaying() === wantPlaying) return;
    const f = footer();
    const b = f?.querySelector(wantPlaying ? '[data-test="play"]' : '[data-test="pause"]');
    if (b) return b.click();
    const m = N.mainMedia();
    if (m) wantPlaying ? m.play().catch(() => {}) : m.pause();
  }

  const play = () => clickControl(true);
  const pause = () => clickControl(false);

  // Busca la fila de la canción en la playlist abierta. La lista es virtual (solo existen las filas visibles),
  // así que se recorre llevando a la vista la última fila hasta que deja de aparecer ninguna nueva. No depende
  // de saber qué elemento hace scroll (en tidal.com y en listen.tidal.com es distinto).
  async function findRow(id) {
    const first = await waitFor(() => rows()[0], 20000);
    if (!first) return null;
    const find = () => rows().find((r) => r.getAttribute("data-track-id") === String(id));
    let row = find();
    if (row) return row;
    const edgeId = (pick) => pick(rows())?.getAttribute("data-track-id") || "";
    // Arriba del todo.
    for (let i = 0, stable = 0; i < 200 && stable < 3; i++) {
      const before = edgeId((r) => r[0]);
      rows()[0]?.scrollIntoView({ block: "end" });
      await sleep(150);
      if ((row = find())) return row;
      stable = edgeId((r) => r[0]) === before ? stable + 1 : 0;
    }
    // Y hacia abajo.
    for (let i = 0, stable = 0; i < 1500 && stable < 4; i++) {
      const before = edgeId((r) => r[r.length - 1]);
      rows()[rows().length - 1]?.scrollIntoView({ block: "start" });
      await sleep(200);
      if ((row = find())) return row;
      stable = edgeId((r) => r[r.length - 1]) === before ? stable + 1 : 0;
    }
    return null;
  }

  async function playTrack(msg) {
    if (msg.playlistId) context = msg.playlistId;
    if (nowPlayingId() === String(msg.id)) return play();
    if (msg.playlistId) await goToPlaylist(msg);
    const row = await findRow(msg.id);
    // Siempre dentro de la playlist: abrir la canción suelta reproduce su álbum, no la canción.
    if (!row) throw new Error(`no encuentro la canción ${msg.id} en la playlist`);
    row.scrollIntoView({ block: "center" });
    await sleep(200);
    N.dblclick(row);
    if (await waitFor(() => nowPlayingId() === String(msg.id), 2500)) return;
    const b = row.querySelector('button[data-test*="play"], [data-test="play-button"]');
    if (b) b.click();
  }

  N.register({ service: "tidal", state, play, pause, playTrack, readPlaylist });
})();
