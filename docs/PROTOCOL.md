# Protocolo ASI ↔ Companion (borrador v0)

- Transporte: named pipe `\\.\pipe\NFSMusicPlayer`. El companion es el servidor; el ASI se conecta y reintenta si no está.
- Formato: una línea JSON por mensaje (UTF-8, terminada en `\n`).
- El ASI nunca bloquea el hilo del juego: lee y escribe el pipe en un hilo propio.

## ASI → Companion
| type | Campos | Cuándo |
|---|---|---|
| `hello` | `game` (`ug1`/`ug2`/`mw`/`carbon`), `gameVersion`, `modVersion` | Al conectar |
| `state` | `state`: `frontend` \| `loading` \| `race` \| `paused` \| `postrace` | Cada cambio de estado |
| `volume` | `music`: 0.0–1.0 | Cuando el jugador cambia el volumen de música del juego |
| `command` | `action`: `next` \| `previous` \| `toggle` | Atajos de teclado/mando |
| `bye` | — | Al cerrar el juego |

## Companion → ASI
| type | Campos | Cuándo |
|---|---|---|
| `track` | `title`, `artist`, `album`, `durationMs`, `service` | Cada cambio de canción (el ASI muestra el aviso) |
| `status` | `playing`: bool, `service`, `error?` | Cambios de estado de reproducción o errores |

## Ejemplo
```
ASI → {"type":"hello","game":"ug2","gameVersion":"1.2","modVersion":"0.1.0"}
ASI → {"type":"state","state":"race"}
CMP → {"type":"track","title":"Riders on the Storm","artist":"Snoop Dogg & The Doors","album":"","durationMs":214000,"service":"spotify"}
```
