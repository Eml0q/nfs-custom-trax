# NFS Custom Trax (extensión del navegador) · prototipo

Conecta **YouTube Music** en tu navegador (Chrome, Edge, Brave u Opera) con el mod. Con la extensión el
juego no tiene que ir dando "siguiente" a ciegas: lee la cola de la playlist y reproduce directamente una
canción que toque en menús o en carreras.

Si la extensión no está, el mod sigue funcionando como antes con los controles de Windows.

## Probar el prototipo

1. Copia `NFSMusicPlayer.asi` (de esta rama) a `scripts` como siempre.
2. Abre `chrome://extensions` (en Edge: `edge://extensions`), activa **Modo de desarrollador**,
   pulsa **Cargar descomprimida** y elige esta carpeta `extension`.
3. Inicia sesión en music.youtube.com si no lo estás.
4. Pulsa el icono de la extensión, pega el link de tu playlist y pulsa **Abrir playlist**.
   Para que se lean todas las canciones, abre la cola ("A continuación") y baja hasta el final una vez.
5. Abre el juego. En el popup, "Juego" debe pasar a **conectado**.

Qué mirar:
- En menús y en carreras, cuando la canción no toca, debe saltar **directamente** a una válida (un solo salto).
- `NFSMusicPlayer.log` debe mostrar líneas `Navegador: ...` y `Cancion (navegador): ...`.
- Que el juego no pierda el foco y que la música arranque sin tener que hacer clic en la pestaña.

## Cómo funciona

- El .asi abre un WebSocket en `127.0.0.1:26541` (cambiable en `NFSMusicPlayer.ini`, sección `[Navegador]`)
  y solo acepta conexiones de extensiones.
- `sites/ytmusic.js` corre dentro de la página de YouTube Music y usa su reproductor interno
  (`#movie_player`) y `navigator.mediaSession`. Es lo único que depende del diseño de la página.
- `background.js` reenvía el estado de la pestaña al juego y los comandos del juego a la pestaña.

Mensajes (JSON, uno por mensaje WebSocket):

| De | Mensaje |
|---|---|
| extensión → juego | `{"type":"hello","browser":"chrome.exe","version":"0.1.0"}` |
| extensión → juego | `{"type":"state","tabOpen":true,"playing":true,"title":"…","artist":"…","album":"…","id":"<videoId>"}` |
| extensión → juego | `{"type":"playlist","tracks":[{"id":"…","title":"…","artist":"…"}]}` |
| juego → extensión | `{"cmd":"play"}`, `{"cmd":"pause"}`, `{"cmd":"next"}`, `{"cmd":"playTrack","id":"<videoId>"}` |
