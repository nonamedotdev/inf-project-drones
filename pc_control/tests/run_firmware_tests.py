"""Hardwareunabhängige C++-Tests des Firmware-Protokolls übersetzen und auf dem Rechner ausführen."""

import argparse
import os
from pathlib import Path
import shutil
import subprocess


def main():
    """Kommandozeilenargumente lesen und den passenden Programmablauf starten."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--compiler", help="Path to a C++11-compatible g++ or clang++")
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[2]
    compiler = args.compiler or shutil.which("g++") or shutil.which("clang++")
    if not compiler and os.name == "nt":
        candidate = Path.home() / ".platformio/packages/toolchain-gccmingw32/bin/g++.exe"
        if candidate.is_file():
            compiler = str(candidate)
    if not compiler:
        parser.error("Kein nativer C++-Compiler gefunden; --compiler angeben.")
    env = os.environ.copy()
    env["PATH"] = str(Path(compiler).resolve().parent) + os.pathsep + env.get("PATH", "")
    output = root / ".pio" / ("pc_control_tests.exe" if os.name == "nt" else "pc_control_tests")
    output.parent.mkdir(exist_ok=True)
    command = [compiler, "-std=c++11", "-Wall", "-Wextra", "-Werror", "-Isrc/pc_comm",
               "pc_control/tests/test_firmware.cpp", "-o", str(output)]
    if os.name == "nt":
        command.insert(1, "-static")
    subprocess.run(command, cwd=root, env=env, check=True)
    subprocess.run([str(output)], cwd=root, env=env, check=True)


if __name__ == "__main__":
    main()
