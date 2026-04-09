# Numerin - ESP32-S3 HID keypad (MVP architecture)

Firmware for an ESP32-S3 numeric keypad with ST7789 display and BLE HID support.

## Current architecture

The project now follows an MVP structure for the graphical app:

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

Main runtime flow:
- `main/main.cpp`: entry point (`app_main`).
- `main/tasks.cpp`: app task bootstrap.
- `src/presenter/numpad_presenter.cpp`: screen flow coordinator.

## Features

- Graphical menu on ST7789.
- GIF playback from RGB565 frame files in SPIFFS.
- BLE HID mouse scroll using rotary encoder.
- Placeholder screens for HID config and system info.

## Build

Use ESP-IDF tools to configure, build, flash and monitor.

## Project notes

- Source assets:
    - `assets/gifs/`
    - `assets/frames/`
- GIF converter:
    - `tools/gif2bin.py`
- Architecture docs:
    - `docs/IA/ARQUITECTURA.md`
    - `docs/IA/DECISION_LOG.md`
