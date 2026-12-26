# Open Deck Export

Aplicación de escritorio **open source** para analizar música y preparar
memorias USB compatibles con reproductores **Pioneer DJ** (formato rekordbox),
sin depender de rekordbox.

**Estado:** funciones principales implementadas, con pruebas automatizadas de
biblioteca, análisis, exportación y conversión. La interfaz incluye carpetas de
playlists, selección múltiple, importación en segundo plano, preescucha y
exportación selectiva. El conversor protege archivos existentes y verifica PCM
antes de publicar el WAV. La **validación en hardware real** sigue pendiente.

Ver [diagnóstico y soluciones](docs/revision-suite-dj.md) y
[matriz de compatibilidad](docs/compatibility.md).

## Inicio rápido

Desde la raíz del proyecto, si ya lo compilaste:

```sh
./build/open-deck-export
```

Para preparar un set, importa tu música, organízala en playlists, analiza
las pistas y exporta la selección al USB. Si el reproductor requiere WAV,
convierte primero los FLAC desde la propia app y selecciona los WAV verificados
al exportar. [Ver los pasos completos](#uso).

## Objetivo

Replicar el flujo del modo *EXPORT* de Rekordbox con código propio:

1. Arrastrar canciones o importar carpetas.
2. Analizar (BPM, tonalidad, beatgrid, waveform) — en un hilo de trabajo, con FFmpeg.
3. Crear y editar playlists, hot cues, memory cues y loops.
4. Exportar a una memoria USB detectada automáticamente, generando `export.pdb`
   (DeviceSQL) y los análisis `ANLZ`.
5. Validar las exportaciones antes de darlas por buenas.
6. Convertir FLAC a WAV PCM para cabina, restaurar metadata y proteger WAV existentes.

> **Importante**: este proyecto **no afirma compatibilidad con hardware** salvo
> que una exportación haya sido **probada físicamente** en un reproductor. Se
> distingue entre *generada*, *validada estructuralmente* y *probada en hardware*.

## Requisitos

- Linux (inicialmente; Windows/macOS después).
- C++20, CMake ≥ 3.22, Ninja o Make.
- Qt 6.5+ (Core, Gui, Qml, Quick, QuickControls2, QuickLayouts, Sql, Dialogs).
- TagLib ≥ 1.12.
- SQLite3.
- **FFmpeg** (`ffmpeg` en el `PATH`) para el análisis musical y el conversor.
- Qt Multimedia (`qml6-module-qtmultimedia`) para reproducir, pausar, desplazar
  la reproducción y controlar volumen desde la tabla o un cue.
- **OpenSSL / libcrypto** (`libssl-dev`) para el cifrado SQLCipher 4.

En Ubuntu/Debian:

```sh
sudo apt install cmake ninja-build g++ ffmpeg \
    qt6-base-dev qt6-declarative-dev qt6-tools-dev \
    qml6-module-qtquick qml6-module-qtquick-controls \
    qml6-module-qtquick-layouts qml6-module-qtquick-dialogs \
    qml6-module-qtmultimedia \
    libsqlite3-dev libtag1-dev libssl-dev
```

## Compilación

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
./build/open-deck-export
```

## Instalación y comando `open-deck-export`

Para poder lanzar la aplicación con el comando `open-deck-export` desde
cualquier directorio (y tener un acceso directo en el menú de aplicaciones):

```sh
cmake --install build --prefix "$HOME/.local"
open-deck-export
```

Esto instala en `~/.local`:

| Ruta | Contenido |
|---|---|
| `bin/open-deck-export` | el ejecutable |
| `bin/OpenDeckExport/` | el módulo QML (`qmldir` + `.qml`) que el motor necesita en el import path |
| `share/applications/open-deck-export.desktop` | acceso directo del menú, con `Exec=open-deck-export` |
| `share/icons/hicolor/scalable/apps/open-deck-export.svg` | icono |
| `share/doc/open-deck-export/` | README, licencia y `docs/` |

`~/.local/bin` debe estar en el `PATH` (lo está por defecto en la mayoría de
las distribuciones). Para un icono en el escritorio, copia el `.desktop` a
`~/Desktop/` y márcalo como confiable:

```sh
cp ~/.local/share/applications/open-deck-export.desktop ~/Desktop/
chmod +x ~/Desktop/open-deck-export.desktop
gio set ~/Desktop/open-deck-export.desktop metadata::trusted true
```

> El directorio `bin/OpenDeckExport/` no es opcional: `loadFromModule()` de Qt
> necesita el `qmldir` en el import path. Sin él, un binario instalado fuera del
> directorio de compilación falla con *«Module OpenDeckExport contains no type
> named Main»* aunque el QML también esté compilado dentro del `qrc`.

## Pruebas

```sh
ctest --test-dir build --output-on-failure
```

O los ejecutables por separado: `open-deck-tests`, `open-deck-tests-devicesql`,
`open-deck-tests-anlz`, `open-deck-tests-ui`, `open-deck-tests-analysis`,
`open-deck-tests-devices`, `open-deck-tests-export-controller`,
`open-deck-tests-export`.

## Arquitectura (resumen)

- `src/core` — modelos de dominio (`Track`, `Playlist`).
- `src/library` — SQLite (`DatabaseManager`, `TrackRepository`,
  `PlaylistRepository`), importación (`AudioImportService`) y carátulas
  (`ArtworkExtractor`).
- `src/audio` — análisis musical: `AudioAnalysisService` (decodifica con
  FFmpeg y calcula BPM, beat grid, tonalidad Camelot y waveform).
- `src/devices` — `UsbDeviceManager`: detección de volúmenes extraíbles
  montados (excluye las particiones internas, aunque sean FAT32).
- `src/export/devicesql` — escritor y lector del formato DeviceSQL
  (`export.pdb`).
- `src/export/anlz` — escritor de los ficheros de análisis `.DAT`, `.EXT` y
  `.2EX`.
- `src/export/onelibrary` — `DeviceLibraryWriter` (esquema de 22 tablas de
  OneLibrary) y `SqlCipherWriter` (cifrado SQLCipher 4 con OpenSSL).
- `src/export` — `ExportManager`, `ExportManifest` (exportación incremental) y
  `ExportValidator` (relectura independiente).
- `src/ui` — interfaz Qt Quick/QML: `LibraryController`, `PlaylistController`,
  `CueController`, `DeviceController`, `AnalysisController`, `ExportController`
  y `ConversionController`. El análisis, la exportación y la conversión corren
  en hilos aparte; la ventana del conversor es independiente.

Ver [docs/architecture.md](docs/architecture.md).

## Flujo de datos

La biblioteca local es el **origen de verdad**; el USB es un *render* de esa
biblioteca. Nada se lee de rekordbox y nada se fusiona con una exportación
anterior.

```text
  ARCHIVOS DE AUDIO (disco local o USB)
        │
        ├── AudioImportService (TagLib) ── título, artista, álbum, género,
        │                                 año, duración, sample rate/depth,
        │                                 bitrate, canales + SHA-256
        ├── AudioAnalysisService (FFmpeg) ─ BPM, tonalidad Camelot,
        │                                 beat grid, waveform (150 col/s)
        ├── ArtworkExtractor (TagLib) ──── carátula JPEG embebida
        └── PlaylistRepository ─────────── listas, carpetas y su orden
                    │
                    ▼
  ┌───────────────────────────────────────────────┐
  │ SQLite local  ~/.local/share/OpenDeckExport/   │
  │               OpenDeckExport/library.db (v3)  │
  │                                               │
  │  tracks · playlists · playlist_entries        │
  │  track_beats · track_cues · track_waveform    │
  │  schema_version (migraciones 1 → 2 → 3)       │
  └───────────────────────────────────────────────┘
                    │
      ┌─────────────┴──────────────┐
      ▼                            ▼
  INTERFAZ QML              EXPORTACIÓN
  LibraryController         ExportManager::buildLibrary()
  PlaylistController          │  (hilo de la interfaz, ~50 ms:
  DeviceController            │   resuelve pistas, rutas, ids y
  AnalysisController          │   precarga el análisis de la BD)
  ExportController            ▼
                         ExportLibrary  (autocontenido, sin BD)
                                │
                                ▼
                         ExportWorker (QThread)
                                │
                                ▼
                    VOLUMEN USB  (FAT32 / MBR)
```

Detalle de las etapas:

| # | Etapa | Qué ocurre | Dónde |
|---|-------|------------|-------|
| 1 | **Importación** | Drag & drop → `AudioImportService::readMetadata` (TagLib) + hash SHA-256; se deduplica por hash o ruta y se inserta en `tracks`. | `LibraryController::importFiles` |
| 2 | **Análisis** | `ffmpeg` decodifica a PCM mono 22050 Hz; se calculan BPM, beat grid, tonalidad y waveform. Los resultados se guardan en `tracks`, `track_beats` y `track_waveform`. | `AnalysisController` → `AnalysisWorker` (hilo aparte) |
| 3 | **Listas** | El usuario crea listas/carpetas y añade pistas con `+`; se guardan en `playlists` (`parent_id`, `is_folder`, `sort_order`) y `playlist_entries` (`position`). | `PlaylistController` |
| 4 | **Detección USB** | `QStorageInfo` + sysfs: sólo volúmenes FAT32/exFAT cuyo bus sea USB o cuyo disco sea extraíble; se excluyen `/`, `/boot/efi`, loops. Refresco cada 3 s. | `DeviceController` |
| 5 | **Preparación** | Se unen las pistas de las listas, se asignan ids densos 1..N y se calculan las tres rutas de cada pista. | `ExportManager::buildLibrary` |
| 6 | **Escritura** | Copia de audio, ficheros ANLZ, carátulas y `export.pdb`, en segundo plano con progreso y cancelación. | `ExportWorker` → `ExportManager::write` |
| 7 | **Validación** | Un lector independiente vuelve a leer `export.pdb` y comprueba rutas, jerarquía, entradas y que existan audio y ANLZ; además descifra y consulta `exportLibrary.db`. | `ExportValidator` |
| 8 | **Incremental** | Un manifiesto JSON con el hash de cada pista permite reutilizar audio y ANLZ sin cambios y borrar los huérfanos. | `ExportManifest` |

> El análisis es **optativo**: si una pista no se ha analizado, se exporta igual,
> pero sus ANLZ no llevan `PQTZ` y la waveform sale plana.

## Cómo exporta los archivos

### 1. Las tres rutas de cada pista

`buildLibrary` decide, para cada pista, tres rutas **absolutas respecto a la
raíz del volumen** y con barras `/` (como hace rekordbox):

| Campo | Ejemplo | Uso |
|---|---|---|
| `devicePath` | `/Contents/Lauer/Lauer - Embalmed In Martino/Martino.flac` | Dónde se copia el audio; se guarda en la cadena 20 de la fila de pista. |
| `fileName` | `Martino.flac` | Cadena 19. |
| `analyzePath` | `/PIONEER/USBANLZ/P05A/0002ABCD/ANLZ0000.DAT` | Cadena 14; apunta al `.DAT`. |

- El audio se organiza en `/Contents/<artista>/<álbum>/<título>.<ext>`;
  los nombres se sanitizan (caracteres prohibidos en FAT32) y el título se
  trunca a 43 caracteres. Los duplicados reciben ` (2)`, ` (3)`…
- Si falta el tag de título se usa el nombre del archivo.
- El directorio del análisis es un **hash de la ruta del audio** sobre sus
  unidades UTF-16 (`h = h*0x34F5501D + c*0x93B6`, `h %= 0x30D43`, siete bits
  de `h` para el shard `P###`). El CDJ-3000 lo recalcula él mismo, así que no
  basta con que `analyze_path` apunte al sitio correcto: los ficheros tienen
  que estar ahí.
- `fileType` se deduce de la extensión: 1 MP3, 4 M4A, 5 FLAC, 11 WAV, 12 AIFF.

### 2. El volumen que se escribe

```text
/Contents/<artista>/<álbum>/<tema>.<ext>          audio copiado
/PIONEER/rekordbox/export.pdb                     base de datos DeviceSQL
/PIONEER/USBANLZ/P###/<hash>/ANLZ0000.DAT          beat grid, cues, previews
/PIONEER/USBANLZ/P###/<hash>/ANLZ0000.EXT          waveforms de detalle/color
/PIONEER/USBANLZ/P###/<hash>/ANLZ0000.2EX          waveforms de 3 bandas (CDJ-3000)
/PIONEER/Artwork/<carpeta>/a<n>.jpg                carátula 80×80
/PIONEER/Artwork/<carpeta>/a<n>_m.jpg              carátula 240×240
```

### 3. `export.pdb` (DeviceSQL, *little endian*)

- Páginas de **4096 bytes**. La página 0 lleva la cabecera
  (`len_page`, `num_tables`, `next_unused_page`, `sequence`) y el directorio de
  **20 tablas**, todas presentes y en orden, incluso las vacías.
- Cada tabla empieza por una página *sentinel* (índice impar `2n+1`) y sigue
  con páginas de datos (`0x24`). El índice de filas se construye **hacia atrás**
  desde el final de la página, en grupos de 16 huecos de 36 bytes.
- Las cadenas DeviceSQL son ASCII corto (byte impar), ASCII largo (`0x40`) o
  UTF-16LE (`0x90`); las largas se alinean a 4 bytes respecto al inicio de la
  fila.
- La **fila de pista** (tabla 0) tiene una cabecera fija de `0x88` bytes con
  BPM×100, bitrate, sample rate/depth, duración, año, rating, color, tipo de
  fichero y las referencias a las tablas pequeñas, más 21 desplazamientos a
  cadenas (`title`, `filename`, `file_path`, `analyze_path`, …).
- Las **listas** viven en dos tablas: `07 playlist_tree`
  (`parent_id`, `sort_order`, `id`, `raw_is_folder`, nombre) y
  `08 playlist_entries` (`entry_index`, `track_id`, `playlist_id`). Las
  listas de primer nivel tienen `parent_id = 0`; las carpetas se exportan como
  carpetas del menú.
- Las tablas pequeñas (`01`–`06`) internan géneros, artistas, álbumes, sellos,
  tonalidades y colores; `16`–`18` son los menús de navegación del reproductor.

### 4. ANLZ (*big endian*, lo contrario que `export.pdb`)

Cabecera `PMAI` de 28 bytes + secciones etiquetadas
(`fourcc`, `len_header`, `len_tag`). El reproductor deduce `.EXT` y `.2EX`
cambiando la extensión del `.DAT` al que apunta `analyze_path`.

| Fichero | Secciones en orden |
|---|---|
| `.DAT` | `PPTH`, `PVBR`, `PQTZ`, `PWAV`, `PWV2`, `PCOB` (hot), `PCOB` (memoria) |
| `.EXT` | `PPTH`, `PWV3`, `PCOB` ×2, `PCO2` ×2, `PWV5`, `PWV4` |
| `.2EX` | `PPTH`, `PWV7`, `PWV6` |

- `PQTZ` lleva cada beat: posición en el compás (1–4), tempo×100 y tiempo en ms.
- `PWAV`/`PWV2` son previews de 400/100 columnas; `PWV3`/`PWV5`/`PWV7` van a
  150 columnas por segundo; `PWV4`/`PWV6` a 1200 columnas.
- `PCOB`/`PCO2` guardan hot cues, memory cues y loops.

### 5. `exportLibrary.db` (OneLibrary / Device Library Plus)

Para los reproductores de 2023 en adelante (CDJ-3000X, XDJ-AZ, OPUS-QUAD,
OMNIS-DUO) se escribe además una base SQLite **cifrada con SQLCipher 4** con
22 tablas (`content`, `playlist`, `playlist_content`, `cue`, `artist`, `album`,
`genre`, `label`, `key`, `color`, `image`, `menuItem`, `category`, `sort`,
`property`, …). La clave es pública y está documentada por `pyrekordbox`.

El cifrado se implementa con **OpenSSL** (sin depender de la librería
SQLCipher): página de 4096 bytes con 80 reservados, `PBKDF2-HMAC-SHA512`
(256000 iteraciones) para la clave AES-256-CBC, una segunda derivación para la
clave HMAC, IV por página y `HMAC-SHA512(ciphertext || IV || nº de página)`.
El formato se ha **verificado abriendo el resultado con el CLI real de
SQLCipher 4.13** (`PRAGMA integrity_check` → `ok`).

### 6. Exportación incremental

La exportación incremental verifica el contenido del origen, el audio ya
copiado y los tres ANLZ antes de reutilizarlos. Tras publicar una versión
válida, elimina las copias obsoletas que el manifiesto identifica como propias
y cuyo contenido sigue intacto. Las bases del USB se regeneran en cada operación.

La app prepara los archivos nuevos en una carpeta temporal del USB y valida
el conjunto antes de publicarlo. Durante la publicación mantiene copias de
respaldo de los archivos sustituidos. Si hay una desconexión con la publicación
en curso, reconecta el USB y vuelve a iniciar una exportación al mismo destino.
La app intenta recuperar la versión anterior antes de empezar la nueva.

### 7. Concurrencia y validación

- `ExportManager::buildLibrary()` es lo único que toca SQLite y corre en el
  hilo de la interfaz (~50 ms). `ExportManager::write()` es estático y recibe
  una `ExportLibrary` ya resuelta: puede ejecutarse en cualquier hilo.
- `ExportController` lanza un `QThread`; la UI sigue respondiendo, muestra el
  progreso pista a pista y permite cancelar entre pistas.
- Antes y después de publicar, el validador comprueba las rutas de audio, la
  estructura y ruta interna de los ANLZ, y que Device Library y OneLibrary
  coincidan en pistas, jerarquía y orden del set cuando se generan ambas.

El desglose byte a byte, con tablas de offsets y las referencias a las
especificaciones públicas, está en
[docs/rekordbox-export.md](docs/rekordbox-export.md).

## Uso

1. **Importa música.** Arrastra archivos o carpetas a la ventana, o usa los
   botones de importación. La biblioteca guarda las rutas y los metadatos en
   SQLite. Los archivos originales se conservan en su ubicación.
2. **Organiza el set.** Crea una playlist o una carpeta. Selecciona la lista y
   abre **Toda la música / añadir pistas**. Puedes añadir temas uno a uno o
   seleccionar varios. Para cambiar el orden guardado, usa **Orden del set** y
   arrastra cada pista por el asa. Los otros criterios de orden solo cambian
   la vista.
3. **Analiza y prepara las pistas.** Pulsa **Analizar biblioteca** para
   calcular BPM, tonalidad, beatgrid y waveform. Usa la preescucha y el
   editor **Cues** para preparar hot cues, memory cues y loops. Desde un
   dispositivo USB también puedes pulsar **Analizar + exportar** para
   analizar las pistas pendientes de la selección.
4. **Convierte los FLAC que necesites.** Abre **Convertir FLAC → WAV**, añade
   los archivos y elige una carpeta de salida. El conversor comprueba que el
   audio PCM del WAV coincida con el del FLAC. Si activas **Exportar los FLAC
   como WAV verificado**, la app usa los WAV creados por el conversor y
   conserva el orden, los cues y el análisis de la playlist.
5. **Revisa el destino.** Pulsa **Exportar a USB…**, selecciona las listas o
   carpetas y elige el USB. **Otra carpeta…** permite generar una exportación
   local de prueba. Revisa el espacio disponible y los archivos ausentes. El
   **Perfil XDJ-RX original** activa el uso de WAV verificados para los FLAC
   y aplica comprobaciones preliminares de formato. Consulta la
   [matriz de compatibilidad](docs/compatibility.md) para conocer el estado
   de las pruebas en hardware.
6. **Exporta y expulsa el USB.** La selección reemplaza la biblioteca del
   destino. La app copia el audio, genera los archivos ANLZ y escribe
   `export.pdb` y, si está activado, `exportLibrary.db` (OneLibrary).
   La exportación incremental verifica los archivos antes de reutilizarlos.
   Cuando la app termine y valide la exportación, expulsa el USB desde el
   sistema.

### Si aparece «Pistas sin archivo»

- Si la música está en un disco desconectado, conéctalo y pulsa
  **Relocalizar** para conservar las pistas y su preparación.
- Si ya no tienes esos archivos, pulsa **Quitar ausentes** y confirma. La app
  vuelve a comprobar las rutas y quita de la biblioteca y de las playlists
  únicamente las pistas que siguen ausentes, junto con sus cues y análisis.
  Los archivos de audio se conservan.
- Si el USB se desconecta durante la publicación de una exportación,
  reconéctalo y vuelve a exportar al mismo destino. Antes de preparar el
  nuevo set, la app intenta recuperar la versión anterior.

### My Tags y bancos de hot cues

En **Exportar a USB… → My Tags y bancos…**, carga un archivo JSON como este.
Puedes usar solo una de las dos listas. Usa **Quitar JSON** para volver a la
exportación estándar.

```json
{
  "myTags": [
    {"category": "Energía", "name": "Warm-up", "tracks": ["/home/dj/Música/a.flac"]}
  ],
  "hotCueBanks": [
    {"name": "Entradas", "slots": [
      {"slot": 1, "track": "/home/dj/Música/a.flac", "cue": 2},
      {"slot": 4, "track": "/home/dj/Música/b.wav", "loop": 1}
    ]}
  ]
}
```

- Usa las rutas absolutas de las pistas importadas. Si exportas una copia WAV,
  escribe en el JSON la ruta del FLAC que figura en la biblioteca.
- Las etiquetas se escriben en `exportExt.pdb` para las pistas incluidas en el USB.
- Cada banco admite posiciones de 1 a 8. `cue` identifica un hot cue existente
  (1 = A, 2 = B) y `loop` identifica un loop guardado según su orden en el editor.
  Si un banco usa una pista que está fuera de las playlists elegidas, la app
  también exporta el audio de esa pista. El banco requiere OneLibrary.
- La lectura de My Tags y de los bancos en reproductores físicos está pendiente
  de validación por modelo y firmware.

## Análisis musical

`AudioAnalysisService` decodifica a PCM mono de 22050 Hz con `ffmpeg` y calcula:

- **BPM** por autocorrelación de una envolvente de onsets (con refuerzo de
  armónicos y corrección de octava);
- **beat grid** siguiendo onsets locales y variaciones graduales de tempo;
  si se elige BPM etiquetado, conserva una rejilla fija. No detecta compás;
- **tonalidad** con un cromagrama (FFT de 4096 puntos) correlacionado con los
  perfiles de Krumhansl-Schmuckler a lo largo de toda la pista, convertida a
  Camelot. La interfaz muestra confianza relativa y marca tonos inciertos con `?`;
- **waveform** de picos a 150 columnas por segundo.

Es una **estimación propia** que requiere revisión musical. El seguimiento local
no garantiza identificar correctamente síncopas, silencios o saltos abruptos
de tempo. La compatibilidad física depende del modelo y firmware ensayados.

## Conversión FLAC → WAV

El botón **«Convertir FLAC → WAV»** abre una **ventana independiente** con su
propia cola de archivos (arrastrar, añadir archivos o una carpeta) y carpeta de
destino. Cada conversión:

1. Por defecto conserva frecuencia, canales y profundidad del FLAC en WAV. El perfil de compatibilidad opcional genera PCM de 16 bits, 44,1 kHz y dos canales, con posible reducción de resolución.
2. Remuestrea y mezcla canales únicamente al seleccionar el perfil de compatibilidad.
3. Copia las etiquetas y la carátula con TagLib e informa si solo pudo
   conservar parte de las etiquetas.
4. Comprueba el formato final y el límite de tamaño de FAT32. Compara los
   hashes del audio del WAV y de una segunda decodificación del FLAC al
   formato de salida.

Los destinos ocupados reciben sufijos y cada WAV se verifica en un temporal
antes de publicarse sin reemplazar otro archivo. La verificación PCM calcula
el hash por bloques. Todo corre en un hilo aparte, con progreso, cancelación
y estado por archivo.
Verificado en `tests/unit/test_conversion.cpp` con un FLAC real con metadata.

## Empaquetado

```sh
./scripts/release.sh                 # build Release + tests + TGZ y DEB
./scripts/release.sh build-release   # directorio de build alternativo
```

`cmake/Packaging.cmake` instala el binario, el `.desktop`, el icono SVG y la
documentación, y configura CPack (TGZ + DEB). `include(cmake/Packaging.cmake)`
se ejecuta al final del `CMakeLists.txt`.

## Limitaciones actuales

- Importa metadatos (título, artista, álbum, género, año, duración, sample
  rate, profundidad, bitrate, canales) y los guarda en SQLite con
  deduplicación por hash SHA-256.
- Se escriben **los dos formatos**: `export.pdb` (CDJ-2000NXS2, CDJ-3000,
  XDJ-RX) y `exportLibrary.db` (CDJ-3000X, XDJ-AZ, OPUS-QUAD, OMNIS-DUO).
- My Tags y bancos de hot cues se pueden incluir mediante la configuración
  opcional de la fase 8. Los bancos se escriben en OneLibrary.
- Importación, análisis, exportación y conversión trabajan en segundo plano
  con progreso y cancelación. La API síncrona de importación se conserva para tests.
- Las pistas cuyo archivo de audio no existe se excluyen de las bases de datos
  exportadas; se informa del número de omitidas en el resultado.
- Una exportación a un USB lento puede tardar minutos: mientras tanto la
  interfaz sigue activa y muestra el avance.

## Roadmap

1. ✅ Fase 1 — proyecto, UI, drag & drop, SQLite, importación de metadatos.
2. ✅ Fase 2 — BPM, tonalidad, beatgrid y waveform (con FFmpeg).
3. ✅ Fase 3 — editor de hot cues, memory cues y loops en la interfaz.
4. ✅ Fase 4 — escritor DeviceSQL (`export.pdb`) con las veinte tablas.
5. ✅ Fase 5 — escritor ANLZ (`.DAT`, `.EXT`, `.2EX`).
6. ✅ Fase 6 — detección de memorias USB y validación de la exportación.
7. ✅ Fase 7 — Device Library Plus (SQLCipher 4), exportación incremental,
   empaquetado TGZ/DEB y conversor FLAC → WAV para cabina.
8. 🧪 Fase 8 — My Tags en `exportExt.pdb` y bancos en OneLibrary. Pruebas físicas pendientes.

## Licencia

Véase [LICENSE](LICENSE). El objetivo es GPL-3.0-or-later; revisar obligaciones
de Qt (LGPL), TagLib (LGPL/MPL) y FFmpeg (LGPL/GPL) antes de distribuir.

### Alcance de la validación musical

La detección de beats no confirma el compás. Las rejillas nuevas conservan
la posición de compás como desconocida; la exportación ANLZ usa un ciclo
1–4 convencional. Consulta [validación musical y de reproductores](docs/audio-validation.md)
para reproducir los ensayos y registrar pruebas físicas por modelo y firmware.
