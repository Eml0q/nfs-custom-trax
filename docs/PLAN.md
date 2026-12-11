# Plan: NFS Music Player

> Mod para los Need for Speed clásicos de Black Box (Underground 1, Underground 2, Most Wanted y Carbon)
> que reproduce música de servicios de streaming (Spotify, YouTube Music y, más adelante, Tidal),
> con el **juego** como director: decide qué playlist suena según el estado (menús o carrera)
> y muestra la canción en pantalla como si fuera parte del EA Trax.
>
> Primer juego: **NFS Underground 2**.

---

## 1. Resumen y recomendación

**La música no puede sonar "dentro" del juego**: Spotify, YouTube Music y Tidal no entregan el audio
a terceros (DRM y términos de uso). Siempre la reproduce el cliente oficial (o uno autorizado).
Por eso el mod se divide en dos piezas:

| Pieza | Dónde corre | Qué hace |
|---|---|---|
| **ASI** (`NFSMusicPlayer.asi`) | Dentro del juego (32 bits) | Detecta el estado del juego (menú / carrera / pausa), silencia el EA Trax original, muestra la canción en pantalla con la interfaz del juego, lee atajos (saltar canción) |
| **Companion** (app de escritorio) | Fuera del juego, en la bandeja | Inicia sesión en los servicios, elige y cambia las playlists, controla la reproducción, informa al ASI qué está sonando |

Se comunican por un **named pipe** local con mensajes JSON (ver [PROTOCOL.md](PROTOCOL.md)).

**Control de la música: híbrido API + controles del SO.**
- Se usa la **API del servicio** cuando permite elegir una playlist concreta (lo esencial del mod: "en carrera, pon la playlist de carreras").
- Se usan los **controles multimedia de Windows (SMTC)** como capa universal: saber qué suena, pausar, saltar. Funciona con cualquier app sin iniciar sesión, pero **no puede elegir playlist**, así que solo no basta.

**Lenguajes:** el ASI en **C++** (estándar de la escena, todos los mods de referencia lo usan y el juego es de 32 bits).
El companion se escribe en **C# (.NET)** (decidido; ver sección 7).

---

## 2. Cómo funciona la música en estos juegos

- **EA Trax**: lista de canciones del juego. En Opciones → Audio → EA Trax cada canción se puede poner en
  *Frontend* (menús), *In-Game* (carreras), *Todas* u *Off*. El juego tiene así dos "playlists" implícitas
  y cambia de una a otra solo al entrar o salir de una carrera. Es exactamente el comportamiento que el mod copia.
- **Aviso de canción**: al empezar un tema el juego muestra título y artista (en menús y al arrancar la carrera).
  El mod quiere reutilizar ese aviso para mostrar la canción del servicio.
- **Audio**: la música se transmite desde archivos de EA (`.mus` / `.asf` / `.mpf`, audio EA ADPCM). El volumen
  de música es un control propio del juego.
- **Estado del juego**: internamente hay un gestor de flujo (*GameFlowManager*) que indica si se está en el
  frontend (menús), cargando o en carrera. Las direcciones de memoria exactas para UG2 hay que confirmarlas
  con ingeniería inversa (fase 1); hay material público para partir (ver sección 3).

UG1/UG2 usan una generación del motor; MW y Carbon otra (más parecidas entre sí). UG1 es el más distinto
(el propio autor de NFS_CustomJukebox lo indica). Por eso el ASI tendrá una capa por juego.

## 3. Mods y proyectos existentes (para aprender, no para copiar)

