@echo off
setlocal EnableExtensions DisableDelayedExpansion
title Crown Sprint Workshop - Build and Launch

set "CROWN_WORKSHOP_DIR=%~dp0"
set "CROWN_WORKSHOP_PROJECT=%CROWN_WORKSHOP_DIR%KaijiPachinko3D.uproject"
if not exist "%CROWN_WORKSHOP_PROJECT%" goto project_missing

if defined CROWN_UE_ROOT goto check_engine
for /f "usebackq delims=" %%I in (`powershell.exe -NoProfile -NonInteractive -Command "$p = Join-Path $env:ProgramData 'Epic\UnrealEngineLauncher\LauncherInstalled.dat'; if (Test-Path -LiteralPath $p) { (Get-Content -LiteralPath $p -Raw -Encoding UTF8 | ConvertFrom-Json).InstallationList | Where-Object AppName -eq 'UE_5.9' | Select-Object -First 1 -ExpandProperty InstallLocation }"`) do set "CROWN_UE_ROOT=%%I"
if defined CROWN_UE_ROOT goto check_engine
set "CROWN_UE_ROOT=%ProgramFiles%\Epic Games\UE_5.9"

:check_engine
if not exist "%CROWN_UE_ROOT%\Engine\Build\BatchFiles\Build.bat" goto ask_engine
if not exist "%CROWN_UE_ROOT%\Engine\Binaries\Win64\UnrealEditor.exe" goto ask_engine
goto build

:ask_engine
if "%~1"=="--build-only" goto engine_missing
echo UE 5.9 was not found at "%CROWN_UE_ROOT%".
set "CROWN_UE_ROOT="
set /p "CROWN_UE_ROOT=Enter the UE 5.9 installation folder: "
if not defined CROWN_UE_ROOT goto engine_missing
set "CROWN_UE_ROOT=%CROWN_UE_ROOT:"=%"
if not exist "%CROWN_UE_ROOT%\Engine\Build\BatchFiles\Build.bat" goto engine_missing
if not exist "%CROWN_UE_ROOT%\Engine\Binaries\Win64\UnrealEditor.exe" goto engine_missing

:build
echo Building Crown Sprint Workshop for UE 5.9...
call "%CROWN_UE_ROOT%\Engine\Build\BatchFiles\Build.bat" KaijiPachinko3DEditor Win64 Development "-Project=%CROWN_WORKSHOP_PROJECT%" -WaitMutex -NoHotReloadFromIDE -NoUBA -NoXGE -MaxParallelActions=6
if errorlevel 1 goto failed
if "%~1"=="--build-only" exit /b 0
start "" /D "%CROWN_WORKSHOP_DIR%." "%CROWN_UE_ROOT%\Engine\Binaries\Win64\UnrealEditor.exe" "%CROWN_WORKSHOP_PROJECT%"
if errorlevel 1 goto failed
exit /b 0

:project_missing
echo Project not found at "%CROWN_WORKSHOP_PROJECT%".
goto failed

:engine_missing
echo Set CROWN_UE_ROOT to the UE 5.9 installation folder and try again.
goto failed

:failed
if not "%~1"=="--build-only" pause
exit /b 1
