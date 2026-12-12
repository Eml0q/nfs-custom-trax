// Service worker: habla con el juego (WebSocket en 127.0.0.1, protocolo v2 en docs/PROTOCOL.md),
// guarda las playlists del usuario y reparte los comandos del juego a la pestaña del servicio que toca.
import { SERVICES, parsePlaylistLink, textKey, serviceOfUrl, normalizeContexts } from "./lib/links.js";

const DEFAULT_PORT = 26541;
const PROTOCOL = 2;
const VERSION = chrome.runtime.getManifest().version;

let ws = null;
let gameConnected = false;
let reconnectTimer = null;
const sites = new Map(); // tabId -> { port, service, state, lastSeen }
const waiters = []; // { service, resolve } esperando a que se abra una pestaña
const pending = new Map(); // reqId -> { resolve, timer }
let nextReq = 1;
let currentTab = null; // pestaña que el juego está usando
let lastSentState = "";
let lastSentAt = 0;
let lastError = "";
const reading = new Set(); // claves de playlists que se están leyendo
// Siguiente canción que eligió el juego (setNext): se pone en cuanto termina la actual, sin esperar al juego.
let nextTrack = null;
let advancing = false;

// ---------- almacenamiento ----------
// playlists: [{ service, playlistId, url, name, tracks, updatedAt, error }]
async function getPlaylists() {
  return (await chrome.storage.local.get("playlists")).playlists || [];
}
async function savePlaylists(list) {
  await chrome.storage.local.set({ playlists: list });
  rebuildIndex(list);
  sendLibrary(list);
}
const keyOf = (p) => `${p.service}:${p.playlistId}`;

// Índice para rellenar el id de la canción cuando la página no lo da, y saber si es de la playlist.
let byText = new Map();
let byId = new Set();
function rebuildIndex(list) {
  byText = new Map();
  byId = new Set();
  for (const p of list) {
    for (const t of p.tracks || []) {
      byId.add(`${p.service}:${t.id}`);
      byText.set(`${p.service}|${textKey(t.title, t.artist)}`, t.id);
    }
  }
}
getPlaylists().then(rebuildIndex);

async function getOptions() {
  const { port = DEFAULT_PORT, endGuard = true } = await chrome.storage.local.get(["port", "endGuard"]);
  return { port, endGuard };
}

// ---------- juego ----------
function browserExe() {
  const brands = (navigator.userAgentData?.brands || []).map((b) => b.brand);
  if (brands.includes("Microsoft Edge")) return "msedge.exe";
  if (brands.includes("Opera") || brands.includes("Opera GX")) return "opera.exe";
  if (brands.includes("Brave") || navigator.brave) return "brave.exe";
  if (brands.includes("Vivaldi")) return "vivaldi.exe";
  return "chrome.exe";
}

async function connectGame() {
  if (ws && (ws.readyState === WebSocket.OPEN || ws.readyState === WebSocket.CONNECTING)) return;
  const { port } = await getOptions();
  try {
    ws = new WebSocket(`ws://127.0.0.1:${port}/`);
  } catch (e) {
    scheduleReconnect();
    return;
  }
  ws.onopen = async () => {
    gameConnected = true;
    lastError = "";
    lastSentState = "";
    sendGame({ type: "hello", protocol: PROTOCOL, version: VERSION, browser: browserExe() });
    sendLibrary(await getPlaylists());
    pushState(true);
  };
  ws.onmessage = (event) => {
    let msg;
    try {
      msg = JSON.parse(event.data);
    } catch (e) {
      return;
    }
    if (msg.cmd) gameCommand(msg).catch((e) => gameLog(`error con ${msg.cmd}: ${e.message}`));
  };
  ws.onclose = () => {
    gameConnected = false;
    ws = null;
    scheduleReconnect();
  };
  ws.onerror = () => {}; // onclose llega justo después
}

function scheduleReconnect() {
  clearTimeout(reconnectTimer);
  reconnectTimer = setTimeout(connectGame, 3000);
}

function sendGame(msg) {
  if (ws && ws.readyState === WebSocket.OPEN) ws.send(JSON.stringify(msg));
}
function gameLog(text) {
  lastError = text;
  sendGame({ type: "log", text: `[extension] ${text}` });
}

