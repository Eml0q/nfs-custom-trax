# Ideas para evaluar más adelante

## Gestionar las canciones de los servicios desde el EA Trax del juego
*(Propuesta de Joel, pendiente de evaluar en la fase 8 del plan)*

En los NFS clásicos, el menú EA Trax permite poner cada canción en **Frontend**, **In-Game**, **Todas** u **Off**.
La idea es que las canciones de las playlists del servicio aparezcan en esa lista para decidir desde el propio
juego si cada canción suena en menús, en carreras o en ambos.

**Cómo podría hacerse**
- Inyectar entradas en la lista del jukebox, como hace [NFS_CustomJukebox](https://github.com/xan1242/NFS_CustomJukebox)
  (ProStreet; UG2 marcado como "posible" por su autor).
- El companion envía al ASI la lista de canciones de una o varias playlists; el ASI las mete en el EA Trax.
- Lo que el jugador elija (FE / IG / Todas / Off) se guarda en un archivo del mod (no en la partida, para no corromperla)
  y el companion arma con eso la cola de menús y la de carreras.

**Retos**
- La lista del EA Trax tiene un tamaño pensado para ~30 canciones; las playlists pueden tener cientos.
- El juego guarda el estado del EA Trax en la partida: hay que evitar corromperla (NFS_CustomJukebox necesitó un "RepairJukebox").
- UG1 funciona distinto al resto.

## Otras ideas
- Mostrar la carátula del álbum en el aviso de canción.
- Playlist distinta por tipo de carrera (drift, drag, circuito, URL…) o para persecuciones en MW/Carbon (heat).
