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
| `RST` | `GPIO9` | Reset de display |
| `BL` | `GPIO13` | Backlight |
| `CS` | `GND` o CS dedicado | En firmware actual no se usa CS por hardware (`spics_io_num = -1`) |

### Encoder rotativo (AB + boton)

| Pin encoder | Pin ESP32-S3 | Notas |
|---|---|---|
| `+` | `3V3` | Alimentacion del encoder |
| `GND` | `GND` | Tierra comun |
| `CLK` | `GPIO4` | Canal A (`ENC_A`) |
| `DT` | `GPIO5` | Canal B (`ENC_B`) |
| `SW` | `GPIO6` | Pulsador (`ENC_SW`) |

## Recursos del repositorio

- GIFs fuente: `assets/gifs/`
- Frames para SPIFFS: `assets/frames/`
- Herramienta de conversion GIF -> RGB565: `tools/gif2bin.py`
