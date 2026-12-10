# StampFly

## Framework

Platformio

## Base on project

[M5Fly-kanazawa/StampFly2024June (github.com)](https://github.com/M5Fly-kanazawa/StampFly2024June)

## Product introduction

[M5Stampfly](https://docs.m5stack.com/en/app/Stamp%20Fly)

## Third-party libraries

fastled/FastLED

tinyu-zhao/INA3221

mathertel/OneButton @ ^2.5.0

## PC-Tastatursteuerung

Die zusätzliche PlatformIO-Umgebung `pc-control` empfängt lesbare Textbefehle
über WLAN/UDP und nutzt die vorhandene Flugregelung. Die Umgebung
`esp32-s3-devkitc-1` bleibt die Joystick-Variante.

[Anleitung, Tastenbelegung und Protokoll](docs/pc_control/README.md)
