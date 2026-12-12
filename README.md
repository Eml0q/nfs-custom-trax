# NFS Music Player

Mod para **Need for Speed Underground 1, Underground 2, Most Wanted y Carbon** que reproduce música de
**Spotify**, **YouTube Music** y **TIDAL**, dirigida por el propio juego:

- Tú decides dónde suena cada canción: menús, carreras normales, drift, drag o mundo libre.
- El juego elige la canción según dónde estás. Si no hay ninguna para ese momento, no suena nada.
- La canción que suena se muestra en pantalla como si fuera del juego.
- Sin la extensión del navegador suena el EA Trax original.

> Estado: **en desarrollo**. Funciona en NFS Underground 2 v1.2 (Windows 10/11).

## Uso
1. Instala [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader) y copia `NFSMusicPlayer.asi` a `scripts/`.
2. Instala la extensión **NFS Custom Trax** (carpeta `extension/`, Chrome o Edge) y pega el enlace de tus
   playlists. La plataforma se detecta sola por el enlace. Deja abierta la pestaña de música (pulsa play una vez).
3. Abre el juego. En **Opciones → CUSTOM TRAX** (o F10) marcas dónde suena cada canción.
4. Teclas (configurables en `scripts/NFSMusicPlayer.ini`):

| Tecla | Acción |
|---|---|
| F5 / F6 / F7 / F8 | La canción actual suena solo en menús / solo en carreras / en todas partes / nunca |
| F9 | Otra canción |
| F10 | Menú **Custom Trax** |

La clasificación se guarda en `scripts/NFSMusicPlayer_canciones.txt`.

## Cómo funciona
- `asi/` — plugin C++ que se carga dentro del juego: detecta el estado y el tipo de carrera, lleva la cola
  de canciones, silencia el EA Trax y muestra la canción con el aviso del juego.
- `extension/` — extensión del navegador: lee tus playlists y reproduce la canción que pide el juego
  (WebSocket en `127.0.0.1:26541`).

Más detalle en [docs/PLAN.md](docs/PLAN.md), [docs/PROTOCOL.md](docs/PROTOCOL.md) e [docs/IDEAS.md](docs/IDEAS.md).

## Compilar el ASI
Requiere Visual Studio 2022 (C++) y CMake. Los juegos son de 32 bits:
```
cmake -S asi -B build -A Win32
cmake --build build --config Release
```
Copia `build/Release/NFSMusicPlayer.asi` a la carpeta `scripts/` del juego (con Ultimate ASI Loader instalado).
El CI de GitHub también genera el `.asi` en cada push.

## Créditos
- [Dear ImGui](https://github.com/ocornut/imgui) (MIT) y [MinHook](https://github.com/TsudaKageyu/minhook) (BSD-2) para el menú Custom Trax.
- Direcciones de memoria de NFS Underground 2 v1.2 tomadas de
  [ECM - External Custom Music](https://github.com/VelocityCL/ecm) (MIT, © 2022 BttrDrgn).
