// Base común para los scripts de cada sitio. Corre en el mundo de la página (MAIN) desde document_start,
// para poder ver el reproductor de cada servicio y las peticiones que hace su propia página.
//
// Cada sitio llama a NFSCT.register({...}) con:
//   service            "spotify" | "ytmusic" | "tidal"
//   state()            -> { id, title, artist, album, playing, positionMs, durationMs, playlistId }
//   play(), pause()
//   playTrack(cmd)     -> Promise; cmd = { playlistId, id }
//   readPlaylist(cmd)  -> Promise<{ name, tracks:[{id,title,artist,album,durationMs}] }>
//   setVolume(v)       opcional; si no está se usa el volumen del <video>/<audio> de la página
(() => {
  if (window.NFSCT) return;

  const post = (msg) => window.postMessage({ source: "nfsct-page", msg }, location.origin);
  const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
  const clean = (s) => String(s || "").replace(/\s+/g, " ").trim();

  // "3:45" o "1:02:03" -> ms
  function parseTime(text) {
    const m = clean(text).match(/^-?(\d+):(\d{2})(?::(\d{2}))?$/);
    if (!m) return 0;
    const [h, mm, ss] = m[3] !== undefined ? [+m[1], +m[2], +m[3]] : [0, +m[1], +m[2]];
    return ((h * 60 + mm) * 60 + ss) * 1000;
  }

  async function waitFor(fn, timeoutMs = 10000, everyMs = 250) {
    const end = Date.now() + timeoutMs;
    for (;;) {
      let value;
      try {
        value = fn();
      } catch (e) {}
      if (value) return value;
      if (Date.now() > end) return null;
      await sleep(everyMs);
    }
  }

  // ---------- peticiones de la página: guardar su token para usar la API del propio servicio ----------
  const auth = new Map(); // host -> { authorization, headers, at }
  const seenUrls = []; // últimas URLs pedidas (para sacar countryCode, base de la API, etc.)

  function headerValue(headers, name) {
    if (!headers) return "";
    try {
      if (headers instanceof Headers) return headers.get(name) || "";
      if (Array.isArray(headers)) {
        const row = headers.find((h) => String(h[0]).toLowerCase() === name);
        return row ? row[1] : "";
      }
      for (const k of Object.keys(headers)) if (k.toLowerCase() === name) return headers[k];
    } catch (e) {}
    return "";
  }

  function remember(url, headers) {
    try {
      const u = new URL(url, location.href);
      seenUrls.push(u.href);
      if (seenUrls.length > 200) seenUrls.splice(0, 100);
      const authorization = headerValue(headers, "authorization");
      if (authorization) {
        const extra = {};
        for (const name of ["x-goog-authuser", "x-goog-visitor-id", "x-goog-pageid", "client-token", "x-tidal-token"]) {
          const v = headerValue(headers, name);
          if (v) extra[name] = v;
        }
        auth.set(u.host, { authorization, headers: extra, at: Date.now() });
      }
    } catch (e) {}
  }

  const realFetch = window.fetch;
  window.fetch = function (input, init) {
    try {
      const url = typeof input === "string" ? input : input?.url;
      const headers = init?.headers || (input instanceof Request ? input.headers : null);
      if (url) remember(url, headers);
    } catch (e) {}
    return realFetch.apply(this, arguments);
  };
  const xhrOpen = XMLHttpRequest.prototype.open;
  const xhrSetHeader = XMLHttpRequest.prototype.setRequestHeader;
  XMLHttpRequest.prototype.open = function (method, url) {
    this.__nfsctUrl = url;
    this.__nfsctHeaders = {};
    return xhrOpen.apply(this, arguments);
  };
  XMLHttpRequest.prototype.setRequestHeader = function (name, value) {
    try {
      this.__nfsctHeaders[String(name).toLowerCase()] = value;
      if (String(name).toLowerCase() === "authorization") remember(this.__nfsctUrl, this.__nfsctHeaders);
    } catch (e) {}
    return xhrSetHeader.apply(this, arguments);
  };

  // Token más reciente de un host (o de cualquiera que cumpla la condición).
  function token(match) {
    let best = null;
    for (const [host, v] of auth) {
      if ((typeof match === "string" ? host === match : match(host)) && (!best || v.at > best.at)) best = v;
    }
    return best;
  }

  // ---------- elementos de audio/vídeo (algunos sitios no los meten en el DOM) ----------
  const media = new Set();
  const realCreate = Document.prototype.createElement;
  Document.prototype.createElement = function (tag) {
    const el = realCreate.apply(this, arguments);
    const t = String(tag).toLowerCase();
    if (t === "audio" || t === "video") media.add(el);
    return el;
  };
  const RealAudio = window.Audio;
  if (RealAudio) {
    window.Audio = function (...args) {
      const el = new RealAudio(...args);
      media.add(el);
      return el;
    };
    window.Audio.prototype = RealAudio.prototype;
  }
  function mediaElements() {
    for (const el of document.querySelectorAll("audio, video")) media.add(el);
    return [...media];
  }
  // El que está sonando, o el que tiene algo cargado.
  function mainMedia() {
    const all = mediaElements();
    return all.find((m) => !m.paused && !m.ended) || all.find((m) => m.currentSrc || m.src || m.srcObject) || null;
  }

  // ---------- lectura de listas virtualizadas desplazándolas ----------
  // scroller: elemento con scroll; readVisible(): filas visibles como [{index?, id, ...}].
  async function scrollCollect(scroller, readVisible, { expected = 0, stableRounds = 6, maxMs = 180000 } = {}) {
    const byId = new Map();
    const start = Date.now();
    let stable = 0;
    scroller.scrollTop = 0;
    await sleep(600);
    while (Date.now() - start < maxMs) {
      const before = byId.size;
      for (const row of readVisible()) if (row?.id && !byId.has(row.id)) byId.set(row.id, row);
      if (expected && byId.size >= expected) break;
      const atBottom = scroller.scrollTop + scroller.clientHeight >= scroller.scrollHeight - 4;
      stable = byId.size === before && atBottom ? stable + 1 : 0;
      if (stable >= stableRounds) break;
      scroller.scrollTop += Math.max(200, scroller.clientHeight * 0.8);
      await sleep(350);
    }
    const rows = [...byId.values()];
    if (rows.every((r) => typeof r.index === "number")) rows.sort((a, b) => a.index - b.index);
    return rows.map(({ index, ...t }) => t);
  }

  // Ancestro con scroll vertical.
  function scrollParent(el) {
    for (let p = el?.parentElement; p; p = p.parentElement) {
      const s = getComputedStyle(p);
      if (/(auto|scroll|overlay)/.test(s.overflowY) && p.scrollHeight > p.clientHeight + 10) return p;
    }
    return document.scrollingElement;
  }

  // Doble clic "de verdad" (eventos de ratón completos) sobre una fila.
  function dblclick(el) {
    const r = el.getBoundingClientRect();
    const opts = { bubbles: true, cancelable: true, view: window, clientX: r.left + 20, clientY: r.top + r.height / 2 };
    for (const type of ["mousedown", "mouseup", "click", "mousedown", "mouseup", "click"]) {
      el.dispatchEvent(new MouseEvent(type, { ...opts, detail: type === "click" ? 1 : 1 }));
    }
    el.dispatchEvent(new MouseEvent("dblclick", { ...opts, detail: 2 }));
  }

  // ---------- registro del sitio y bucle de estado ----------
  let site = null;
  let endGuard = true;
  let lastCommandAt = 0;
  let expectedId = ""; // la canción que pidió el juego
  let lastId = "";
  let heldId = ""; // canción que paramos al final para que el servicio no pase a otra sola
  let volumeFactor = 1;
  const baseVolume = new WeakMap();
  const log = (text) => post({ type: "log", text: `[${site?.service || "?"}] ${text}` });

  function applyVolume() {
    for (const m of mediaElements()) {
      if (volumeFactor >= 0.999) {
        if (baseVolume.has(m)) {
          m.volume = baseVolume.get(m);
          baseVolume.delete(m);
        }
        continue;
      }
      if (!baseVolume.has(m)) baseVolume.set(m, m.volume);
      const want = baseVolume.get(m) * volumeFactor;
      if (Math.abs(m.volume - want) > 0.01) m.volume = want;
    }
  }

  function tick() {
    if (!site) return;
    let s;
    try {
      s = site.state() || {};
    } catch (e) {
      return;
    }
    const m = mainMedia();
    if (!s.durationMs && m && isFinite(m.duration)) s.durationMs = Math.round(m.duration * 1000);
    if (!s.positionMs && m && isFinite(m.currentTime)) s.positionMs = Math.round(m.currentTime * 1000);
    if (s.playing === undefined) s.playing = !!m && !m.paused && !m.ended;
    const id = s.id || `${s.title}|${s.artist}`;
    const sinceCommand = Date.now() - lastCommandAt;
    const remaining = s.durationMs > 0 ? s.durationMs - s.positionMs : Infinity;
    let ended = false;

    // Cambió de canción sin que el juego lo pidiera: autoplay/radio/automix del servicio.
    if (lastId && id !== lastId && s.title && sinceCommand > 5000 && (!expectedId || s.id !== expectedId)) {
      if (endGuard && s.playing) {
        site.pause();
        log(`el servicio pasó solo a "${s.title}"; pausado hasta que el juego elija`);
      }
      heldId = id;
    }
    if (s.title) lastId = id;

    if (s.durationMs > 0 && remaining <= 1000 && sinceCommand > 2500) ended = true;
    if (endGuard && s.playing && s.durationMs > 0 && remaining <= 400 && sinceCommand > 2500) {
      site.pause();
      heldId = id;
    }
    if (heldId && heldId === id && !s.playing) ended = true;
    if (heldId && heldId !== id) heldId = "";

    if (volumeFactor < 0.999 || site.__volumeTouched) {
      if (site.setVolume) site.setVolume(volumeFactor);
      else applyVolume();
      site.__volumeTouched = volumeFactor < 0.999;
    }

    post({
      type: "state",
      service: site.service,
      playlistId: s.playlistId || "",
      id: s.id || "",
      title: clean(s.title),
      artist: clean(s.artist),
      album: clean(s.album),
      playing: !!s.playing,
      positionMs: Math.max(0, Math.floor((s.positionMs || 0) / 1000) * 1000), // al segundo: menos mensajes
      durationMs: Math.max(0, Math.round(s.durationMs || 0)),
      ended,
    });
  }

  async function handle(msg) {
    const reply = (ok, extra = {}) => post({ type: "reply", reqId: msg.reqId, cmd: msg.cmd, ok, ...extra });
    try {
      switch (msg.cmd) {
        case "options":
          endGuard = msg.endGuard !== false;
          return;
        case "play":
          lastCommandAt = Date.now();
          heldId = "";
          await site.play();
          return reply(true);
        case "pause":
          lastCommandAt = Date.now();
          await site.pause();
          return reply(true);
        case "setVolume":
          volumeFactor = Math.max(0, Math.min(1, Number(msg.value)));
          if (!(volumeFactor >= 0)) volumeFactor = 1;
          site.__volumeTouched = true;
          tick();
          return reply(true);
        case "playTrack": {
          lastCommandAt = Date.now();
          expectedId = msg.id;
          heldId = "";
          await site.playTrack(msg);
          lastCommandAt = Date.now();
          // Comprobar que de verdad suena (el navegador bloquea el audio hasta el primer clic en la pestaña).
          const playing = await waitFor(() => {
            const s = site.state();
            const m = mainMedia();
            return (s.playing ?? (m && !m.paused)) && (!s.id || s.id === msg.id);
          }, 6000);
          lastCommandAt = Date.now();
          if (playing) return reply(true);
          const s = site.state();
          if (s.id && s.id !== msg.id) return reply(false, { error: `no pude cambiar a la canción ${msg.id}` });
          return reply(false, { error: "la canción no arranca: pulsa play una vez en la pestaña para que el navegador permita el audio" });
        }
        case "readPlaylist": {
          const data = await site.readPlaylist(msg);
          const tracks = (data?.tracks || [])
            .filter((t) => t && t.id && t.title)
            .map((t) => ({
              id: String(t.id),
              title: clean(t.title),
              artist: clean(t.artist),
              album: clean(t.album),
              durationMs: Math.max(0, Math.round(t.durationMs || 0)),
            }));
          if (!tracks.length) throw new Error("no encontré canciones en la playlist");
          log(`playlist ${msg.playlistId}: ${tracks.length} canciones (${data.via || "?"})`);
          return reply(true, { name: clean(data.name), tracks });
        }
      }
    } catch (e) {
      if (e?.navigating) return; // la página se recarga; el sitio retoma el comando al volver
      log(`error en ${msg.cmd}: ${e?.message || e}`);
      reply(false, { error: String(e?.message || e) });
    }
  }

  // Comandos que sobreviven a una recarga de la página (cuando hay que navegar a la playlist).
  const PENDING = "nfsct-pending";
  function navigateAndResume(url, msg) {
    sessionStorage.setItem(PENDING, JSON.stringify({ msg, at: Date.now() }));
    location.assign(url);
    const err = new Error("navegando");
    err.navigating = true;
    throw err;
  }

  window.addEventListener("message", (event) => {
    if (event.source !== window || event.data?.source !== "nfsct-ext") return;
    if (site) handle(event.data.msg || {});
  });

  window.NFSCT = {
    register(s) {
      site = s;
      setInterval(tick, 250); // rápido para parar justo al final de la canción
      const raw = sessionStorage.getItem(PENDING);
      if (raw) {
        sessionStorage.removeItem(PENDING);
        try {
          const { msg, at } = JSON.parse(raw);
          if (Date.now() - at < 60000) setTimeout(() => handle(msg), 1500);
        } catch (e) {}
      }
    },
    log,
    sleep,
    clean,
    parseTime,
    waitFor,
    token,
    seenUrls,
    mainMedia,
    mediaElements,
    scrollCollect,
    scrollParent,
    dblclick,
    navigateAndResume,
  };
})();
