# Arquitectura Inicial (ESP32-S3 + ST7789 + HID)

## Objetivo funcional

Evolucionar este firmware hacia un teclado HID configurable desde un menu grafico en pantalla ST7789.

## Arquitectura propuesta (por capas)

1. Capa HAL/Drivers
- Responsable de inicializar y operar hardware.
- Archivos actuales: `main/st7789/st7789.c`, `main/st7789/inc/st7789.h`.
- Incluye: SPI bus, comandos ST7789, ventana de dibujo y envio de pixeles.

2. Capa de servicios de plataforma
- Responsable de almacenamiento y recursos visuales.
- Archivos actuales: logica en `main/main.c`.
- Incluye: montaje de SPIFFS, descubrimiento de `frame_XXXX.bin`, buffer DMA.

3. Capa UI
- Responsable de dibujar y actualizar pantallas.
- Archivos actuales: `main/ui_menu/ui_menu.c`, `main/ui_menu/inc/ui_menu.h`.
- Incluye: render de menu, pantalla de info y placeholders.

4. Capa de aplicacion (state machine)
- Responsable del flujo global y navegacion.
- Archivo actual: `main/main.c`.
- Estados actuales:
  - `APP_SCREEN_MENU`
  - `APP_SCREEN_PLAY_GIF`
  - `APP_SCREEN_HID_CONFIG`
  - `APP_SCREEN_BT_CONNECT`
  - `APP_SCREEN_SYSTEM_INFO`
  - `APP_SCREEN_ERROR`

5. Capa HID (proxima etapa)
- Responsable del teclado USB/BLE HID, layout, capas y macros.
- Implementacion inicial BLE HID en `main/hid_ble/hid_ble.c`, `main/hid_ble/inc/hid_ble.h`.
- Reporte activo: mouse HID (uso inicial de rueda/scroll).
- Al iniciar, BLE HID habilita pairing por defecto durante 60 segundos.
- Una tarea dedicada de estado BLE controla LED onboard:
  - Azul intermitente durante ventana de pairing.
  - Verde fijo 2 segundos al conectar.

## Convencion de headers

- Cada modulo del componente `main` tiene su propia carpeta.
- Cada modulo tiene su carpeta `inc/` para headers.
- Estructura aplicada:
  - `main/st7789/st7789.c` + `main/st7789/inc/st7789.h`
  - `main/ui_menu/ui_menu.c` + `main/ui_menu/inc/ui_menu.h`
  - `main/hid_ble/hid_ble.c` + `main/hid_ble/inc/hid_ble.h`
- El include path del componente se define en `main/CMakeLists.txt` con `INCLUDE_DIRS "." "hid_ble/inc" "st7789/inc" "ui_menu/inc"`.

## Flujo de datos principal

1. Boot -> init SPI/ST7789 -> init encoder AB + boton.
2. Boot -> mount SPIFFS -> abrir frames GIF.
3. Render inicial de menu en framebuffer RGB565.
4. Navegacion por encoder:
- Giro A/B: cambiar opcion.
- Pulsador SW: entrar/volver.
5. Opcion "REPRODUCIR GIF": stream de frames por DMA hacia ST7789.
6. Opcion "CONEXION BT":
- Estado real de BLE HID (conectado / no conectado).
- Control de advertising/pairing.
- Encoder envia eventos de scroll HID cuando hay conexion.
7. Al boot, el dispositivo entra en modo vinculacion BLE por 1 minuto.
8. SELECT durante GIF: volver a menu.

## Organizacion de carpetas

- `assets/gifs/`: GIFs fuente.
- `assets/frames/`: frames RGB565 para SPIFFS.
- `tools/gif2bin.py`: conversion GIF -> `frame_XXXX.bin`.
- `docs/`: documentacion de arquitectura y trabajo con IA.
- `docs/IA/DECISION_LOG.md`: registro de decisiones.

## Decisiones de diseno tomadas

- Mantener render UI custom (sin port completo de LVGL) para reducir complejidad inicial.
- Reutilizar pipeline SPI existente para rendimiento en reproduccion de frames.
- Separar la UI en un modulo propio (`ui_menu`) para facilitar escalado.
- Aislar BLE HID en un modulo dedicado (`hid_ble`) para no mezclar stack BT con la logica de menu.

## Roadmap sugerido

1. Crear modulo `hid/` con interfaz estable (`hid_service.h/.c`).
2. Agregar pantalla "Config HID" real (layout, layers, macros).
3. Persistencia en NVS de configuraciones.
4. Integrar matriz de teclas y eventos reales del teclado.
5. Telemetria minima (FPS, estado HID, memoria libre) en pantalla de sistema.
