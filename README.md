# NFS Music Player

Mod para **Need for Speed Underground 1, Underground 2, Most Wanted y Carbon** que reproduce música de
**Spotify** y **YouTube Music** (y más adelante **Tidal**), dirigida por el propio juego:

- Una playlist para los **menús** y otra para las **carreras**, como el EA Trax original.
- El juego cambia de playlist solo al entrar o salir de una carrera.
- La canción que suena se muestra en pantalla como si fuera del juego.

> Estado: **planificación / fase 0**. Primer juego: NFS Underground 2.

## Cómo funciona
Dos piezas que hablan por un named pipe local:
- `asi/` — plugin C++ que se carga dentro del juego (Ultimate ASI Loader): detecta el estado y muestra la canción.
- `companion/` — app de escritorio que controla Spotify / YouTube Music / Tidal.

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
- Direcciones de memoria de NFS Underground 2 v1.2 tomadas de
  [ECM - External Custom Music](https://github.com/VelocityCL/ecm) (MIT, © 2022 BttrDrgn).
