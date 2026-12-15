@echo off
REM =============================================================
REM Experimento 1: compilar y correr los 4 algoritmos (N=10, M=1)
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

cd /d "%~dp0Experimento 1"
if not exist resultados mkdir resultados
if not exist "datos\E1_escenarios_semillas_1-1000.csv" (
  if not exist datos mkdir datos
  echo Copiando las bases de datos desde la carpeta "E1 C"...
  copy "..\E1 C\E1_escenarios_semillas_*.csv" datos\ >nul
)
echo Compilando...
gcc -std=c11 -O2 -o Experimento1.exe Experimento1_Pesos_Prioridad_Zamora.c -lm
if errorlevel 1 ( pause & exit /b 1 )
powershell -NoProfile -Command ".\Experimento1.exe 1 1 1 | Tee-Object -FilePath resultados\E1_salida.txt"

echo.
echo Listo. Revisa la carpeta resultados.
pause
