# Contexto del proyecto: `yt-dlp-qt`

Documento de referencia rápida para proporcionar contexto en futuras conversaciones.

## Resumen general

- **Ruta local**: `/home/angel/Programs/yt-dlp-qt`
- **Repositorio GitHub**: `https://github.com/Fimbrostilk/yt-dlp-qt` (rama `main`, última Release: **`v1.0.0`**)
- **Lenguaje / Stack**: C++20, CMake ≥ 3.20, Qt 6 Widgets (`Core`, `Gui`, `Widgets`, `Network`).
- **Dependencias en tiempo de ejecución**: `yt-dlp` y `ffmpeg` (autodetectados en `PATH`, junto al ejecutable o mediante ruta personalizada en Ajustes).
- **Plataformas objetivo**: Linux (`x86_64` AppImage, integrado con KDE Plasma) y Windows (`x64` Portable ZIP).

## Arquitectura y mapa de archivos

### 1. Núcleo (`ytdlp_core`, librería estática compartida entre la app y los tests)

Definido en `CMakeLists.txt`.

- `src/models/`:
  - `DownloadItem.h/.cpp`:
    - Enumeraciones: `DownloadMode` (`VideoAudio`, `AudioOnly`, `CustomFormat`), `SponsorBlockMode` (`Off`, `Remove`, `Mark`), `TaskStatus` (`Queued`, `Running`, `Paused`, `Completed`, `Failed`, `Cancelled`).
    - Estructuras: `VideoFormat`, `PlaylistEntry`, `MediaInfo`, `DownloadOptions` (serializable a JSON) y `DownloadTask` (estado, progreso, velocidad, ETA, tamaño total, archivo destino, salida de log y serialización JSON para historial).
- `src/core/`:
  - `YtDlpRunner.h/.cpp`:
    - Detección automática de ejecutables (`detectYtDlpPath`, `detectFfmpegPath`).
    - Construcción de argumentos (`buildCommandArgs`) y vista previa legible del comando (`formatCommandForDisplay`).
    - Obtención asíncrona de metadatos (`--dump-single-json`) y verificación de versión (`checkVersion`).
    - Parsers puros de salida (`parseProgressLine`, `parseDestinationLine`, `parseStageDetail`, `parseMediaInfoJson`).
  - `DownloadManager.h/.cpp`:
    - Gestor de cola concurrente (`maxConcurrent`, por defecto 2) basado en `QProcess`.
    - Control de ciclo de vida: encolar, pausar (preservando `.part`), reanudar (`--continue`), cancelar, reintentar, eliminar y limpiar finalizadas.
    - Emisión de logs en vivo (`taskLogAppended`) e historial persistente en JSON (`loadHistory` / `saveHistory`).

### 2. Interfaz de Escritorio (`src/ui/`)

- `MainWindow.h/.cpp`:
  - Análisis de URLs con vista previa (miniatura descargada con `QNetworkAccessManager`, título, canal, duración y elementos de playlist).
  - Modos de descarga:
    - **Video + Audio**: selector de resolución máxima (`best`, 4K, 1440p, 1080p, 720p, 480p, 360p) y contenedor (`mp4`, `mkv`, `webm`, `auto`).
    - **Solo Audio**: formatos `mp3`, `opus`, `flac`, `m4a`, `wav`, calidad de audio, incrustación de carátula y metadatos.
    - **Formato específico**: tabla interactiva y filtrable con los formatos reales del video y combinación automática con el mejor audio (`+ba`).
  - Subtítulos oficiales y autogenerados (idiomas detectados + incrustación), selección de elementos de playlist (`-I 1-5,8`), cookies de navegador (`firefox`, `chrome`, `chromium`, `brave`, `edge`, `vivaldi`, `opera`), **SponsorBlock** (eliminar o marcar categorías), recorte por rango de tiempo (`--download-sections`), límite de velocidad, argumentos extra y vista previa en vivo del comando `yt-dlp`.
  - Pestañas de cola activa (progreso, velocidad, ETA, visor de log en directo) e historial persistente con buscador, abrir archivo/carpeta y volver a descargar.
- `SettingsDialog.h/.cpp`:
  - Configuración persistente de rutas de `yt-dlp` y `ffmpeg`, carpeta de salida predeterminada, plantilla de nombres (`outputTemplate`), descargas simultáneas y comprobación de versión.

### 3. Tests y CI/CD

- `tests/fake_ytdlp.cpp`: ejecutable C++ nativo que simula `yt-dlp` (compatible con Linux y Windows sin depender de bash ni Python).
- `tests/test_core.h/.cpp`: pruebas unitarias (`QtTest`) de construcción de argumentos, parseo de JSON/progreso/destino, ejecución de cola concurrente, pausa/reanudación e historial JSON.
- `.github/workflows/release.yml`: en cada push a `main` o tag `v*` compila, ejecuta `ctest` y genera:
  - **Linux (`x86_64` AppImage)**: Qt 6 + `linuxdeploy`.
  - **Windows (`x64` Portable ZIP)**: MSYS2 UCRT64 (`mingw-w64-ucrt-x86_64-qt6-base`, `qt6-tools` / `windeployqt`).

## Compilación y pruebas locales

```bash
cd /home/angel/Programs/yt-dlp-qt
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
QT_QPA_PLATFORM=offscreen ctest --test-dir build --output-on-failure
./build/yt-dlp-qt
```

## Convenciones y detalles importantes

- **Advertencias**: compila con `-Wall -Wextra -Wpedantic` (mantener 0 warnings).
- **Tests portables**: mantener `fake_ytdlp` como binario C++ compilado por CMake para que `ctest` funcione sin scripts externos en Windows CI y Linux.
- **Tema de escritorio**: respetar la paleta nativa de KDE Plasma / sistema operativo.
