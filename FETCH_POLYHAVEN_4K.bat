@echo off
title SINK — Poly Haven 4K PBR Texture Installer (BC7)
echo ============================================================
echo   SINK Engine: Downloading & Building Poly Haven 4K BC7 Pak
echo   (Ultra = 4096x4096 BC7 for RTX 3070 Ti | Low/Med = Intel HD)
echo ============================================================
python tools\texturepack\fetch_polyhaven_4k.py --res 4k --out data\materials\textures.pak
if errorlevel 1 (
    echo [ERROR] Failed to build 4K textures.pak. Make sure Python 3, Pillow, and numpy are installed.
    pause
    exit /b 1
)
copy /y data\materials\textures.pak data\textures.pak >nul
echo.
echo [SUCCESS] Poly Haven 4K BC7 textures installed to data\materials\textures.pak!
pause
