import { SERVICES, CONTEXTS, DEFAULT_CONTEXTS, parsePlaylistLink } from "./lib/links.js";

const $ = (id) => document.getElementById(id);
const send = (msg) => chrome.runtime.sendMessage(msg);

function setFlag(el, ok, yes, no) {
  el.textContent = ok ? yes : no;
  el.className = ok ? "ok" : "bad";
}

function button(text, title, onClick) {
  const b = document.createElement("button");
  b.className = "icon";
  b.textContent = text;
  b.title = title;
  b.addEventListener("click", onClick);
  return b;
}

// Fila de casillas de contexto. onChange recibe la lista nueva de ids marcados.
function contextBoxes(container, selected, onChange) {
  container.textContent = "";
  for (const c of CONTEXTS) {
    const label = document.createElement("label");
    const box = document.createElement("input");
    box.type = "checkbox";
    box.value = c.id;
    box.checked = selected.includes(c.id);
    box.addEventListener("change", () => onChange([...container.querySelectorAll("input:checked")].map((b) => b.value)));
    label.append(box, c.name);
    container.append(label);
  }
}

let newContexts = [...DEFAULT_CONTEXTS];
contextBoxes($("newContexts"), newContexts, (list) => (newContexts = list));

let lastList = "";
function renderPlaylists(list) {
  const key = JSON.stringify(list);
  if (key === lastList) return;
  lastList = key;
  const ul = $("playlists");
  ul.textContent = "";
  $("empty").hidden = list.length > 0;
  for (const p of list) {
    const li = document.createElement("li");
    const badge = document.createElement("span");
    badge.className = `badge ${p.service}`;
    badge.textContent = SERVICES[p.service]?.name || p.service;
    const info = document.createElement("div");
    info.className = "info";
    const name = document.createElement("b");
    name.textContent = p.name || "(sin leer)";
    name.title = p.url;
    const sub = document.createElement("small");
    if (p.reading) sub.textContent = "leyendo… (puede tardar con playlists largas)";
    else if (p.error) {
      sub.textContent = p.error;
      sub.className = "error";
    } else sub.textContent = `${p.count} canciones`;
    const ctx = document.createElement("div");
    ctx.className = "ctx small";
    contextBoxes(ctx, p.contexts, (contexts) => send({ type: "setContexts", key: p.key, contexts }));
    if (!p.contexts.length) sub.textContent += " · no sonará en ningún sitio";
    info.append(name, sub, ctx);
    li.append(
      badge,
      info,
      button("↗", "Abrir en el navegador", () => send({ type: "open", key: p.key })),
      button("↻", "Volver a leer", () => send({ type: "reread", key: p.key }).then(refresh)),
      button("✕", "Quitar", () => send({ type: "remove", key: p.key }).then(refresh)),
    );
    ul.append(li);
  }
}

async function refresh() {
  const s = await send({ type: "status" });
  if (!s) return;
  setFlag($("game"), s.gameConnected, "conectado", `no detectado (puerto ${s.port})`);
  const tabs = Object.entries(s.tabs).map(([k, n]) => `${SERVICES[k]?.name || k}${n > 1 ? ` ×${n}` : ""}`);
  setFlag($("tabs"), tabs.length > 0, tabs.join(", "), "ninguna abierta");
  const t = s.track;
  $("track").textContent = t && t.title ? `${t.playing ? "▶" : "⏸"} ${t.artist} - ${t.title}` : "—";
  renderPlaylists(s.playlists);
  if (!s.playlists.some((p) => p.reading) && $("detected").textContent.startsWith("Leyendo")) $("detected").textContent = "";
  if (document.activeElement !== $("port")) $("port").value = s.port;
  $("endGuard").checked = s.endGuard;
  if (s.lastError && !$("error").textContent) $("error").textContent = s.lastError;
}

// Mostrar la plataforma detectada mientras se escribe/pega.
$("link").addEventListener("input", () => {
  const v = $("link").value.trim();
  const r = v ? parsePlaylistLink(v) : null;
  $("detected").textContent = r?.ok ? `Detectado: ${SERVICES[r.service].name}` : "";
  $("error").textContent = v && !r.ok ? r.error : "";
});

$("addBtn").addEventListener("click", async () => {
  $("error").textContent = "";
  const r = await send({ type: "add", link: $("link").value, contexts: newContexts });
  if (!r?.ok) {
    $("error").textContent = r?.error || "No se pudo añadir.";
    return;
  }
  $("link").value = "";
  newContexts = [...DEFAULT_CONTEXTS];
  contextBoxes($("newContexts"), newContexts, (list) => (newContexts = list));
  $("detected").textContent = `Leyendo la playlist de ${SERVICES[r.service].name}…`;
  refresh();
});
$("link").addEventListener("keydown", (e) => e.key === "Enter" && $("addBtn").click());

$("savePort").addEventListener("click", async () => {
  const port = parseInt($("port").value, 10);
  if (port >= 1024 && port <= 65535) await send({ type: "setOptions", options: { port } });
});
$("endGuard").addEventListener("change", () => send({ type: "setOptions", options: { endGuard: $("endGuard").checked } }));

refresh();
setInterval(refresh, 1000);