function sendLibrary(list) {
  sendGame({
    type: "library",
    playlists: list
      .filter((p) => p.tracks?.length)
      .map(({ service, playlistId, name, url, tracks, contexts }) => ({
        service,
        playlistId,
        name,
        url,
        contexts: normalizeContexts(contexts),
        tracks,
      })),
  });
}

async function gameCommand(msg) {
  switch (msg.cmd) {
    case "playTrack": {
      if (!SERVICES[msg.service] || !msg.id) return result(msg, false, "playTrack necesita service e id");
      const r = await startTrack(msg);
      return result(msg, r.ok, r.error, { id: String(msg.id), service: msg.service });
    }
    case "setNext":
      nextTrack = msg.id && SERVICES[msg.service] ? { service: msg.service, playlistId: msg.playlistId || "", id: String(msg.id) } : null;
      return;
    case "play":
    case "pause":
    case "setVolume": {
      const tabId = currentTabId();
      if (tabId == null) return result(msg, false, "no hay ninguna pestaña de música abierta");
      const r = await requestTab(tabId, { cmd: msg.cmd, value: msg.value }, 8000);
      return result(msg, r.ok, r.error);
    }
    case "refresh":
      await refreshAll();
      return result(msg, true);
    default:
      return result(msg, false, `comando desconocido: ${msg.cmd}`);
  }
}

async function startTrack(t) {
  // Pausar lo que suene en otros servicios/pestañas.
  for (const [tabId, s] of sites) if (s.service !== t.service && s.state?.playing) s.port.postMessage({ cmd: "pause" });
  const playlist = (await getPlaylists()).find((p) => p.service === t.service && p.playlistId === t.playlistId);
  return requestSite(t.service, { cmd: "playTrack", playlistId: t.playlistId || "", id: String(t.id) }, {
    openUrl: playlist?.url || SERVICES[t.service].origin,
    timeoutMs: 45000,
    makeCurrent: true,
  });
}

// La canción terminó (o el servicio quiso pasar a otra por su cuenta): poner ya la siguiente del juego.
async function autoAdvance() {
  const t = nextTrack;
  nextTrack = null;
  advancing = true;
  try {
    const r = await startTrack(t);
    if (!r.ok) gameLog(`no pude poner la siguiente (${t.service}:${t.id}): ${r.error || "fallo"}`);
  } finally {
    advancing = false;
  }
}

function result(msg, ok, error, extra = {}) {
  if (!ok && error) lastError = `${msg.cmd}: ${error}`;
  sendGame({ type: "result", cmd: msg.cmd, ...extra, ok: !!ok, ...(ok ? {} : { error: error || "falló" }) });
}

// ---------- pestañas ----------
function currentTabId() {
  if (currentTab != null && sites.has(currentTab)) return currentTab;
  let best = null;
  for (const [tabId, s] of sites) {
    if (!s.state) continue;
    if (!best || (s.state.playing && !best.s.state.playing) || (s.state.playing === best.s.state.playing && s.lastSeen > best.s.lastSeen)) {
      best = { tabId, s };
    }
  }
  return best?.tabId ?? null;
}

function tabFor(service) {
  if (currentTab != null && sites.get(currentTab)?.service === service) return currentTab;
  let best = null;
  for (const [tabId, s] of sites) if (s.service === service && (!best || s.lastSeen > best.lastSeen)) best = { tabId, lastSeen: s.lastSeen };
  return best?.tabId ?? null;
}

function requestTab(tabId, msg, timeoutMs) {
  const site = sites.get(tabId);
  if (!site) return Promise.resolve({ ok: false, error: "la pestaña se cerró" });
  const reqId = nextReq++;
  return new Promise((resolve) => {
    const timer = setTimeout(() => {
      pending.delete(reqId);
      resolve({ ok: false, error: "la pestaña no respondió a tiempo" });
    }, timeoutMs);
    pending.set(reqId, { resolve, timer });
    site.port.postMessage({ ...msg, reqId });
  });
}

