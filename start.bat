@echo off
setlocal
cd /d "%~dp0"
set "PORT=8080"
set "CMD=%~1"
if "%CMD%"=="" set "CMD=dashboard"

if /I "%CMD%"=="dashboard" goto :dashboard
if /I "%CMD%"=="ui" goto :dashboard
if /I "%CMD%"=="build" (
  pio run
  exit /b %ERRORLEVEL%
)
if /I "%CMD%"=="flash" (
  pio run -t upload
  exit /b %ERRORLEVEL%
)
if /I "%CMD%"=="all" (
  pio run -t upload || exit /b %ERRORLEVEL%
  goto :dashboard
)
if /I "%CMD%"=="monitor" (
  pio device monitor -b 921600
  exit /b %ERRORLEVEL%
)

echo Usage: start.bat [dashboard^|all^|flash^|build^|monitor]
exit /b 1

:dashboard
echo GhostWave dashboard -^> http://localhost:%PORT% (Ctrl+C to stop)
start "" "http://localhost:%PORT%"
python -m http.server %PORT% --bind 127.0.0.1 --directory dashboard
