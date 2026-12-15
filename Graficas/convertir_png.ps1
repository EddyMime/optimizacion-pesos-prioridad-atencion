# =============================================================
# Convierte las graficas SVG a PNG con Microsoft Edge (modo sin ventana)
# Realizado por: Edwin Baruch Zamora Carmona
# =============================================================
$edge = @("${env:ProgramFiles(x86)}\Microsoft\Edge\Application\msedge.exe",
          "$env:ProgramFiles\Microsoft\Edge\Application\msedge.exe") | Where-Object { Test-Path $_ } | Select-Object -First 1
if (-not $edge) { Write-Host "No encontre Microsoft Edge: las graficas quedan solo en SVG (se abren con cualquier navegador)."; exit 0 }
Get-ChildItem -Path "..\Experimento 1\graficas\*.svg", "..\Experimento 2\graficas\*.svg" -ErrorAction SilentlyContinue | ForEach-Object {
    $linea = Get-Content $_.FullName -TotalCount 1
    if ($linea -match 'width="(\d+)" height="(\d+)"') { $w = $matches[1]; $h = $matches[2] } else { $w = 1200; $h = 520 }
    $png = [IO.Path]::ChangeExtension($_.FullName, "png")
    $uri = ([Uri]$_.FullName).AbsoluteUri
    & $edge --headless --disable-gpu --hide-scrollbars --force-device-scale-factor=2 "--window-size=$w,$h" "--screenshot=$png" $uri 2>$null | Out-Null
    Start-Sleep -Milliseconds 500
    if (Test-Path $png) { Write-Host "  PNG: $png" } else { Write-Host "  No se pudo convertir $($_.Name)" }
}