// Manda un comando a la pestaña del servicio; si no hay, la abre (en segundo plano) y espera a que cargue.
async function requestSite(service, msg, { openUrl, timeoutMs = 30000, makeCurrent = false } = {}) {
  let tabId = tabFor(service);
  if (tabId == null) {
    const existing = await chrome.tabs.query({ url: SERVICES[service].match });
    if (!existing.length) {
      gameLog(`abriendo ${SERVICES[service].name}`);
      await chrome.tabs.create({ url: openUrl || SERVICES[service].origin, active: false });
    } else {
      // Hay pestaña pero su script no está (p. ej. se instaló la extensión con ella abierta): recargarla.
      await chrome.tabs.reload(existing[0].id);
    }
    tabId = await waitForSite(service, 30000);
    if (tabId == null) {
      const open = await chrome.tabs.query({});
      const urls = open.map((t) => t.url || t.pendingUrl || "").filter((u) => /tidal|spotify|youtube/i.test(u));
      return { ok: false, error: `${SERVICES[service].name} no respondió en 30 s (pestañas: ${urls.join(", ") || "ninguna"}). Recarga la pestaña e inténtalo con ↻.` };
    }
  }
  if (makeCurrent) currentTab = tabId;
  // Si la pestaña recarga a mitad (navegar a la playlist), la respuesta llega por la conexión nueva.
  return requestTab(tabId, msg, timeoutMs);
}

function waitForSite(service, timeoutMs) {
  const t = tabFor(service);
  if (t != null) return Promise.resolve(t);
  return new Promise((resolve) => {
    const w = { service, resolve };
    waiters.push(w);
    setTimeout(() => {
      const i = waiters.indexOf(w);
      if (i >= 0) {
        waiters.splice(i, 1);
        resolve(null);
      }
    }, timeoutMs);
  });
}

// Estado de la pestaña que usa el juego: al cambiar, o cada 2 s como latido.
function pushState(force = false) {
  if (!gameConnected) return;
  const tabId = currentTabId();
  const s = tabId != null ? sites.get(tabId)?.state : null;
  let state;
  if (!s) {
    state = { type: "state", tabOpen: false };
  } else {
    let id = s.id;
    if (!id && s.title) id = byText.get(`${s.service}|${textKey(s.title, s.artist)}`) || "";
    state = { ...s, type: "state", tabOpen: true, id, inLibrary: !!id && byId.has(`${s.service}:${id}`) };
  }
  const key = JSON.stringify(state);
  const now = Date.now();
  if (force || key !== lastSentState || now - lastSentAt > 2000) {
    sendGame(state);
    lastSentState = key;
    lastSentAt = now;
  }
}

chrome.runtime.onConnect.addListener(async (port) => {
  if (port.name !== "site" || !port.sender?.tab) return;
  const tabId = port.sender.tab.id;
  const service = serviceOfUrl(port.sender.tab.url || port.sender.url);
  if (!service) return;
  sites.set(tabId, { port, service, state: null, lastSeen: Date.now() });
  chrome.tabs.update(tabId, { autoDiscardable: false }).catch(() => {}); // que el navegador no la "duerma"
  const { endGuard } = await getOptions();
  port.postMessage({ cmd: "options", endGuard });
  for (let i = waiters.length - 1; i >= 0; i--) {
    if (waiters[i].service === service) {
      waiters[i].resolve(tabId);
      waiters.splice(i, 1);
    }
  }
  connectGame();
  port.onMessage.addListener((msg) => {
    const site = sites.get(tabId);
    if (!site) return;
    site.lastSeen = Date.now();
    if (msg.type === "state") {
      site.state = msg;
      pushState();
      if (msg.ended && nextTrack && !advancing && tabId === currentTabId()) autoAdvance();
    } else if (msg.type === "reply") {
      const p = pending.get(msg.reqId);
      if (p) {
        clearTimeout(p.timer);
        pending.delete(msg.reqId);
        p.resolve(msg);
      }
    } else if (msg.type === "log") {
      sendGame(msg);
    }
  });
  port.onDisconnect.addListener(() => {
    if (sites.get(tabId)?.port === port) sites.delete(tabId);
    if (currentTab === tabId && !sites.has(tabId)) {
      // Puede ser una recarga; si en 5 s no vuelve, ya no es la pestaña actual.
      setTimeout(() => {
        if (!sites.has(tabId) && currentTab === tabId) currentTab = null;
      }, 5000);
    }
    pushState(true);
  });
});

chrome.tabs.onRemoved.addListener((tabId) => {
  sites.delete(tabId);
  if (currentTab === tabId) currentTab = null;
});

