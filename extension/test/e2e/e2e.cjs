// Prueba de extremo a extremo con páginas falsas de los tres servicios y un "juego" falso (servidor WebSocket).
const path = require("path");
const { chromium } = require("playwright");
const { WebSocketServer } = require("ws");
const EXT = path.resolve(__dirname, "../..");
const PORT = 26541;

const wait = (ms) => new Promise((r) => setTimeout(r, ms));
let fails = 0;
const check = (cond, label) => {
  console.log(`${cond ? "OK  " : "FAIL"} ${label}`);
  if (!cond) fails++;
};

(async () => {
  const { ytFirst, ytSecond } = await import(path.join(EXT, "test/fixtures.mjs"));

  // ---------- juego falso ----------
  const fromExt = [];
  let sock = null;
  const wss = new WebSocketServer({ port: PORT, host: "127.0.0.1" });
  wss.on("connection", (s, req) => {
    sock = s;
    fromExt.push({ type: "_origin", origin: req.headers.origin });
    s.on("message", (d) => fromExt.push(JSON.parse(d.toString())));
  });
  const toExt = (m) => sock.send(JSON.stringify(m));
  const waitMsg = async (pred, ms = 15000) => {
    const end = Date.now() + ms;
    while (Date.now() < end) {
      const m = [...fromExt].reverse().find(pred);
      if (m) return m;
      await wait(100);
    }
    return null;
  };

  const ctx = await chromium.launchPersistentContext("", {
    headless: true, channel: "chromium",
    args: [`--disable-extensions-except=${EXT}`, `--load-extension=${EXT}`, "--autoplay-policy=no-user-gesture-required"],
  });

  // ---------- YouTube Music falso ----------
  const ytPage = `<!doctype html><html><body><ytmusic-app><div id="movie_player"></div></ytmusic-app><script>
    window.ytcfg = { get: (k) => ({ INNERTUBE_CONTEXT: { client: { clientName: "WEB_REMIX", clientVersion: "1.0" } }, INNERTUBE_API_KEY: "K" })[k] };
    const P = document.getElementById("movie_player");
    window.fake = { id: "", state: 2, t: 0, d: 200, vol: 80, pauses: 0 };
    const meta = { aaaaaaaaaa1: ["Riders on the Storm", "Snoop Dogg"], aaaaaaaaaa3: ["Lose Control", "Felix"], auto0000001: ["Automix", "Otro"] };
    function setTrack(id) { fake.id = id; fake.t = 0; fake.state = 1; navigator.mediaSession.metadata = new MediaMetadata({ title: meta[id][0], artist: meta[id][1] }); }
    window.setTrack = setTrack;
    Object.assign(P, {
      getVideoData: () => ({ video_id: fake.id }), getPlayerState: () => fake.state,
      playVideo: () => { fake.state = 1; }, pauseVideo: () => { fake.state = 2; fake.pauses++; },
      getCurrentTime: () => fake.t, getDuration: () => fake.d, getVolume: () => fake.vol, setVolume: (v) => { fake.vol = v; },
    });
    document.querySelector("ytmusic-app").addEventListener("yt-navigate", (e) => setTrack(e.detail.endpoint.watchEndpoint.videoId));
    fetch("/youtubei/v1/next", { method: "POST", headers: { authorization: "SAPISIDHASH 1_abc", "x-goog-authuser": "0" } });
  </script></body></html>`;
  let ytAuth = "";
  await ctx.route("https://music.youtube.com/**", async (route) => {
    const req = route.request();
    if (req.url().includes("/youtubei/v1/browse")) {
      ytAuth = req.headers()["authorization"] || "";
      const body = JSON.parse(req.postData());
      return route.fulfill({ json: body.continuation ? ytSecond : ytFirst });
    }
    if (req.url().includes("/youtubei/")) return route.fulfill({ json: {} });
    return route.fulfill({ contentType: "text/html", body: ytPage });
  });

  // ---------- Spotify falso ----------
  const SP_PL = "37i9dQZF1DXcBWIGoYBM5M";
  const spPage = `<!doctype html><html><body><div data-testid="now-playing-widget"><a data-testid="context-item-link" href="#"></a></div>
    <span data-testid="playback-position">0:00</span><span data-testid="playback-duration">3:00</span>
    <button data-testid="control-button-playpause" onclick="navigator.mediaSession.playbackState = navigator.mediaSession.playbackState === 'playing' ? 'paused' : 'playing'"></button>
    <script>
      navigator.mediaSession.playbackState = "paused";
      window.spSet = (id, title) => { const a = document.querySelector('[data-testid="context-item-link"]'); a.href = "/album/x?highlight=spotify:track:" + id; a.textContent = title;
        navigator.mediaSession.metadata = new MediaMetadata({ title, artist: "Artista" }); navigator.mediaSession.playbackState = "playing"; };
      fetch("https://api-partner.spotify.com/pathfinder/v1/query", { headers: { authorization: "Bearer SPTOKEN" } });
    </script></body></html>`;
  let spPlayBody = null;
  let spPage_ = null;
  await ctx.route("https://open.spotify.com/**", (route) => route.fulfill({ contentType: "text/html", body: spPage }));
  await ctx.route("https://api-partner.spotify.com/**", (route) => route.fulfill({ json: {}, headers: { "access-control-allow-origin": "*", "access-control-allow-headers": "*" } }));
  const cors = { "access-control-allow-origin": "*", "access-control-allow-headers": "*", "access-control-allow-methods": "*" };
  await ctx.route("https://api.spotify.com/**", async (route) => {
    const req = route.request();
    if (req.method() === "OPTIONS") return route.fulfill({ status: 204, headers: cors });
    if (req.headers()["authorization"] !== "Bearer SPTOKEN") return route.fulfill({ status: 401, headers: cors });
    const u = new URL(req.url());
    if (u.pathname === `/v1/playlists/${SP_PL}`) return route.fulfill({ json: { name: "Drift" }, headers: cors });
    if (u.pathname === `/v1/playlists/${SP_PL}/items`) {
      const offset = +u.searchParams.get("offset");
      const items = offset === 0
        ? [{ item: { id: "4uLU6hMCjMI75M1A2tKUQC", name: "Tokyo Drift", artists: [{ name: "Teriyaki Boyz" }], album: { name: "TFTD" }, duration_ms: 180000, type: "track" } },
           { item: { id: null, name: "Local", is_local: true } },
           { item: { id: "5uLU6hMCjMI75M1A2tKUQC", name: "Episodio", type: "episode" } }]
        : [{ item: { id: "6uLU6hMCjMI75M1A2tKUQC", name: "Dragon", artists: [{ name: "Ya" }], album: { name: "Z" }, duration_ms: 200000, type: "track" } }];
      return route.fulfill({ json: { items, next: offset === 0 ? "more" : null }, headers: cors });
    }
    if (u.pathname === "/v1/me/player/devices") return route.fulfill({ json: { devices: [{ id: "dev1", name: "Web Player (Chrome)", is_active: false }] }, headers: cors });
    if (u.pathname === "/v1/me/player/play") {
      spPlayBody = { device: u.searchParams.get("device_id"), ...JSON.parse(req.postData()) };
      spPage_?.evaluate(() => spSet("6uLU6hMCjMI75M1A2tKUQC", "Dragon")).catch(() => {});
      return route.fulfill({ status: 204, headers: cors });
    }
    return route.fulfill({ status: 404, headers: cors });
  });

  // ---------- TIDAL falso ----------
  const TD_PL = "36ea71a8-445e-41a4-82ab-6628c581535d";
  const tdPage = `<!doctype html><html><body><main><div id="list" style="height:200px;overflow:auto"></div></main>
    <div data-test="footer-player"><a id="cur" href="#"></a><span data-test="current-time">0:00</span><span data-test="duration">4:00</span></div>
    <script>
      navigator.mediaSession.playbackState = "paused";
      const list = document.getElementById("list");
      for (const [id, t] of [["111", "Uno"], ["222", "Dos"]]) {
        const r = document.createElement("div"); r.setAttribute("data-track-id", id); r.style.height = "40px"; r.textContent = t;
        r.addEventListener("dblclick", () => { document.getElementById("cur").href = "/track/" + id; navigator.mediaSession.metadata = new MediaMetadata({ title: t, artist: "A" }); navigator.mediaSession.playbackState = "playing"; });
        list.append(r);
      }
      fetch("https://api.tidal.com/v1/users/1?countryCode=ES", { headers: { authorization: "Bearer TDTOKEN" } });
    </script></body></html>`;
  await ctx.route("https://listen.tidal.com/**", (route) => route.fulfill({ contentType: "text/html", body: tdPage }));
  await ctx.route("https://tidal.com/**", (route) => route.fulfill({ contentType: "text/html", body: tdPage }));
  await ctx.route("https://api.tidal.com/**", async (route) => {
    const req = route.request();
    if (req.method() === "OPTIONS") return route.fulfill({ status: 204, headers: cors });
    const u = new URL(req.url());
    if (req.headers()["authorization"] !== "Bearer TDTOKEN" || u.searchParams.get("countryCode") !== "ES") return route.fulfill({ status: 401, headers: cors });
    if (u.pathname === `/v1/playlists/${TD_PL}`) return route.fulfill({ json: { title: "Circuito" }, headers: cors });
    if (u.pathname === `/v1/playlists/${TD_PL}/items`) {
      return route.fulfill({ json: { totalNumberOfItems: 3, items: [
        { type: "track", item: { id: 111, title: "Uno", duration: 240, artists: [{ name: "A" }], album: { title: "X" } } },
        { type: "video", item: { id: 999, title: "Video" } },
        { type: "track", item: { id: 222, title: "Dos", version: "Remix", duration: 200, artists: [{ name: "B" }, { name: "C" }], album: { title: "Y" } } },
      ] }, headers: cors });
    }
    return route.fulfill({ json: {}, headers: cors });
  });

  // ---------- prueba ----------
  let [sw] = ctx.serviceWorkers();
  if (!sw) sw = await ctx.waitForEvent("serviceworker");
  const extId = sw.url().split("/")[2];
  sw.on("console", (m) => console.log("  [sw]", m.text()));

  const hello = await waitMsg((m) => m.type === "hello");
  check(hello && hello.protocol === 2 && hello.browser === "chrome.exe", "hello v2");
  check(fromExt[0]?.origin?.startsWith("chrome-extension://"), "Origin chrome-extension");

  // El usuario tiene abiertas las pestañas de los servicios (las que abre la extensión no pasan por ctx.route).
  const ytTab = await ctx.newPage();
  await ytTab.goto("https://music.youtube.com/");
  spPage_ = await ctx.newPage();
  await spPage_.goto("https://open.spotify.com/");
  const tdTab = await ctx.newPage();
  await tdTab.goto("https://tidal.com/browse");
  for (const p of [ytTab, spPage_, tdTab]) p.on("pageerror", (e) => console.log("  [page error]", p.url(), e.message));
  await wait(1500);
  const popup = await ctx.newPage();
  popup.on("pageerror", (e) => console.log("  [popup error]", e.message));
  await popup.goto(`chrome-extension://${extId}/popup.html`);
  await popup.fill("#link", "https://music.youtube.com/watch?v=x&list=RDAMVMx");
  check((await popup.textContent("#error")).includes("radio"), "popup rechaza mixes automáticos");
  await popup.fill("#link", `https://music.youtube.com/playlist?list=PLtest123456&si=abc`);
  check((await popup.textContent("#detected")).includes("YouTube Music"), "popup detecta YouTube Music por el enlace");
  await popup.click("#addBtn");

  let lib = await waitMsg((m) => m.type === "library" && m.playlists.some((p) => p.service === "ytmusic"), 20000);
  const yt = lib?.playlists.find((p) => p.service === "ytmusic");
  check(yt && yt.name === "Carreras UG2" && yt.tracks.map((t) => t.id).join() === "aaaaaaaaaa1,aaaaaaaaaa3,aaaaaaaaaa4", `library YT: ${yt && yt.tracks.map((t) => t.id)}`);
  check(JSON.stringify(yt?.contexts) === '["menus","carreras","libre"]', `contextos por defecto: ${yt && yt.contexts}`);
  check(ytAuth === "SAPISIDHASH 1_abc", "InnerTube usa la autorización de la propia página");


  toExt({ cmd: "playTrack", service: "ytmusic", playlistId: "PLtest123456", id: "aaaaaaaaaa3" });
  let r = await waitMsg((m) => m.type === "result" && m.cmd === "playTrack");
  check(r?.ok && r.id === "aaaaaaaaaa3", `playTrack YT ok (${r && r.error})`);
  let st = await waitMsg((m) => m.type === "state" && m.id === "aaaaaaaaaa3" && m.playing);
  check(st && st.service === "ytmusic" && st.title === "Lose Control" && st.inLibrary, "state YT con id, título e inLibrary");

  toExt({ cmd: "setVolume", value: 0.25 });
  await wait(1500);
  check((await ytTab.evaluate(() => fake.vol)) === 20, "setVolume baja el volumen propio (80 → 20)");
  toExt({ cmd: "setVolume", value: 1 });
  await wait(1500);
  check((await ytTab.evaluate(() => fake.vol)) === 80, "setVolume 1 devuelve el volumen del usuario");

  // Fin de canción: pausa al final y avisa ended.
  await wait(3000);
  fromExt.length = 0;
  await ytTab.evaluate(() => { fake.t = fake.d - 0.3; });
  st = await waitMsg((m) => m.type === "state" && m.ended === true);
  check(!!st, "state ended:true al terminar");
  check((await ytTab.evaluate(() => fake.state)) === 2, "pausó al final para que no siga el automix");

  // Automix/autoplay mete otra canción por su cuenta.
  await ytTab.evaluate(() => { setTrack("auto0000001"); });
  await wait(2500);
  check((await ytTab.evaluate(() => fake.state)) === 2, "pausa una canción que el servicio puso solo");
  st = await waitMsg((m) => m.type === "state" && m.id === "auto0000001");
  check(st && st.ended === true && st.inLibrary === false, "informa la canción ajena con ended e inLibrary:false");

  // Cola tipo iPod: con setNext, al terminar la canción la extensión pone sola la siguiente.
  toExt({ cmd: "playTrack", service: "ytmusic", playlistId: "PLtest123456", id: "aaaaaaaaaa3" });
  await waitMsg((m) => m.type === "state" && m.id === "aaaaaaaaaa3" && m.playing && !m.ended);
  toExt({ cmd: "setNext", service: "ytmusic", playlistId: "PLtest123456", id: "aaaaaaaaaa4" });
  await wait(3000);
  fromExt.length = 0;
  await ytTab.evaluate(() => { fake.t = fake.d - 0.3; });
  st = await waitMsg((m) => m.type === "state" && m.id === "aaaaaaaaaa4" && m.playing, 15000);
  check(!!st, "setNext: al terminar pone sola la siguiente del juego");
  check(!fromExt.some((m) => m.type === "result"), "setNext no manda result (no es una petición del juego)");

  // Spotify
  await popup.fill("#link", `https://open.spotify.com/intl-es/playlist/${SP_PL}?si=1`);
  await popup.click("#addBtn");
  await wait(500);
  lib = await waitMsg((m) => m.type === "library" && m.playlists.some((p) => p.service === "spotify"), 20000);
  const sp = lib?.playlists.find((p) => p.service === "spotify");
  check(sp && sp.name === "Drift" && sp.tracks.map((t) => t.id).join() === "4uLU6hMCjMI75M1A2tKUQC,6uLU6hMCjMI75M1A2tKUQC", `library Spotify (sin locales ni episodios): ${sp && sp.tracks.map((t) => t.title)}`);
  toExt({ cmd: "playTrack", service: "spotify", playlistId: SP_PL, id: "6uLU6hMCjMI75M1A2tKUQC" });
  r = await waitMsg((m) => m.type === "result" && m.cmd === "playTrack" && fromExt.indexOf(m) > fromExt.indexOf(st));
  check(r?.ok, `playTrack Spotify ok (${r && r.error})`);
  check(spPlayBody?.device === "dev1" && spPlayBody.context_uri === `spotify:playlist:${SP_PL}` && spPlayBody.offset?.uri === "spotify:track:6uLU6hMCjMI75M1A2tKUQC", "Spotify Connect: play con contexto de playlist");
  st = await waitMsg((m) => m.type === "state" && m.service === "spotify" && m.id === "6uLU6hMCjMI75M1A2tKUQC");
  check(st && st.durationMs === 180000, "state Spotify con id y duración");

  // TIDAL
  await popup.fill("#link", `https://tidal.com/browse/playlist/${TD_PL}`);
  check((await popup.textContent("#detected")).includes("TIDAL"), "popup detecta TIDAL");
  // Playlist solo para drift.
  for (const id of ["menus", "carreras", "libre", "drift"]) await popup.click(`#newContexts input[value="${id}"]`);
  await popup.click("#addBtn");
  lib = await waitMsg((m) => m.type === "library" && m.playlists.some((p) => p.service === "tidal"), 20000);
  const td = lib?.playlists.find((p) => p.service === "tidal");
  check(JSON.stringify(td?.contexts) === '["drift"]', `contextos elegidos al añadir: ${td && td.contexts}`);
  check(td && td.name === "Circuito" && td.tracks.length === 2 && td.tracks[1].title === "Dos (Remix)" && td.tracks[1].artist === "B, C", `library TIDAL: ${td && JSON.stringify(td.tracks)}`);
  fromExt.length = 0;
  toExt({ cmd: "playTrack", service: "tidal", playlistId: TD_PL, id: "222" });
  r = await waitMsg((m) => m.type === "result" && m.cmd === "playTrack", 20000);
  check(r?.ok, `playTrack TIDAL ok (${r && r.error})`);
  st = await waitMsg((m) => m.type === "state" && m.service === "tidal" && m.id === "222" && m.playing);
  check(!!st, "state TIDAL con id");
  check((await spPage_.evaluate(() => navigator.mediaSession.playbackState)) === "paused", "al pasar a TIDAL pausó Spotify");

  // Popup muestra las 3
  await wait(1200);
  const items = await popup.$$eval("#playlists li", (lis) => lis.map((l) => l.textContent));
  check(items.length === 3, `popup lista 3 playlists: ${items.join(" | ")}`);
  // Cambiar contextos desde la lista: vuelve a mandar library.
  fromExt.length = 0;
  await popup.click('#playlists li:nth-child(3) .ctx input[value="drag"]');
  lib = await waitMsg((m) => m.type === "library");
  check(JSON.stringify(lib?.playlists.find((p) => p.service === "tidal")?.contexts) === '["drift","drag"]', "cambiar casillas en la lista reenvía library");
  await wait(1200);
  await popup.screenshot({ path: path.join(__dirname, "popup.png") });

  console.log(fails ? `\n${fails} FALLOS` : "\nTODO OK");
  await ctx.close();
  wss.close();
  process.exit(fails ? 1 : 0);
})().catch((e) => {
  console.error(e);
  process.exit(1);
});
