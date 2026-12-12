# NFS Custom Trax (extensión del navegador) · v0.2

Conecta **Spotify**, **YouTube Music** y **TIDAL** (sus reproductores web) con el mod. El juego elige cada
canción según el momento (menús, carrera...) y la extensión la reproduce. Si la extensión no está conectada,
el juego usa el EA Trax original.

Funciona en Chrome, Edge, Brave, Opera y Vivaldi. No hace falta registrar ninguna app de desarrollador:
la extensión usa la sesión que ya tienes iniciada en cada web.

## Instalar

1. Abre `chrome://extensions` (en Edge: `edge://extensions`), activa **Modo de desarrollador**,
   pulsa **Cargar descomprimida** y elige esta carpeta `extension`.
2. Inicia sesión en la web del servicio: open.spotify.com, music.youtube.com o listen.tidal.com.

## Usar

1. Pulsa el icono de la extensión y pega el enlace de una playlist. La plataforma se detecta sola por el enlace:
   - `https://open.spotify.com/playlist/...` (también `spotify:playlist:...`)
   - `https://music.youtube.com/playlist?list=...` (también enlaces de youtube.com con `?list=`)
   - `https://tidal.com/browse/playlist/...` o `https://listen.tidal.com/playlist/...`
2. Pulsa **Añadir**. La extensión lee la playlist **entera** y la guarda; no hay que volver a leerla salvo que
   la cambies (botón ↻). Puedes añadir varias, de servicios distintos.
3. Deja abierta la pestaña del servicio y pulsa play una vez en ella (el navegador no deja sonar audio hasta
   el primer clic en la pestaña).
4. Abre el juego. En el popup, "Juego" pasa a **conectado**.

Botones de cada playlist: ↗ abrirla, ↻ volver a leerla, ✕ quitarla.

## Cómo evita las canciones que no son de la playlist

- La lista de canciones se lee de la playlist guardada (con la API interna de cada web), nunca de la cola de
  reproducción. Así no entran las que añade el automix/autoplay ni las "Sugerencias" de YouTube Music.
- **Parar al final de cada canción** (en *Avanzado*, activado por defecto): al acabar una canción la extensión la
  pausa y avisa al juego, que manda la siguiente. Si el servicio pone otra por su cuenta, se pausa igual.

## Cómo funciona

| Archivo | Qué hace |
|---|---|
| `lib/links.js` | Detecta la plataforma y el id de la playlist a partir del enlace. |
| `background.js` | Service worker: WebSocket con el juego (`docs/PROTOCOL.md`, v2), guarda las playlists en `chrome.storage`, reparte los comandos a la pestaña de cada servicio y pausa las demás. |
| `bridge.js` | Puente entre la página y el service worker. |
| `sites/common.js` | Base común: captura el token que usa la propia web, lee listas virtualizadas desplazándolas, detecta el final de la canción, volumen. |
| `sites/spotify.js` | Lee con la Web API de Spotify y reproduce con Spotify Connect (el dispositivo "Web Player" de la pestaña). Si la API falla, usa la página (doble clic en la fila). |
| `sites/tidal.js` | Lee con la API de TIDAL; reproduce con doble clic en la fila de la playlist. |
| `sites/ytmusic.js`, `sites/ytmusic-parse.js` | Lee con InnerTube (la API interna de YouTube Music); reproduce con el reproductor interno. |

Todo lo que depende del diseño de cada web está en `sites/<servicio>.js`: si una web cambia, solo hay que tocar ese archivo.

## Pruebas

```
cd extension
node --test test/                 # enlaces y lectura de YouTube Music
cd test/e2e && npm install && node e2e.cjs   # extremo a extremo con webs simuladas (necesita Playwright)
```
