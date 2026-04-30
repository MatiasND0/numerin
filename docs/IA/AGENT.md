# AGENT.md

Guia base para asistentes de IA que trabajen sobre este repositorio.

## 1) Objetivo del proyecto

Construir un teclado HID sobre ESP32-S3 con interfaz grafica en display ST7789.

Estado actual:
- Panel principal de reposo con fecha/hora, perfil activo, bateria/USB y transporte HID.
- Encoder como volumen HID desde reposo; pulsador abre el menu de herramientas.
- Menu con calculadora y pantalla Bluetooth.
- GIF en standby: los frames RGB332 se pueden empaquetar en SPIFFS, pero no estan en el menu actual.
- Matriz de teclado 5x4 implementada con debounce y callback de eventos.

## 2) Referencias clave del codigo

- Punto de entrada firmware: `main/main.cpp`
- Arranque de tareas: `main/tasks.cpp`
- Driver del display: `src/drivers/st7789_driver.cpp`
- Driver de matriz: `src/drivers/matrix_driver.cpp`
- UI/menu: `src/view/display_view.cpp`
- Coordinador principal: `src/presenter/numpad_presenter.cpp`
- Estado de UI: `src/model/display_model.cpp`
- Estado de matriz: `src/model/matrix_model.cpp`
- Build component: `main/CMakeLists.txt`
- Build proyecto + imagen SPIFFS: `CMakeLists.txt`
- Particiones flash: `partitions.csv`
- Frames fuente para SPIFFS: `gif_frames/`
- GIFs fuente: raiz del proyecto o carpeta temporal local.
- Preparador de frames para SPIFFS: `tools/prepare_spiffs_frames.cmake`
- Log de decisiones: `docs/IA/DECISION_LOG.md`

## 3) Directivas basicas de trabajo

1. Mantener cambios pequenos y verificables por build.
2. No editar `build/` ni `managed_components/` salvo pedido explicito.
3. Si se cambian rutas de assets, actualizar tambien `CMakeLists.txt` raiz.
4. Si se cambian pines o perifericos, reflejarlo en `config/config.h` y en docs.
5. Mantener texto/documentacion en ASCII simple para evitar problemas de encoding.
6. Respetar MVP: drivers -> model -> view -> presenter.

## 4) Flujo recomendado para tareas

1. Leer contexto de `main/main.cpp`, `src/presenter/numpad_presenter.cpp` y `docs/IA/ARQUITECTURA.md`.
2. Implementar el cambio en modulo correspondiente.
3. Ajustar CMake si se agregan archivos nuevos en `src/`, `include/` o `main/`.
4. Ejecutar build local para validar compilacion.
5. Actualizar documentacion cuando cambia comportamiento o estructura.
6. Registrar decisiones de arquitectura/pines en `docs/IA/DECISION_LOG.md`.

## 5) Convenciones de arquitectura (MVP)

- `src/drivers/*.cpp`: acceso a HW y stacks.
- `src/model/*.cpp`: estado y reglas de negocio.
- `src/view/*.cpp`: render y salida visual.
- `src/presenter/*.cpp`: coordinacion de flujos.
- `include/*.h`: contratos publicos entre capas.
- `config/config.h`: constantes y pines globales.
- SPIFFS: datos de animacion preconvertidos (`frame_XXXX.bin`) empaquetados desde `gif_frames/` y montados en `/gif_frames`.
- El flujo principal no debe montar/reproducir GIF mientras siga en standby.

## 6) Definicion de "Done" para cada cambio

- Compila sin errores.
- No rompe el empaquetado de frames GIF existente.
- Si hay cambios de UX/menu, se puede navegar y seleccionar opciones.
- Documentacion actualizada en `docs/`.
