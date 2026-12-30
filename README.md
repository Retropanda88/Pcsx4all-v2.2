# PCSX4ALL para Android (SDL2 + OpenGL ES)

Port de **PCSX4ALL v2.2**, emulador de PlayStation, a Android de 64 bits
(aarch64). Se compila en el propio teléfono con C4droid.

Port por **RetroPanda**.

## Qué trae este port

- SDL2 para video, audio, pantalla táctil y control (probado con control de PS4).
- Dibujo con la GPU del teléfono mediante OpenGL ES 2.0 (`src/gpu/gpu_gles`).
- Botones táctiles en pantalla y mapeo de botones.
- Menú de opciones con volumen, FPS, CPU Bias, BIOS, arreglos por juego,
  guardado de configuración y créditos.
- Ajustes de audio para reducir cortes y cambios de tono.

## Requisitos

- Teléfono ARM de 64 bits.
- GPU con la extensión `shader_framebuffer_fetch` (ARM o EXT).
- Permiso de almacenamiento.

Probado en un teléfono con GPU Mali-G52 MC2. En otros modelos puede variar.

## Cómo usarlo

Todo vive en la carpeta `pcsx4all/`, en la raíz del almacenamiento. Las
subcarpetas se crean solas al abrir la app.

| Ruta | Contenido |
|---|---|
| `pcsx4all/isos/` | tus juegos (`.bin`, `.img`, `.mdf`, `.iso`) |
| `pcsx4all/save/` | partidas guardadas del emulador |
| `pcsx4all/conf/` | configuración por juego y botones |
| `pcsx4all/*.mcr` | tarjetas de memoria |
| `pcsx4all/scph1001.bin` | BIOS, opcional |

Por defecto se usa la BIOS integrada (HLE), así que no necesitas ninguna.

Durante el juego, el botón **MENU** (o el botón PS del control) abre las
opciones.

## Compilar con C4droid

1. Instala C4droid con su compilador GCC y el complemento de SDL2.
2. Copia este repositorio a `/storage/emulated/0/pcsx4all`.
3. Abre el proyecto y presiona **Run**.

Después de actualizar archivos, ejecuta `make clean` antes de compilar.

### Compilación guiada por perfil (opcional)

En el `Makefile`:

1. `PGO = 1`, compila, juega unos minutos y vuelve a la lista de juegos
   (la app se cierra y guarda los datos en `perfil/`).
2. `PGO = 2` y vuelve a compilar.

Para generar una APK usa `PGO = 0` o `PGO = 2`.

## Reportar problemas

Abre un *issue* con el modelo del teléfono, la versión de Android, el juego y,
de la carpeta `pcsx4all/`, los archivos `rendimiento.log`, `arranque.log` y
`gpu_gles.log` (los que existan).

## Créditos

| Parte | Autores |
|---|---|
| Port Android (SDL2, OpenGL ES) | RetroPanda |
| PCSX4ALL Team | Franxis, Chui, Unai |
| PCSX / PCSX-df Team | Ryan Schultz, Wei Mingzhi, Gabriele Gorla, Blade_Arma |
| GPU | Dr.Hell |
| Fuente de letra | Snes9x Team |
| zlib | Jean-loup Gailly, Mark Adler |

## Licencia

PCSX4ALL es software libre bajo la GNU GPL, versión 2 o posterior (ver
`LICENSE`). Cada archivo conserva el aviso de copyright de sus autores.

Excepciones: `zlib` tiene su propia licencia y `font.h` viene de Snes9x, cuya
licencia solo permite uso **no comercial**.

## Aviso legal

Este repositorio no incluye juegos ni BIOS. Usa solo copias de juegos y BIOS
que te pertenezcan. PlayStation es una marca de Sony Interactive Entertainment;
este proyecto no está afiliado ni respaldado por Sony.

![Captura de pcsx4all](screen.jpeg)

## Descarga (Android)
- **APK:** [pcsx4all.apk (v2.2-android)](https://github.com/Retropanda88/Pcsx4all-v2.2/releases/latest)
- **Etiqueta:** `v2.2-android`
