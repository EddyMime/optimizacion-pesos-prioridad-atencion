@echo off
REM =============================================================
REM Paso 0: instalar el compilador de C (GCC, WinLibs) con winget
REM Realizado por: Edwin Baruch Zamora Carmona
REM Instituto de Investigaciones en Inteligencia Artificial,
REM Universidad Veracruzana, Xalapa, Veracruz 91097, Mexico.
REM 14/12/2026
REM =============================================================

echo Se instalara GCC (WinLibs, paquete BrechtSanders.WinLibs.POSIX.UCRT, unos 250 MB) con winget.
echo Si winget pregunta si aceptas los terminos, escribe Y y presiona Enter.
echo.
winget install -e --id BrechtSanders.WinLibs.POSIX.UCRT --source winget
echo.
echo Si termino sin errores, ya puedes correr 1_correr_experimento1.bat
pause
