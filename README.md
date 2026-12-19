# yt-dlp Qt

Aplicación de escritorio nativa en **C++20 y Qt 6 Widgets** para usar `yt-dlp` de manera cómoda en Linux (integrada con KDE Plasma) y Windows.

## Descarga (Releases)

Descarga la última versión lista para usar desde la sección [Releases](https://github.com/Fimbrostilk/yt-dlp-qt/releases):

- **Linux (`x86_64`)**: `yt-dlp-qt-vX.Y.Z-linux-x86_64.AppImage` (`chmod +x` y ejecutar).
- **Windows (`x64`)**: `yt-dlp-qt-vX.Y.Z-windows-x64.zip` (descomprimir y ejecutar `yt-dlp-qt.exe`; opcionalmente puedes colocar `yt-dlp.exe` y `ffmpeg.exe` en la misma carpeta).

## Funcionalidades

- **Vista previa de metadatos**: analiza enlaces para ver miniatura, título, canal, duración y elementos de playlist antes de descargar.
- **Selector de calidad y formatos**:
  - Modo **Video + Audio** (hasta 4K, contenedor MP4 / MKV / WebM / automático).
  - Modo **Solo Audio** (MP3, Opus, FLAC, M4A, WAV con selector de calidad, carátula y metadatos).
  - Modo **Formato específico**: tabla interactiva y filtrable con todos los formatos disponibles del video y combinación automática con el mejor audio (`+ba`).
- **Subtítulos**: descarga de subtítulos oficiales y autogenerados, selección por idioma (con lista de idiomas detectados) e incrustación en el video.
- **Playlists**: detección automática, lista de elementos y selección por rango (`-I 1-5,8`).
- **Opciones avanzadas**: cookies del navegador (`firefox`, `chrome`, `chromium`, `brave`, etc.), **SponsorBlock** (eliminar o marcar capítulos por categoría), recorte por tiempo (`--download-sections`), límite de velocidad, argumentos extra y **vista previa en vivo del comando `yt-dlp`**.
- **Cola de descargas concurrente**: progreso en vivo, velocidad, ETA, pausar y reanudar (continuando archivos `.part` con `--continue`), cancelar, reintentar y visor de registro (`yt-dlp` log) en directo.
- **Historial persistente**: buscador, abrir archivo/carpeta y volver a descargar con un clic.

## Requisitos en ejecución

- `yt-dlp` (Linux Arch/EndeavourOS: `sudo pacman -S yt-dlp` | Windows: `winget install yt-dlp.yt-dlp`)
- `ffmpeg` (para combinar video/audio, extraer audio e incrustar carátulas/subtítulos)

## Compilación desde código fuente

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
ctest --test-dir build --output-on-failure
./build/yt-dlp-qt
```

### Instalar en Linux (opcional)

```bash
sudo cmake --install build --prefix /usr/local
```
