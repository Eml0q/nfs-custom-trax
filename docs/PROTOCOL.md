# Protocolo juego ↔ extensión (v2)

El `.asi` abre un servidor WebSocket en `127.0.0.1:26541` (`[Navegador] Puerto` en `NFSMusicPlayer.ini`).
La extensión del navegador ("NFS Custom Trax") se conecta como cliente. Solo se aceptan conexiones con
cabecera `Origin` `chrome-extension://…` o `moz-extension://…`.

Cada mensaje WebSocket es **un objeto JSON** (texto UTF-8). Los campos desconocidos se ignoran.

## Principio

**El juego lleva la cola.** La extensión no decide qué suena: informa de las playlists y del estado del
reproductor, y obedece `playTrack`. El juego elige cada canción según el estado (menús, carrera, drift,
drag, mundo libre) y la clasificación del jugador.

Si la extensión no está conectada (o no hay ninguna pestaña de música abierta), el juego usa el EA Trax
original.

## Identificadores

- `service`: `"spotify"`, `"ytmusic"` o `"tidal"`.
- `playlistId`: el id de la playlist en ese servicio (Spotify `37i9dQ…`, YT Music `PL…`/`VL…` sin `VL`, TIDAL uuid).
- `id`: el id de la canción en ese servicio (Spotify track id, YT `videoId`, TIDAL track id numérico como texto).
- La clave única de una canción en el juego es `service + ":" + id`.

## Extensión → juego

### `hello` (al conectar)
```json
{"type":"hello","protocol":2,"version":"0.2.0","browser":"chrome.exe"}
```
`browser` es el ejecutable del navegador (el juego lo usa para bajar/silenciar su volumen con el mezclador de Windows).

### `library` (al conectar y cada vez que cambia una playlist)
Todas las playlists que el usuario añadió en la extensión, completas (no solo lo visible en pantalla).
```json
{"type":"library","playlists":[
  {"service":"spotify","playlistId":"37i9dQZF1DX…","name":"Racing","contexts":["carreras","libre"],"url":"https://open.spotify.com/playlist/…",
   "tracks":[{"id":"4uLU6hMCjMI75M1A2tKUQC","title":"…","artist":"…","album":"…","durationMs":214000}]}
]}
```
- `contexts`: dónde puede sonar la playlist, subconjunto de `"menus"`, `"carreras"`, `"libre"`, `"drift"`, `"drag"`
  (lo elige el usuario en el popup; por defecto `["menus","carreras","libre"]`, drift y drag desactivados como en
  el EA Trax original). Es la clasificación por defecto de sus canciones: la que el jugador ponga a una canción
  en el juego tiene prioridad. Una canción que está en varias playlists suma los contextos de todas. Las canciones
  sin clasificación propia siguen el valor de la playlist en cada `library` (si el usuario cambia las casillas, la
  extensión vuelve a mandar `library`). `[]` = no suena nunca. Si falta el campo: `["menus","carreras","libre"]`.
- Solo canciones que pertenecen de verdad a la playlist (nada de autoplay/radio/"sugerencias").
- `durationMs` puede ser 0 si no se conoce.

### `state` (cada vez que cambia algo y como latido cada 2 s)
```json
{"type":"state","tabOpen":true,"service":"spotify","playlistId":"…","id":"4uLU6h…",
 "title":"…","artist":"…","album":"…","playing":true,"positionMs":61000,"durationMs":214000,"ended":false}
```
- `tabOpen:false` (sin más campos) si no hay ninguna pestaña de música.
- `id` puede ir vacío si la página no lo expone; el juego entonces compara por `title`+`artist`.
- `ended:true` cuando la canción terminó (o faltan menos de ~1 s). Es la señal para que el juego mande la siguiente.
  Con la opción "Parar al final de cada canción" (activada por defecto) la extensión pausa la canción en su
  último ~0,4 s y sigue mandando `ended:true`, para que el servicio no pase solo a otra (autoplay/automix).
- Si el servicio cambia de canción por su cuenta (sin `playTrack`), la extensión la pausa y manda su `state`
  con `ended:true`: el juego elige la siguiente.
- `inLibrary` (opcional): `true` si la canción que suena está en alguna playlist de `library`.

### `result` (respuesta a un comando)
```json
{"type":"result","cmd":"playTrack","id":"4uLU6h…","ok":false,"error":"no encuentro la canción en la playlist"}
```
Para `playTrack`, incluir el `id` pedido. Si falla, el juego marca esa canción como no reproducible
durante la sesión y elige otra. Si en ~8 s no llega un `state` con esa canción sonando, también la da por fallida.

### `log`
```json
{"type":"log","text":"[spotify] …"}
```
El juego lo copia a `NFSMusicPlayer.log`.

## Juego → extensión

| Comando | Significado |
|---|---|
| `{"cmd":"playTrack","service":"spotify","playlistId":"…","id":"…"}` | Reproducir **esa** canción (dentro de su playlist si es posible). Si la pestaña de ese servicio no está abierta, abrirla. |
| `{"cmd":"play"}` / `{"cmd":"pause"}` | Reanudar / pausar la pestaña que suena. |
| `{"cmd":"setVolume","value":0.25}` | Volumen 0..1 del reproductor (para bajar el volumen en diálogos). Opcional: si el sitio no lo permite, responder `result` con `ok:false` y el juego usará el mezclador de Windows. |
| `{"cmd":"refresh"}` | Volver a leer las playlists y mandar `library`. |
| `{"cmd":"setNext","service":"tidal","playlistId":"…","id":"…"}` | La siguiente canción de la cola (estilo iPod). Cuando la actual termine (o el servicio intente pasar a otra por su cuenta), la extensión la pone **ella sola**, sin esperar al juego, y no manda `result`. El juego la reenvía cada vez que cambia (otra canción, otro modo de juego, otra clasificación). Con `id` vacío se borra. El juego ve el cambio en `state` y lo da por bueno. |

## Reglas para cada sitio (`extension/sites/*.js`)

- Detectar la plataforma solo con el enlace: `open.spotify.com/playlist/…` → spotify,
  `music.youtube.com/playlist?list=…` → ytmusic, `tidal.com/…/playlist/…` o `listen.tidal.com/playlist/…` → tidal
  (el reproductor web de TIDAL puede estar en listen.tidal.com o en tidal.com).
- Leer la playlist entera desplazando la lista (están virtualizadas) y guardarla en `chrome.storage`
  para no tener que releerla cada vez.
- `playTrack` debe empezar la canción pedida sin que el usuario haga clic (el usuario pulsa play una vez al
  abrir la pestaña para que el navegador permita el audio).
- Desactivar o ignorar el autoplay/radio del servicio: si el servicio pasa a una canción que no es de la
  playlist, informar `state` igualmente; el juego la cortará.
