# Decision Log

Registro cronologico de decisiones tecnicas del proyecto.

## 2026-04-08 - Migracion a arquitectura MVP

- Se migro la organizacion del firmware a estructura MVP:
  - `src/drivers`
  - `src/model`
  - `src/view`
  - `src/presenter`
  - `include`
  - `config`
  - `main/main.cpp` + `main/tasks.cpp`
- Se movio la orquestacion principal a `src/presenter/numpad_presenter.cpp`.
- Se centralizaron pines y constantes globales en `config/config.h`.
- Se agregaron interfaces publicas por modulo en `include/`.

## 2026-04-08 - Limpieza de entrypoint legado

- Se elimino `main/main.c` (flujo monolitico legado).
- Se mantiene un unico entrypoint: `main/main.cpp` + `main/tasks.cpp`.

Motivo:
- Evitar confusion de dos `app_main` posibles.
- Mantener consistencia con la arquitectura MVP.

Motivo:
- Reducir acoplamiento.
- Facilitar escalado de pantallas y logica HID.
- Dejar base limpia para integrar matriz numerica y teclado HID completo.

## 2026-04-01 - Estructura base de repo

- Se movieron assets a rutas explicitas:
  - `assets/gifs/` para fuentes GIF.
  - `assets/frames/` para frames RGB565 usados en SPIFFS.
- Se movio la herramienta de conversion a `tools/gif2bin.py`.
- Se actualizo build para empaquetar SPIFFS desde `assets/frames`.

Motivo:
- Separar claramente codigo, herramientas y recursos para escalar el proyecto.

## 2026-04-01 - UI inicial sin LVGL full-port

- Se eligio una UI custom RGB565 en `main/ui_menu.c`.
- Se implemento una state machine simple en `main/main.c`.

Motivo:
- Reducir complejidad en la etapa inicial y mantener control fino del rendimiento.

## 2026-04-01 - Entrada por encoder AB + boton

- Se reemplazo la navegacion de botones sueltos por un encoder mecanico tipo AB + SW.
- Pines elegidos:
  - `ENC_A`: `GPIO32`
  - `ENC_B`: `GPIO33`
  - `ENC_SW`: `GPIO25`
- Se implemento decodificacion cuadratura con tabla Gray y acumulador por detent.

Motivo:
- Mejor UX de menu con un unico control fisico.
- Reutiliza pines ya usados en la etapa anterior, sin recableado extra.

## 2026-04-01 - Menu de conexion Bluetooth

- Se agrego opcion `CONEXION BT` al menu principal.
- Se agrego estado de app `APP_SCREEN_BT_CONNECT`.
- La pantalla muestra estado Bluetooth (placeholder) y control de pairing:
  - `SELECT` alterna `PAIRING ON/OFF`.
  - Giro del encoder vuelve al menu principal.

Motivo:
- Habilitar flujo UX para conexion Bluetooth antes de integrar la capa HID/BLE completa.

## 2026-03-31 - BLE HID real + scroll por encoder

- Se implemento modulo `main/hid_ble.c` / `main/hid_ble.h`.
- Se inicializa stack BLE (Bluedroid) y dispositivo HID BLE tipo mouse.
- Se agrega reporte HID con rueda (`Wheel`) para enviar scroll.
- En pantalla `CONEXION BT`:
  - `SELECT` alterna pairing cuando no hay conexion.
  - Encoder envia scroll HID cuando el host esta conectado.

Motivo:
- Pasar de placeholder de Bluetooth a una funcionalidad HID real, validable con el encoder.

## 2026-03-31 - Ajuste de decoder de encoder por saltos de estado

- Se redujo el polling de UI de `30 ms` a `4 ms` para no perder transiciones A/B.
- Se agrego recuperacion de saltos diagonales (`00<->11`) usando direccion previa para mitigar lecturas perdidas.
- Se mantuvieron logs de transicion para diagnostico fino.

Motivo:
- Resolver comportamiento erratico del encoder y warnings repetidos de transiciones invalidas.

