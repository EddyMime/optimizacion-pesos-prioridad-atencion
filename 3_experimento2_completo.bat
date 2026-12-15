@echo off
REM =============================================================
REM Experimento 2: completo con K = 1000 escenarios (varias horas)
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

cd /d "%~dp0Experimento 2"
if not exist resultados mkdir resultados
echo Compilando...
gcc -std=c11 -O2 -fopenmp -o Experimento2.exe Experimento2_Fleet_DAgger_Zamora.c -lm
if errorlevel 1 ( pause & exit /b 1 )
powershell -NoProfile -Command ".\Experimento2.exe 1 1 1 1000 | Tee-Object -FilePath resultados\E2_salida_K1000.txt"

echo.
echo Listo. Revisa la carpeta resultados.
pause
