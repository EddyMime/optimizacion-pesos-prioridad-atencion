@echo off
REM =============================================================
REM Tablas del articulo: calcula a partir de los CSV de resultados los valores
REM que se reportan en el articulo (promedios, comparacion con C.U.R., Wilcoxon)
REM Realizado por: Edwin Baruch Zamora Carmona
REM Instituto de Investigaciones en Inteligencia Artificial,
REM Universidad Veracruzana, Xalapa, Veracruz 91097, Mexico.
REM 15/12/2026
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

cd /d "%~dp0Tablas"
echo Compilando...
gcc -std=c11 -O2 -o Tablas.exe Tablas_Articulo_Zamora.c -lm
if errorlevel 1 ( pause & exit /b 1 )
Tablas.exe
echo.
echo Listo. Revisa Tablas\tablas_articulo.txt y Tablas\tablas_articulo.tex
pause
