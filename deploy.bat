@echo off
setlocal

set "GAME_DIR=C:\Program Files (x86)\Steam\steamapps\common\Trackmania Turbo"

if not exist "%GAME_DIR%" goto :no_dir

echo Deploying x86 OpenXR d3d11.dll to "%GAME_DIR%"
copy /Y "bin\d3d11.dll" "%GAME_DIR%\d3d11.dll"
if errorlevel 1 goto :copy_fail

if exist "%USERPROFILE%\Documents\TrackmaniaTurbo\vr_mod.log" del /f /q "%USERPROFILE%\Documents\TrackmaniaTurbo\vr_mod.log"

echo Trackmania Turbo VR deploy completed successfully!
exit /b 0

:no_dir
echo ERROR: Trackmania Turbo directory not found: "%GAME_DIR%"
exit /b 1

:copy_fail
echo ERROR: Failed to copy d3d11.dll to "%GAME_DIR%"
exit /b 1
