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

- Home panel on ST7789 with date/time, active profile, battery/USB state and HID transport.
- Encoder volume control from the home panel using HID Consumer Control reports.
- Tool menu with calculator and Bluetooth connection screen.
- Matrix keypad 5x4 with USB HID keyboard reports and key repeat.
- GIF frame assets can still be packaged into SPIFFS, but GIF playback is currently on standby.

## Build

Use ESP-IDF tools to configure, build, flash and monitor.

## Project notes

- GIF frame assets:
    - `gif_frames/frame_XXXX.bin`
    - The build packages up to 32 frames into the `storage` SPIFFS partition.
- Architecture docs:
    - `docs/IA/ARQUITECTURA.md`
    - `docs/IA/DECISION_LOG.md`
