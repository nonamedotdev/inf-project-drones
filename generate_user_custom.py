"""Zusätzliches PlatformIO-Buildziel zum Zusammenfügen der Firmware-Abbilder.

Dieses Skript läuft beim Bauen auf dem Rechner, nicht auf der Drohne.
Es verwendet die von PlatformIO bereitgestellte SCons-Umgebung env.
"""

# SCons stellt Import() bereit; es ist keine normale Python-Importanweisung.
Import("env")
import os

# Name und Zielpfad aus den custom_firmware_*-Einstellungen in platformio.ini lesen.
firmware_name = env.GetProjectOption("custom_firmware_name")
firmware_version = env.GetProjectOption('custom_firmware_version')
firmware_suffix = env.GetProjectOption('custom_firmware_suffix')
firmware_dir = env.GetProjectOption('custom_firmware_dir')

firmware_bin = '%s_%s%s' % (firmware_name, firmware_version, firmware_suffix)
firmware_path = os.path.join(firmware_dir, firmware_bin)

# Platzhalter mit Dollarzeichen werden erst später von der Build-Umgebung aufgelöst.
app_bin = os.path.join('$BUILD_DIR','${PROGNAME}%s' % firmware_suffix)

# Das zusätzliche Ziel 'firmware' kombiniert Boot-/Partitionsabbilder und Anwendung.
# Die vorhandenen Befehlsargumente bleiben erhalten; normales Build/Upload nutzt PlatformIO.
env.AddCustomTarget(
    name="firmware",
    dependencies=['buildfs'],
    actions=[
        '"$PYTHONEXE" "$UPLOADER" --chip esp32 merge_bin '
        '-o %s %s $ESP32_APP_OFFSET %s'
        % (firmware_path, ' '.join([
            addr + " " + name for addr, name in env['FLASH_EXTRA_IMAGES']
        ]), app_bin)
    ],
    title="Generate User Custom")
