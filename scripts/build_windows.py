#!/usr/bin/env python3
"""Compila kritafitgradient.dll sin recompilar Krita.

Toma de compile_commands.json del build de Krita (el mismo que usa krita-smart-select) las
banderas y rutas de include de un plugin de herramienta, compila solo los archivos de native/
con LLVM-MinGW y enlaza contra las DLL del Krita instalado.

    python scripts/build_windows.py            # DLL + copia al plugin de Python instalado
    python scripts/build_windows.py --test     # además compila y corre la prueba del núcleo
"""
from __future__ import annotations

import argparse
import json
import os
import re
import shutil
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
NATIVE = ROOT / "native"
OUT = ROOT / "build"
KRITA_BUILD = Path(os.environ.get("KRITA_BUILD", r"F:\krita-work\build-windows"))
KRITA_INSTALL = Path(os.environ.get("KRITA_INSTALL", r"F:\krita-work\krita\_install"))
LLVM_MINGW = Path(
    os.environ.get("LLVM_MINGW", r"F:\krita-work\llvm-mingw\llvm-mingw-20261020-ucrt-x86_64")
)
KRITA_BIN = Path(os.environ.get("KRITA_BIN", r"C:\Program Files\Krita (x64)\bin"))
PYKRITA = Path(os.environ["APPDATA"]) / "krita" / "pykrita" / "fit_gradient"
TEMPLATE_SOURCE = "plugins/tools/krita-smart-select/SmartSelectTool.cpp"

SOURCES = ["FitGradientCore.cpp", "FitGradientTool.cpp", "FitGradientPlugin.cpp"]
LIBS = [
    "kritaui", "kritaimage", "kritaflake", "kritawidgets", "kritawidgetutils", "kritaresources",
    "kritapigment", "kritacommand", "kritaglobal", "KF5CoreAddons", "KF5I18n", "KF5ConfigCore",
    "KF5ConfigGui", "KF5WidgetsAddons", "KF5Completion", "Qt5Widgets", "Qt5Gui", "Qt5Core",
]


def env() -> dict[str, str]:
    e = os.environ.copy()
    e["PATH"] = os.pathsep.join(
        [str(LLVM_MINGW / "bin"), str(KRITA_INSTALL / "bin"), e.get("PATH", "")]
    )
    return e


def run(cmd: list[str] | str, **kw) -> None:
    subprocess.run(cmd, env=env(), check=True, **kw)


def template_flags() -> str:
    """Banderas de compilación de un plugin de herramienta, sin sus rutas propias ni -o/-c."""
    db = json.loads((KRITA_BUILD / "compile_commands.json").read_text(encoding="utf-8"))
    for entry in db:
        if entry["file"].replace("\\", "/").endswith(TEMPLATE_SOURCE):
            cmd = entry["command"]
            break
    else:
        raise SystemExit(f"No encontré {TEMPLATE_SOURCE} en compile_commands.json de {KRITA_BUILD}")
    cmd = re.sub(r"\s-o\s+\S+\s+-c\s+\S+\s*$", "", cmd)
    cmd = re.sub(r"\s-I\S*krita-smart-select\S*", "", cmd)
    cmd = cmd.replace(" -Dkritasmartselect_EXPORTS", "")
    return cmd + f' -I"{NATIVE.as_posix()}" -I"{OUT.as_posix()}"'


def compile_one(flags: str, src: Path) -> Path:
    obj = OUT / (src.stem + ".obj")
    run(f'{flags} -o "{obj}" -c "{src}"', shell=True, cwd=str(KRITA_BUILD))
    print(f"  [OK] {src.name}", flush=True)
    return obj


def build_dll() -> Path:
    OUT.mkdir(exist_ok=True)
    flags = template_flags()

    print("[1/3] moc / rcc", flush=True)
    moc = OUT / "moc_FitGradientTool.cpp"
    run([str(KRITA_INSTALL / "bin" / "moc.exe"), f"-I{NATIVE.as_posix()}", "-o", str(moc),
         str(NATIVE / "FitGradientTool.h")])
    qrc = OUT / "qrc_fitgradient.cpp"
    run([str(KRITA_INSTALL / "bin" / "rcc.exe"), "--name", "fitgradient", "--output", str(qrc),
         str(NATIVE / "icons" / "fitgradient.qrc")])

    print("[2/3] compilando", flush=True)
    objs = [compile_one(flags, NATIVE / s) for s in SOURCES]
    objs += [compile_one(flags, moc), compile_one(flags, qrc)]

    print("[3/3] enlazando", flush=True)
    dll = OUT / "kritafitgradient.dll"
    run([str(LLVM_MINGW / "bin" / "clang++.exe"), "-shared", "-o", str(dll), *map(str, objs),
         f"-L{KRITA_BIN.as_posix()}", f"-L{(KRITA_INSTALL / 'lib').as_posix()}",
         *[f"-l{lib}" for lib in LIBS]])
    print(f"  [OK] {dll} ({dll.stat().st_size} bytes)", flush=True)
    return dll


def build_test() -> None:
    """Prueba del núcleo con solo Qt: genera build/core_preview.png."""
    inc = KRITA_INSTALL / "include"
    exe = OUT / "core_preview.exe"
    run([str(LLVM_MINGW / "bin" / "clang++.exe"), "-O2", "-std=gnu++20",
         f"-I{NATIVE}", f"-I{inc}", f"-I{inc / 'QtCore'}", f"-I{inc / 'QtGui'}",
         str(NATIVE / "FitGradientCore.cpp"), str(NATIVE / "tests" / "core_preview.cpp"),
         "-o", str(exe), f"-L{KRITA_BIN}", "-lQt5Core", "-lQt5Gui"])
    test_env = env()
    test_env["PATH"] = os.pathsep.join([str(KRITA_BIN), test_env["PATH"]])
    # sin ventanas: plataforma offscreen de las que trae Krita en bin\platforms
    test_env["QT_QPA_PLATFORM_PLUGIN_PATH"] = str(KRITA_BIN / "platforms")
    test_env["QT_QPA_PLATFORM"] = "offscreen"
    test_env["QT_QPA_FONTDIR"] = str(Path(os.environ.get("WINDIR", r"C:\Windows")) / "Fonts")
    subprocess.run([str(exe), str(OUT / "core_preview.png")], env=test_env, check=True)


def install(dll: Path) -> None:
    """Copia la DLL al plugin de Python instalado (Krita tiene que estar cerrado)."""
    if not PYKRITA.exists():
        print(f"  (no copio: no existe {PYKRITA})")
        return
    lib = PYKRITA / "lib"
    lib.mkdir(exist_ok=True)
    shutil.copy2(dll, lib / dll.name)
    print(f"  [OK] copiado a {lib}", flush=True)


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--test", action="store_true", help="compila y corre la prueba del núcleo")
    ap.add_argument("--no-install", action="store_true", help="no copiar al plugin instalado")
    args = ap.parse_args()
    if args.test:
        OUT.mkdir(exist_ok=True)
        build_test()
    dll = build_dll()
    if not args.no_install:
        install(dll)


if __name__ == "__main__":
    main()
