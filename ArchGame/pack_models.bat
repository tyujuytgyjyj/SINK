@echo off
setlocal
cd /d "%~dp0"
echo ============================================================
echo   ArchGame Phase 6 - Model Asset Pipeline (models.pak v3)
echo ============================================================
where python >nul 2>nul
if errorlevel 1 (
    echo [ERROR] Python 3 not found in PATH. Install Python 3 with numpy and pillow.
    pause
    exit /b 1
)

REM Auto-detect whether launched from zip root (next to archgame.exe) or inside ArchGame\
set "AG_DIR=."
set "OUT_PAK=data\models.pak"
set "MIRROR_PAK="
if exist "ArchGame\tools\assetpack\pack_models.py" (
    set "AG_DIR=ArchGame"
    set "OUT_PAK=data\models.pak"
    set "MIRROR_PAK=ArchGame\data\models.pak"
) else if exist "..\archgame.exe" (
    set "AG_DIR=."
    set "OUT_PAK=..\data\models.pak"
    set "MIRROR_PAK=data\models.pak"
)

echo Source GLBs : %AG_DIR%\assets_src\models
echo Output PAK  : %OUT_PAK%
python "%AG_DIR%\tools\assetpack\pack_models.py" --src "%AG_DIR%\assets_src\models" --manifest "%AG_DIR%\assets_src\models\manifest.json" --out "%OUT_PAK%" --report "%AG_DIR%\build_reports\assetpack_report.txt" --idmap "%AG_DIR%\build_reports\id_map.txt" --credits "%AG_DIR%\CREDITS.txt"
if errorlevel 1 (
    echo [ERROR] Asset packing failed. See message above.
    pause
    exit /b 1
)
if not "%MIRROR_PAK%"=="" (
    if not exist "%AG_DIR%\data" mkdir "%AG_DIR%\data"
    copy /Y "%OUT_PAK%" "%MIRROR_PAK%" >nul
)
echo.
echo Done! Cooked pak written to: %OUT_PAK%
echo Report saved to: %AG_DIR%\build_reports\assetpack_report.txt
pause
