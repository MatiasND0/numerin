# Arquitectura MVP (ESP32-S3 + ST7789 + BLE HID)

## Objetivo

Organizar la aplicacion grafica con patron MVP para mejorar separacion de responsabilidades, testabilidad y escalado.

## Estructura de carpetas

```
/project_root
  /src
    /drivers
    /model
    /view
    /presenter
  /include
  /config
  /main
```

## Responsabilidad por capa

### Drivers (`src/drivers`)

- Acceso a hardware y stacks low-level.
- Modulos principales:
  - `st7789_driver.cpp`
  - `encoder_driver.cpp`
  - `bth_usb_driver.cpp`
  - `led_driver.cpp`
  - `matrix_driver.cpp` (stub inicial)

### Model (`src/model`)

- Estado y logica de dominio, sin render.
- Modulos principales:
  - `display_model.cpp`: estado de pantallas/menu.
  - `encoder_model.cpp`: decodificacion de encoder + debounce.
  - `communication_model.cpp`: estado BLE HID y acciones.
  - `led_model.cpp` y `matrix_model.cpp` (base inicial).

### View (`src/view`)

- Render de UI en framebuffer.
- Modulos principales:
  - `display_view.cpp`: menu, BT, info y placeholders.
  - `led_view.cpp`: vista minima de estado LED.

### Presenter (`src/presenter`)

- Orquesta modelos y vistas.
- Modulos principales:
  - `numpad_presenter.cpp`: flujo principal de app.
  - `communication_presenter.cpp`: coordinador reservado para expansion.

### Public API (`include`)

- Headers publicos de cada modulo.
- Unifica interfaces para desacoplar implementaciones.

### Config (`config/config.h`)

- Pines, tamanos de buffers y constantes globales.
- Punto unico para cambios de hardware.

### Boot (`main`)

- `main/main.cpp`: `app_main`.
- `main/tasks.cpp`: arranque de tareas de la app.

## Flujo runtime actual

1. `app_main` inicia tareas.
2. `numpad_presenter` inicializa display, encoder, matriz, comunicacion HID y callbacks de energia USB para backlight.
3. `display_model` define estado de pantalla.
4. `display_view` renderiza framebuffer.
5. Presenter envia framebuffer al ST7789 por `st7789_driver`.
6. En reposo, el encoder envia volumen HID; al pulsarlo abre el menu de herramientas.
7. En el menu, el encoder navega entre calculadora y Bluetooth.

## Estado funcional actual

- Panel principal de reposo con fecha/hora, perfil, bateria/USB y transporte HID.
- Encoder como volumen HID desde el panel principal.
- Menu de herramientas con calculadora y Bluetooth.
- Pantalla BT con accion de conectar/desconectar cuando el backend BLE esta disponible.
- GIF fuera del menu principal; los frames siguen empaquetables en SPIFFS para reactivarlo mas adelante.

## Notas de evolucion

- `src/drivers/hid_ble.c` mantiene la interfaz BLE HID, hoy como backend reemplazable.
- Siguiente paso recomendado: integrar BLE HID real sobre `esp_hidd` para que el menu Bluetooth conecte/desconecte sin stubs.
