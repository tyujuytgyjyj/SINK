@echo off
title SINK - Local 12.5 cm Map Generator
echo ============================================================
echo   SINK 12.5 cm World / 6.25 cm Props & Furniture Generator
echo ============================================================
echo.
where python >nul 2>&1
if errorlevel 1 (
    echo [ERROR] Python is not installed or not in PATH!
    echo Please install Python 3.10+ and run: pip install numpy
    pause
    exit /b 1
)
python -c "import numpy" >nul 2>&1
if errorlevel 1 (
    echo Installing numpy...
    pip install numpy
)
echo.
echo [1/4] Generating Proving Ground (12.5 cm)...
python tools\mapgen\proving_ground.py --out maps\proving_ground
if errorlevel 1 goto :err

echo.
echo [2/4] Generating Desert Base (12.5 cm)...
python tools\mapgen\desert_base.py --out maps\desert_base
if errorlevel 1 goto :err

echo.
echo [3/4] Generating Oil Refinery (12.5 cm)...
python tools\mapgen\oil_refinery.py --out maps\oil_refinery
if errorlevel 1 goto :err

echo.
echo [4/4] Generating Coastal City 8 km (12.5 cm - full size)...
echo       (This uses all CPU cores and may take a few minutes!)
python tools\citygen\citygen.py --out maps\coastal_city
if errorlevel 1 goto :err

if exist world\world.manifest (
    echo.
    echo [INFO] Removing legacy 25 cm world\world.manifest so maps\coastal_city is used...
    del /q world\world.manifest
)

echo.
echo ============================================================
echo   ALL 4 MAPS GENERATED AT 12.5 cm VOXEL RESOLUTION!
echo   You can now launch archgame.exe!
echo ============================================================
pause
exit /b 0

:err
echo.
echo [ERROR] Map generation failed! Check the message above.
pause
exit /b 1
