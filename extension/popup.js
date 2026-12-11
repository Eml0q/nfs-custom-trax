const $ = (id) => document.getElementById(id);

function setFlag(el, ok, yes, no) {
  el.textContent = ok ? yes : no;
  el.className = ok ? "ok" : "bad";
}

async function refresh() {
  const s = await chrome.runtime.sendMessage({ type: "status" });
  if (!s) return;
  setFlag($("game"), s.gameConnected, "conectado", `no detectado (puerto ${s.port})`);
  setFlag($("tab"), s.tabs > 0, `abierto (${s.tabs})`, "no abierto");
  const t = s.track;
  $("track").textContent = t && t.title ? `${t.playing ? "▶" : "⏸"} ${t.artist} - ${t.title}` : "—";
  $("count").textContent = s.tracks;
  if (!$("link").value && s.playlist) $("link").value = s.playlist;
  if (!$("port").value) $("port").value = s.port;
  if (s.lastError) $("error").textContent = s.lastError;
}

$("open").addEventListener("click", async () => {
  $("error").textContent = "";
  const r = await chrome.runtime.sendMessage({ type: "openPlaylist", link: $("link").value });
  if (!r?.ok) $("error").textContent = r?.error || "No se pudo abrir la playlist.";
});

$("savePort").addEventListener("click", async () => {
  const port = parseInt($("port").value, 10);
  if (port >= 1024 && port <= 65535) await chrome.runtime.sendMessage({ type: "setPort", port });
});

refresh();
setInterval(refresh, 1000);
