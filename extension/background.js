// Service worker: mantiene la conexión con el juego (WebSocket en 127.0.0.1) y con las pestañas de música.
const DEFAULT_PORT = 26541;
const VERSION = chrome.runtime.getManifest().version;

let ws = null;
let gameConnected = false;
let reconnectTimer = null;
const sites = new Map(); // tabId -> { port, state, tracks, lastSeen }
let lastSentState = "";
let lastSentAt = 0;
let lastSentTracks = "";
let lastError = "";

function browserExe() {
  const brands = (navigator.userAgentData?.brands || []).map((b) => b.brand);
  if (brands.includes("Microsoft Edge")) return "msedge.exe";
  if (brands.includes("Opera") || brands.includes("Opera GX")) return "opera.exe";
  if (brands.includes("Brave") || navigator.brave) return "brave.exe";
  if (brands.includes("Vivaldi")) return "vivaldi.exe";
  return "chrome.exe";
}

// ---------- juego ----------
async function connectGame() {
  if (ws && (ws.readyState === WebSocket.OPEN || ws.readyState === WebSocket.CONNECTING)) return;
  const { port = DEFAULT_PORT } = await chrome.storage.local.get("port");
  try {
    ws = new WebSocket(`ws://127.0.0.1:${port}/`);
  } catch (e) {
    scheduleReconnect();
    return;
  }
  ws.onopen = () => {
    gameConnected = true;
    lastError = "";
    lastSentState = "";
    lastSentTracks = "";
    sendGame({ type: "hello", browser: browserExe(), version: VERSION });
    pushToGame(true);
  };
  ws.onmessage = (event) => {
    let msg;
    try {
      msg = JSON.parse(event.data);
    } catch (e) {
      return;
    }
    if (msg.cmd) commandToSite(msg);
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

// ---------- pestañas ----------
// La pestaña activa es la que está sonando; si ninguna suena, la última que informó algo.
function activeSite() {
  let best = null;
  for (const [tabId, site] of sites) {
    if (!site.state) continue;
    if (!best || (site.state.playing && !best.state.playing) ||
        (site.state.playing === best.state.playing && site.lastSeen > best.lastSeen)) {
      best = { tabId, ...site };
    }
  }
  return best;
}

function commandToSite(msg) {
  const site = activeSite();
  if (!site) {
    lastError = `El juego pidio "${msg.cmd}" pero no hay ninguna pestaña de YouTube Music abierta.`;
    return;
  }
  site.port.postMessage(msg);
}

// Envía al juego el estado de la pestaña activa: al cambiar, o cada 2 s como latido.
function pushToGame(force = false) {
  if (!gameConnected) return;
  const site = activeSite();
  const state = site ? { ...site.state, tabOpen: true } : { type: "state", tabOpen: false };
  const key = JSON.stringify(state);
  const now = Date.now();
  if (force || key !== lastSentState || now - lastSentAt > 2000) {
    sendGame(state);
    lastSentState = key;
    lastSentAt = now;
  }
  if (site && site.tracks) {
    const tracksKey = site.tabId + ":" + site.tracks.map((t) => t.id).join(",");
    if (force || tracksKey !== lastSentTracks) {
      sendGame({ type: "playlist", site: site.state.site, tracks: site.tracks });
      lastSentTracks = tracksKey;
    }
  }
}

chrome.runtime.onConnect.addListener((port) => {
  if (port.name !== "site" || !port.sender?.tab) return;
  const tabId = port.sender.tab.id;
  sites.set(tabId, { port, state: null, tracks: null, lastSeen: Date.now() });
  chrome.tabs.update(tabId, { autoDiscardable: false }).catch(() => {}); // que Chrome no la "duerma"
  connectGame();
  port.onMessage.addListener((msg) => {
    const site = sites.get(tabId);
    if (!site) return;
    site.lastSeen = Date.now();
    if (msg.type === "state") site.state = msg;
    else if (msg.type === "playlist") site.tracks = msg.tracks;
    else if (msg.type === "log") sendGame(msg);
    pushToGame();
  });
  port.onDisconnect.addListener(() => {
    sites.delete(tabId);
    pushToGame(true);
  });
});

// ---------- popup ----------
function playlistId(link) {
  try {
    const url = new URL(link.trim());
    return url.searchParams.get("list") || "";
  } catch (e) {
    return /^[A-Za-z0-9_-]{10,}$/.test(link.trim()) ? link.trim() : "";
  }
}

async function openPlaylist(link) {
  const list = playlistId(link);
  if (!list) return { ok: false, error: "No encuentro el id de la playlist en ese link (debe tener ?list=...)." };
  await chrome.storage.local.set({ playlist: link.trim() });
  const url = `https://music.youtube.com/watch?list=${encodeURIComponent(list)}`;
  const [tab] = await chrome.tabs.query({ url: "https://music.youtube.com/*" });
  if (tab) {
    await chrome.tabs.update(tab.id, { url, active: true });
  } else {
    await chrome.tabs.create({ url, active: true });
  }
  return { ok: true };
}

chrome.runtime.onMessage.addListener((msg, sender, reply) => {
  if (msg.type === "status") {
    const site = activeSite();
    chrome.storage.local.get(["playlist", "port"]).then(({ playlist = "", port = DEFAULT_PORT }) => {
      reply({
        gameConnected,
        port,
        playlist,
        tabs: sites.size,
        track: site?.state || null,
        tracks: site?.tracks?.length || 0,
        lastError,
      });
    });
    return true;
  }
  if (msg.type === "openPlaylist") {
    openPlaylist(msg.link).then(reply);
    return true;
  }
  if (msg.type === "setPort") {
    chrome.storage.local.set({ port: msg.port }).then(() => {
      if (ws) ws.close();
      reply({ ok: true });
    });
    return true;
  }
});

// Latido para que el juego sepa que seguimos aquí aunque no haya pestañas de música.
setInterval(() => sendGame({ type: "ping" }), 10000);

// Despertar de vez en cuando para buscar el juego aunque no haya pestañas abiertas.
chrome.alarms.create("reconnect", { periodInMinutes: 0.5 });
chrome.alarms.onAlarm.addListener(() => connectGame());
chrome.runtime.onStartup.addListener(connectGame);
chrome.runtime.onInstalled.addListener(connectGame);
connectGame();
