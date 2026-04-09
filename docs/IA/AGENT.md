# AGENT.md

Guia base para asistentes de IA que trabajen sobre este repositorio.

## 1) Objetivo del proyecto

Construir un teclado HID sobre ESP32-S3 con interfaz grafica en display ST7789.

Estado actual:
- Menu grafico basico.
- Reproduccion de GIF (frames RGB565 desde SPIFFS).
- Pantallas placeholder para configuracion HID e informacion del sistema.

## 2) Referencias clave del codigo

- Punto de entrada firmware: `main/main.c`
- Driver del display: `main/st7789.c`, `main/st7789.h`
- UI/menu: `main/ui_menu.c`, `main/ui_menu.h`
- Build component: `main/CMakeLists.txt`
- Build proyecto + imagen SPIFFS: `CMakeLists.txt`
- Particiones flash: `partitions.csv`
- Frames en SPIFFS: `assets/frames/`
- GIFs fuente: `assets/gifs/`
- Script GIF -> RGB565: `tools/gif2bin.py`
- Log de decisiones: `docs/IA/DECISION_LOG.md`

## 3) Directivas basicas de trabajo

1. Mantener cambios pequenos y verificables por build.
2. No editar `build/` ni `managed_components/` salvo pedido explicito.
3. Si se cambian rutas de assets, actualizar tambien `CMakeLists.txt` raiz.
4. Si se cambian pines o perifericos, reflejarlo en `main/main.c` y en docs.
5. Mantener texto/documentacion en ASCII simple para evitar problemas de encoding.
6. Respetar la arquitectura por capas (HAL display, UI, app state machine, luego HID).

## 4) Flujo recomendado para tareas

1. Leer contexto de `main/main.c` y `docs/IA/ARQUITECTURA.md`.
2. Implementar el cambio en modulo correspondiente.
3. Ajustar CMake si se agregan archivos nuevos en `main/`.
4. Ejecutar build local para validar compilacion.
5. Actualizar documentacion cuando cambia comportamiento o estructura.
6. Registrar decisiones de arquitectura/pines en `docs/IA/DECISION_LOG.md`.

## 5) Convenciones de arquitectura (version inicial)

- `main/main.c`: orquestacion, estado de pantallas, inicializacion HW.
- `main/st7789.c`: comandos y primitives low-level del controlador LCD.
- `main/ui_menu.c`: render de UI basica sobre framebuffer RGB565.
- SPIFFS: datos de animacion preconvertidos (`frame_XXXX.bin`).

## 6) Definicion de "Done" para cada cambio

- Compila sin errores.
- No rompe reproduccion de GIF existente.
- Si hay cambios de UX/menu, se puede navegar y seleccionar opciones.
- Documentacion actualizada en `docs/`.