// ---------- playlists ----------
async function readPlaylist(key) {
  if (reading.has(key)) return;
  reading.add(key);
  try {
    let list = await getPlaylists();
    const p = list.find((x) => keyOf(x) === key);
    if (!p) return;
    const r = await requestSite(p.service, { cmd: "readPlaylist", playlistId: p.playlistId, url: p.url }, { openUrl: p.url, timeoutMs: 240000 });
    list = await getPlaylists(); // releer: puede haber cambiado mientras tanto
    const q = list.find((x) => keyOf(x) === key);
    if (!q) return;
    if (r.ok) {
      Object.assign(q, { name: r.name || q.name || q.playlistId, tracks: r.tracks, updatedAt: Date.now(), error: "" });
    } else {
      q.error = r.error || "no se pudo leer";
    }
    await savePlaylists(list);
  } finally {
    reading.delete(key);
  }
}

async function addPlaylist(link, contexts) {
  const parsed = parsePlaylistLink(link);
  if (!parsed.ok) return parsed;
  const list = await getPlaylists();
  const key = keyOf(parsed);
  const existing = list.find((p) => keyOf(p) === key);
  if (existing) {
    existing.contexts = normalizeContexts(contexts);
  } else {
    list.push({ service: parsed.service, playlistId: parsed.playlistId, url: parsed.url, name: "", contexts: normalizeContexts(contexts), tracks: [], updatedAt: 0, error: "" });
  }
  await savePlaylists(list);
  readPlaylist(key);
  return { ok: true, service: parsed.service };
}

async function setContexts(key, contexts) {
  const list = await getPlaylists();
  const p = list.find((x) => keyOf(x) === key);
  if (!p) return;
  p.contexts = normalizeContexts(contexts);
  await savePlaylists(list); // vuelve a mandar library: el juego aplica los contextos nuevos
}

async function removePlaylist(key) {
  await savePlaylists((await getPlaylists()).filter((p) => keyOf(p) !== key));
}

async function refreshAll() {
  await Promise.all((await getPlaylists()).map((p) => readPlaylist(keyOf(p))));
}

// ---------- popup ----------
chrome.runtime.onMessage.addListener((msg, sender, reply) => {
  const run = async () => {
    switch (msg.type) {
      case "status": {
        const { port, endGuard } = await getOptions();
        const tabId = currentTabId();
        const tabs = {};
        for (const s of sites.values()) tabs[s.service] = (tabs[s.service] || 0) + 1;
        const playlists = (await getPlaylists()).map((p) => ({
          key: keyOf(p),
          service: p.service,
          name: p.name,
          url: p.url,
          contexts: normalizeContexts(p.contexts),
          count: p.tracks?.length || 0,
          updatedAt: p.updatedAt,
          error: p.error,
          reading: reading.has(keyOf(p)),
        }));
        return { gameConnected, port, endGuard, tabs, track: tabId != null ? sites.get(tabId)?.state : null, playlists, lastError };
      }
      case "detect":
        return parsePlaylistLink(msg.link);
      case "add":
        return addPlaylist(msg.link, msg.contexts);
      case "setContexts":
        await setContexts(msg.key, msg.contexts);
        return { ok: true };
      case "remove":
        await removePlaylist(msg.key);
        return { ok: true };
      case "reread":
        readPlaylist(msg.key);
        return { ok: true };
      case "open": {
        const p = (await getPlaylists()).find((x) => keyOf(x) === msg.key);
        if (p) await chrome.tabs.create({ url: p.url, active: true });
        return { ok: true };
      }
      case "setOptions": {
        const before = await getOptions();
        const next = { ...before, ...msg.options };
        await chrome.storage.local.set(next);
        for (const s of sites.values()) s.port.postMessage({ cmd: "options", endGuard: next.endGuard });
        if (next.port !== before.port && ws) ws.close();
        return { ok: true };
      }
    }
  };
  run().then(reply, (e) => reply({ ok: false, error: e.message }));
  return true;
});

// Latido para que el juego sepa que seguimos aquí aunque no haya pestañas de música.
setInterval(() => sendGame({ type: "ping" }), 10000);
setInterval(() => pushState(), 2000);

// Despertar de vez en cuando para buscar el juego aunque no haya pestañas abiertas.
chrome.alarms.create("reconnect", { periodInMinutes: 0.5 });
chrome.alarms.onAlarm.addListener(() => connectGame());
chrome.runtime.onStartup.addListener(connectGame);
chrome.runtime.onInstalled.addListener(connectGame);
connectGame();
