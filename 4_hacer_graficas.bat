@echo off
REM =============================================================
REM Graficas: dibuja las graficas de los Experimentos 1 y 2 a partir de los CSV
REM Realizado por: Edwin Baruch Zamora Carmona
REM Instituto de Investigaciones en Inteligencia Artificial,
REM Universidad Veracruzana, Xalapa, Veracruz 91097, Mexico.
REM 14/12/2026
REM =============================================================

REM Buscar gcc (si se acaba de instalar con winget puede no estar en el PATH todavia)
where gcc >nul 2>nul
if errorlevel 1 for /d %%D in ("%LOCALAPPDATA%\Microsoft\WinGet\Packages\BrechtSanders.WinLibs*") do set "PATH=%%D\mingw64\bin;%PATH%"
where gcc >nul 2>nul
if errorlevel 1 (
  echo No encuentro gcc. Corre primero 0_instalar_compilador.bat
  pause
  exit /b 1
)

cd /d "%~dp0Graficas"
echo Compilando...
gcc -std=c11 -O2 -o Graficas.exe Graficas_Experimentos_Zamora.c -lm
if errorlevel 1 ( pause & exit /b 1 )
Graficas.exe
echo.
echo Convirtiendo a PNG con Microsoft Edge...
powershell -NoProfile -ExecutionPolicy Bypass -File convertir_png.ps1
echo.
echo Listo. Las graficas estan en "Experimento 1\graficas" y "Experimento 2\graficas" (SVG y PNG).
pause