## 2026-03-31 - Ajuste de tabla de particiones para BLE HID

- Se amplio la particion `factory` de `0xC0000` a `0x140000`.
- Se movio `storage` a `0x150000` y se ajusto su tamano a `0x2B0000`.

Motivo:
- El binario con Bluetooth HID quedaba al limite de la particion de app.
- Se deja margen para evolucion del firmware sin romper el build.

## Regla de mantenimiento

Cada cambio de arquitectura, pines, layout de carpetas o decisiones de performance debe agregar una nueva entrada en este archivo.

## 2026-04-14 - Implementacion de matriz de teclado 5x4

- Se implemento `src/drivers/matrix_driver.cpp` con escaneo por columna activa LOW.
- Se implemento `src/model/matrix_model.cpp` con keymap ASCII por defecto.
- Se expandieron `include/matrix_driver.h` e `include/matrix_model.h` con API completa.
- Se integro `matrix_driver_scan()` en el loop principal de `numpad_presenter.cpp`.

### Reasignacion de pines por conflictos con la matriz

La nueva matriz ocupa GPIO 2-6 (filas) y GPIO 1,7,8,9 (columnas).
Los siguientes pines fueron reasignados para eliminar conflictos:

| Componente     | Pin anterior | Pin nuevo | Motivo del conflicto           |
|----------------|-------------|-----------|-------------------------------|
| ST7789 RST     | GPIO 9      | GPIO 20   | GPIO 9 = COL3 de la matriz    |
| Encoder CLK(A) | GPIO 4      | GPIO 14   | GPIO 4 = ROW2 de la matriz    |
| Encoder DT(B)  | GPIO 5      | GPIO 15   | GPIO 5 = ROW3 de la matriz    |
| Encoder SW     | GPIO 6      | GPIO 16   | GPIO 6 = ROW4 de la matriz    |

Todos los cambios de pines se reflejan en `config/config.h` y en `docs/README.md`.

### Arquitectura del driver de matriz

- Filas: INPUT con pull-up interno (lectura LOW = tecla presionada).
- Columnas: OUTPUT, normalmente HIGH; se activan LOW una por una en cada ciclo.
- Debounce: contador de muestras consecutivas igual, umbral = 3 ciclos de scan.
- Callback: `matrix_key_cb_t` invocado por el driver al confirmar cambio de estado.
- `main.cpp` restaurado: se elimino el test temporal de GPIO y se reactivo `app_tasks_start()`.

## 2026-04-14 - Key repeat y render inicial de menu

### Key repeat (comportamiento de teclado estandar)

- Se agrego `key_repeat_state_t` en `src/presenter/numpad_presenter.cpp`.
- `on_matrix_key()` ahora, al presionar una tecla:
  1. Envia el HID key inmediatamente (igual que antes).
  2. Arma el estado de repeticion: delay inicial de 500 ms, luego tasa de ~30 Hz.
- En cada ciclo del loop principal, despues de `matrix_driver_scan()`, se verifica si el timer vencio y si la tecla fisicamente sigue presionada (via `matrix_driver_is_pressed()`).
- Al soltar la tecla el callback cancela el estado de repeticion.
- Constantes nuevas en `config/config.h`:
  - `CFG_KEY_REPEAT_DELAY_US` = 500000 us (500 ms)
  - `CFG_KEY_REPEAT_RATE_US`  = 33000 us (~30 Hz)

Motivo: comportamiento estandar de teclado fisico; sin esto las teclas no se repiten al mantenerlas pulsadas.

### Render inicial del display

- Se agrego un render explicito del menu (`display_view_render_menu` + `present_ui_frame`) en `numpad_presenter_task()` ANTES de entrar al bucle principal.
- Esto garantiza que el display muestre contenido en cuanto termina la inicializacion de hardware, sin depender del primer ciclo del loop.

Motivo: la pantalla permanecia negra en el arranque porque `communication_model_init()` puede tardar tiempo antes de que el loop corra la primera vez.
