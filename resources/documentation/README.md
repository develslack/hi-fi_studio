# HI-FI Studio

Suite de audio todo en uno para GNU/Linux escrita en C11 y GTK 3.

## Funcionalidades principales
- **Reproductor de audio:** reproducción de MP3, OGG, FLAC, WAV y otros formatos soportados por GStreamer, con reproducción sin pausas (*Gapless*), modo aleatorio (*Shuffle*), repetición (Álbum / Pista), cola de reproducción, historial persistente e integración MPRIS2 con las teclas multimedia del escritorio.
- **Ecualizador y visualización:** ecualizador gráfico de 10 bandas en tiempo real con 7 preajustes (`Flat`, `Pop`, `Rock`, `Soft`, `Soft Rock`, `Reggae`, `Classic`) más curva personalizada, analizador de espectro de 24 bandas y vúmetro estéreo `L / R`.
- **Extractor y conversor:** conversión por pista o álbum completo y extracción de CD de audio (`cdda://`) hacia **FLAC**, **MP3**, **OGG** o **WAV** con control de calidad, frecuencia de muestreo, canales y copiado automático de metadatos.
- **Editor de etiquetas y carátulas:** edición individual o en lote (`Aplicar a álbum`), autocompletado desde nombres de archivo y detección/asignación de carátulas (`- front.jpg/png/jpeg`).

## Atajos de teclado
- `Espacio`: Reproducir / Pausar
- `Ctrl + F`: Mostrar y enfocar la barra de búsqueda
- `Ctrl + E`: Mostrar / ocultar el editor de etiquetas
- `Ctrl + Derecha` / `Ctrl + Izquierda`: Pista siguiente / anterior
- `F1`: Abrir manual rápido y atajos de teclado
- `Ctrl + Q`: Salir

## Compilación e instalación
```bash
./build.sh --clean --debug -x          # Compilar en modo debug y ejecutar
./build.sh --clean --release --install # Instalar en /opt/hifiStudio/
./build.sh --clean --make-deploy-linux # Generar instalador autocontenido .run
