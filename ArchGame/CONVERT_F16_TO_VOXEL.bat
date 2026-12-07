@echo off
title SINK - Convert F-16CM GLB to Multi-Res Voxel SMESH
echo ============================================================
echo   SINK Multi-Resolution Voxel Converter (12.5 / 6.25 / 3.125 cm)
echo ============================================================
echo.
if "%~1"=="" (
    echo Drag and drop your F-16CM .glb file directly onto this .bat file!
    echo Or run: CONVERT_F16_TO_VOXEL.bat "path\to\f16.glb"
    pause
    exit /b 1
)
echo Input model: %~1
echo Output file: data\aircraft\f16c.smesh
echo.
python "%~dp0tools\voxelize_to_smesh.py" "%~1" "%~dp0data\aircraft\f16c.smesh" --preset f16
if errorlevel 1 (
    echo.
    echo If Python packages are missing, run:
    echo     pip install numpy pillow
    pause
    exit /b 1
)
echo.
echo SUCCESS! Launch archgame.exe to fly and crash your voxel F-16CM!
echo (If the plane faces backward in-game, edit this .bat and add --flip-z at the end of the python line.)
pause
