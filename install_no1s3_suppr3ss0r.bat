@echo off
setlocal EnableExtensions

set "SRC=%~dp0build\No1s3Suppr3ss0r_artefacts\RelWithDebInfo\VST3\Noise Suppressor Theory.vst3"
set "DST_ROOT=C:\Program Files\Common Files\VST3"
set "DST=%DST_ROOT%\Noise Suppressor Theory.vst3"
set "OLD_DST=%DST_ROOT%\No1s3 Suppr3ss0r.vst3"

if not exist "%SRC%" (
    echo [ERROR] Source plugin folder not found:
    echo         %SRC%
    echo Build the project first, then run again.
    exit /b 1
)

net session >nul 2>&1
if not "%errorlevel%"=="0" (
    echo Requesting Administrator permission...
    powershell -NoProfile -ExecutionPolicy Bypass -Command "Start-Process -FilePath '%~f0' -Verb RunAs"
    exit /b
)

if exist "%DST%" (
    rmdir /s /q "%DST%"
)
if exist "%OLD_DST%" (
    rmdir /s /q "%OLD_DST%"
)

robocopy "%SRC%" "%DST%" /E /R:2 /W:1 /NFL /NDL /NJH /NJS /NP >nul
set "RC=%errorlevel%"
if %RC% GEQ 8 (
    echo [ERROR] Copy failed. Robocopy exit code: %RC%
    exit /b %RC%
)

echo [OK] Installed:
echo      %DST%
exit /b 0