| Proyecto | Juegos | Qué aporta |
|---|---|---|
| [ECM – External Custom Music](https://nfsmods.xyz/mod/3821) ([código](https://github.com/VelocityCL/ecm)) | UG2 (+ más) | Playlists separadas **FE** (menús) e **IG** (carrera) con archivos locales. Prueba de que el "cambio por estado" es viable en UG2. Usa BASS + overlay propio |
| [XNFSMusicPlayer](https://github.com/xan1242/XNFSMusicPlayer) (MIT, C++) | MW, Carbon | Sustituye el reproductor del juego, el juego controla el volumen, muestra info, soporta radios online. Referencia clave para MW/Carbon |
| [NFS_CustomJukebox](https://github.com/xan1242/NFS_CustomJukebox) (MIT) | ProStreet (MW/Carbon en TODO, UG2 "posible") | Inyecta canciones propias en la lista del jukebox sin tocar archivos. Referencia para la **idea EA Trax** |
| [nfsu2-re](https://github.com/yugecin/nfsu2-re) | UG2 | Ingeniería inversa de UG2: documentación, hooks y tabla de Cheat Engine |
| [NFSU2 Unlimiter](https://github.com/nlgxzef/NFSU2Unlimiter) | UG2 | Ejemplo maduro de ASI para UG2 |

Lo nuevo de este proyecto no es reproducir música propia (eso ya existe con archivos locales), sino
**conectar el juego con servicios de streaming** y que sea el juego quien los dirija.

## 4. Evaluación: API de los servicios vs controles del SO

### Controles multimedia de Windows (SMTC)
`GlobalSystemMediaTransportControlsSessionManager` ve cualquier app que reproduzca música (Spotify, Tidal, navegador, Pear…).
- ✅ Sin login ni claves; universal; da título, artista, álbum, carátula, posición; play/pausa/siguiente/anterior.
- ❌ **No puede elegir una playlist** ni sabe de playlists. Solo controla "lo que esté sonando".
- ❌ Solo Windows (bajo Proton/Wine no hay SMTC).
- **Rol**: capa universal de "qué suena" y controles básicos; respaldo para cualquier servicio.

### Spotify — Web API (fase 2, primer servicio)
- ✅ Permite todo lo necesario: listar tus playlists, **reproducir una playlist concreta** en un dispositivo (Spotify Connect),
  shuffle, siguiente, saber qué suena, reanudar en una canción y posición concretas.
- ⚠️ Requiere **Spotify Premium** para controlar la reproducción.
- ⚠️ Desde febrero 2026 el *Development Mode* exige Premium al dueño de la app, **máx. 5 usuarios por Client ID** y 1 Client ID por desarrollador
  ([anuncio](https://developer.spotify.com/blog/2026-02-06-update-on-developer-access-and-platform-security),
  [guía de migración](https://developer.spotify.com/documentation/web-api/tutorials/february-2026-migration-guide)).
  Los endpoints del reproductor y `GET /me/playlists` siguen disponibles; `GET /playlists/{id}/tracks` pasa a `/items`.
  - Uso personal: sin problema.
  - Si se publica el mod: cada usuario crea su propio Client ID (gratis, 5 min, se explica en la guía de instalación), como hacen muchas herramientas open source de Spotify.
- La reproducción la hace la app de Spotify de escritorio (o cualquier dispositivo Connect).

### YouTube Music (fase 4)
- ❌ No hay API oficial de reproducción. La YouTube Data API solo sirve para leer playlists, y sus términos no permiten reproducir el audio por separado.
- ✅ **[Pear Desktop](https://github.com/pear-devs/pear-desktop)** (antes *th-ch/youtube-music*, MIT, no oficial) tiene un plugin **API Server**
  (HTTP local, puerto 26538 por defecto) que permite controlar la reproducción y saber qué suena; es lo que usan herramientas como Songify.
- Plan: proveedor "YouTube Music vía Pear". Hay que confirmar en fase 4 qué endpoints exactos tiene para cargar una playlist por ID.
- Respaldo: SMTC con YT Music abierto en el navegador (sin elegir playlist).

### Tidal (fase 6)
- ✅ API oficial (developer.tidal.com) para catálogo, playlists y colección del usuario.
- ❌ La app de escritorio de Tidal **no expone control externo** salvo SMTC; Tidal Connect no sirve para PC→PC.
- Opciones a evaluar en su fase:
  1. **SDK oficial de reproducción web de Tidal** embebido en el companion (WebView2) → control total, el companion es el reproductor.
  2. App de escritorio + deep link (`tidal://playlist/...`) + SMTC → más simple, menos control.

### Conclusión
| Necesidad | Spotify | YouTube Music | Tidal |
|---|---|---|---|
| Elegir playlist por estado | Web API | Pear API Server | SDK web o deep link |
| Saber qué suena | Web API / SMTC | Pear / SMTC | SMTC / SDK |
| Play/pausa/saltar | Web API / SMTC | Pear / SMTC | SMTC / SDK |

El companion tiene una interfaz `IMusicProvider` (listar playlists, reproducir playlist, siguiente, pausa/reanudar,
canción actual, eventos) con una implementación por servicio, y SMTC como respaldo común.

## 5. Arquitectura

```
┌──────────────── speed2.exe (32 bits) ────────────────┐         ┌──────────── Companion (bandeja) ────────────┐
│  NFSMusicPlayer.asi (C++)                             │         │  Config: playlist de menús / de carreras     │
│   ├─ Núcleo: log, config .ini, cliente del pipe       │  JSON   │  Proveedores: Spotify │ YT Music │ Tidal    │
│   ├─ Capa del juego (UG2, UG1, MW, Carbon)            │◄──────►│  SMTC (respaldo universal)                  │
│   │   ├─ detección de estado (menú/carrera/pausa)     │  pipe   │  Volumen de la app de música (sesión audio) │
│   │   ├─ silenciar EA Trax                            │         │  Recuerda posición por estado               │
│   │   └─ mostrar canción con el aviso del juego       │         └──────────────────┬──────────────────────────┘
│   └─ Atajos (saltar canción)                          │                            │ API / HTTP local / SMTC
└──────────────────────────────────────────────────────┘                            ▼
                                                                   Spotify / Pear (YT Music) / Tidal
```

**Por qué dos procesos y no todo dentro del .asi:**
- El juego es de 32 bits y con poca memoria; meter HTTPS, OAuth y JSON dentro aumenta el riesgo de cuelgues.
- Si el companion falla, el juego sigue; si el juego se cierra, el companion lo sabe.
- El login OAuth abre el navegador: más fácil desde una app normal.
- Un solo companion sirve a los 4 juegos; solo el ASI cambia por juego.
- Permite escribir la mayor parte del proyecto en el lenguaje que prefieras.

### Comportamiento
1. El ASI detecta `FRONTEND → RACE` y envía `{"type":"state","state":"race"}`.
2. El companion guarda en qué canción y posición iba la playlist de menús, baja el volumen (fade), arranca la playlist de carreras (en shuffle o donde se quedó), sube el volumen.
3. Cuando cambia la canción, el companion envía `{"type":"track", title, artist, album}` y el ASI la muestra con el aviso del juego.
4. Al volver al menú se hace lo inverso, reanudando la playlist de menús donde se quedó (configurable: reanudar o canción nueva).
5. Pausa del juego → pausa la música (configurable).
6. El volumen de música del juego se aplica al volumen de la app de música (sesión de audio de Windows por proceso), así el control de volumen del juego "manda".

### Direcciones conocidas de UG2 v1.2 (de ECM, MIT)
| Dirección | Qué es | Uso |
|---|---|---|
| `0x008654A4` | Estado de TheGameFlowManager (3 = menús, 6 = carrera, 4/5 = cargando) | Fase 1 |
| `0x0083AA30` / `0x0083AA34` | Volumen de música FE / IG (float) | Fase 3 (silenciar EA Trax) y fase 5 (sincronizar volumen) |
| `0x004AC950` | SummonChyron (aviso de canción del juego) | Fase 3: anularlo para que no anuncie canciones del EA Trax |
| `0x004AC880` | Rellena el aviso (`Chyron_FE.fng` / `Chyron_IG.fng`) con título, artista y álbum | Fase 3: mostrar la canción del servicio |
| `0x005811E4` | `call bGetTicker` del bucle principal | Firma de versión y gancho del bucle |

## 6. Riesgos
- **Direcciones de memoria**: dependen de la versión del ejecutable (UG2 v1.2 es la habitual). El ASI comprobará la versión y se desactivará si no la reconoce.
- **Latencia**: Spotify Connect tarda ~0,5–2 s en cambiar de playlist; se disimula con fade.
- **Spotify dev mode**: límite de 5 usuarios por Client ID (ver arriba).
- **YT Music**: depende de una app no oficial (Pear).
- **Anti-cheat**: no aplica (juegos offline), pero se evitará tocar el modo online de servidores comunitarios.

## 7. Lenguajes

**ASI → C++ (x86, Visual Studio/CMake).** Todos los mods de referencia (XNFSMusicPlayer, Unlimiter, ECM, widescreen fixes) están en C++
y usan Ultimate ASI Loader; librerías de hooks como SafetyHook/MinHook. La parte C++ será pequeña: hooks + pipe.
(Rust también podría compilar un .asi, pero hay muchos menos ejemplos para estos juegos.)

**Companion → C# (.NET)** (decidido por Joel): acceso directo a SMTC y al volumen por aplicación de Windows,
buena librería de Spotify (SpotifyAPI-NET), named pipes nativos, app de bandeja sencilla.

## 8. Hoja de ruta

| Fase | Objetivo | Resultado comprobable |
|---|---|---|
| 0 | Repo, CI, ASI mínimo que carga en UG2 y escribe log con el juego detectado | `NFSMusicPlayer.log` dice "NFS Underground 2 detectado" |
| 1 | **Detectar estado en UG2** (menú/carrera/pausa/carga) con Cheat Engine + nfsu2-re + ECM como referencia | El log registra cada cambio de estado |
| 2 | Companion + pipe + **Spotify**: cambia de playlist al entrar/salir de carrera | **MVP jugable** |
| 3 | Silenciar EA Trax y **mostrar la canción con el aviso del juego** | Se ve título/artista como si fuera EA Trax |
| 4 | **YouTube Music** (Pear) + respaldo SMTC | Igual que la fase 2 con YT Music |
| 5 | Pulido: volumen sincronizado, fades, pausa, atajo para saltar, UI de configuración | |
| 6 | **Tidal** | |
| 7 | Portar a **MW** y **Carbon** (con XNFSMusicPlayer de referencia), luego **UG1** | |
| 8 | Evaluar la **idea EA Trax** ([IDEAS.md](IDEAS.md)) | |

## 9. Qué necesitarás tú (sin experiencia previa en mods)
- NFS Underground 2 en PC (versión 1.2) para probar.
- [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader) (se instala copiando un `dinput8.dll`).
- Visual Studio 2022 Community con "Desarrollo para el escritorio con C++" (o usar los binarios que genera el CI de GitHub).
- Cheat Engine para la fase 1 (te guiaré paso a paso).
- Spotify Premium y una app creada en developer.spotify.com para la fase 2.
