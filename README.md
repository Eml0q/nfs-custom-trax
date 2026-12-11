# NFS Music Player

Mod para **Need for Speed Underground 1, Underground 2, Most Wanted y Carbon** que reproduce música de
**Spotify** y **YouTube Music** (y más adelante **Tidal**), dirigida por el propio juego:

- Una playlist para los **menús** y otra para las **carreras**, como el EA Trax original.
- El juego cambia de playlist solo al entrar o salir de una carrera.
- La canción que suena se muestra en pantalla como si fuera del juego.

> Estado: **en desarrollo**. Funciona en NFS Underground 2 v1.2 (Windows 10/11).

## Uso
1. Instala [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader) y copia `NFSMusicPlayer.asi` a `scripts/`.
2. Pon música en cualquier app (Spotify, Tidal, YouTube Music, tu reproductor…) y abre el juego.
   No hace falta iniciar sesión: el mod usa los controles multimedia de Windows.
3. Teclas (configurables en `scripts/NFSMusicPlayer.ini`):

| Tecla | Acción |
|---|---|
| F5 / F6 / F7 / F8 | La canción actual suena en menús / carreras / ambos / nunca |
| F9 | Siguiente canción |
| F10 | Menú **Custom Trax** (lista de canciones escuchadas y su clasificación) |

Al entrar a una carrera o volver al menú, el mod salta las canciones que no tocan.
La clasificación se guarda en `scripts/NFSMusicPlayer_canciones.txt`.

## Cómo funciona
- `asi/` — plugin C++ que se carga dentro del juego: detecta el estado, lee y controla la música con los controles multimedia de Windows y la muestra con el aviso del juego.
- `companion/` — reservado para una futura app opcional (modo avanzado con APIs).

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
