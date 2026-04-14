# Documentacion del Proyecto

Este directorio centraliza decisiones de arquitectura, guias de trabajo y notas operativas.

## Estructura

- `docs/IA/AGENT.md`: directivas base para trabajar con asistentes de IA.
- `docs/IA/ARQUITECTURA.md`: arquitectura MVP vigente.
- `docs/IA/DECISION_LOG.md`: historial de decisiones tecnicas.

## Alcance actual

- Firmware base en ESP-IDF.
- UI grafica en ST7789 bajo patron MVP.
- Reproduccion de GIF por frames RGB565 desde SPIFFS.
- BLE HID inicial (tipo mouse) con pairing desde menu y scroll por encoder.
- Matriz de teclado 5x4 con debounce por software y callback de eventos.

## Layout de codigo vigente

- `src/drivers/`: acceso a hardware y servicios low-level.
- `src/model/`: estado y logica de dominio.
- `src/view/`: render de pantallas y estado visual.
- `src/presenter/`: coordinacion entre modelo y vista.
- `include/`: API publica de modulos.
- `config/config.h`: pines y parametros globales.
- `main/main.cpp`, `main/tasks.cpp`: arranque del firmware.

## Tabla de conexiones

### Display ST7789

| Pin ST7789 | Pin ESP32-S3 | Notas |
|---|---|---|
| `VCC` | `3V3` | Alimentacion del display |
| `GND` | `GND` | Tierra comun |
| `SCL` / `CLK` | `GPIO12` | SPI clock |
| `SDA` / `MOSI` | `GPIO11` | SPI MOSI |
| `DC` | `GPIO10` | Data/Command |
| `RST` | `GPIO20` | Reset de display (reasignado desde GPIO9) |
| `BL` | `GPIO13` | Backlight |
| `CS` | `GND` o CS dedicado | En firmware actual no se usa CS por hardware (`spics_io_num = -1`) |

### Encoder rotativo (AB + boton)

| Pin encoder | Pin ESP32-S3 | Notas |
|---|---|---|
| `+` | `3V3` | Alimentacion del encoder |
| `GND` | `GND` | Tierra comun |
| `CLK` | `GPIO14` | Canal A (`ENC_A`) - reasignado desde GPIO4 |
| `DT` | `GPIO15` | Canal B (`ENC_B`) - reasignado desde GPIO5 |
| `SW` | `GPIO16` | Pulsador (`ENC_SW`) - reasignado desde GPIO6 |

### Matriz de teclado 5x4

Escaneo por columna activa LOW con filas pull-up. Debounce por software (3 muestras estables).

**Filas (INPUT, pull-up)**

| Fila | Pin ESP32-S3 |
|---|---|
| ROW0 | `GPIO2` |
| ROW1 | `GPIO3` |
| ROW2 | `GPIO4` |
| ROW3 | `GPIO5` |
| ROW4 | `GPIO6` |

**Columnas (OUTPUT, activas LOW)**

| Columna | Pin ESP32-S3 |
|---|---|
| COL0 | `GPIO1` |
| COL1 | `GPIO7` |
| COL2 | `GPIO8` |
| COL3 | `GPIO9` |

**Keymap por defecto** (segun cableado real: GPIO7=col fisica 3, GPIO9=col fisica 1)

|       | COL0(GPIO1) | COL1(GPIO7) | COL2(GPIO8) | COL3(GPIO9) |
|-------|-------------|-------------|-------------|-------------|
| ROW0  | Esc/NumLock | -           | *           | /           |
| ROW1  | 7           | +           | 9           | 8           |
| ROW2  | 4           | +           | 6           | 5           |
| ROW3  | 1           | Enter       | 3           | 2           |
| ROW4  | 0           | Enter       | .           | 0           |

## Recursos del repositorio

- GIFs fuente: `assets/gifs/`
- Frames para SPIFFS: `assets/frames/`
- Herramienta de conversion GIF -> RGB565: `tools/gif2bin.py`
