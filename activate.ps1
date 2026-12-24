# Dot-source this file from the repository root with: . .\activate.ps1
$IdfRoot = 'C:\Espressif\esp-idf-v5.5.2'
if ($env:IDF_PATH) { $IdfRoot = $env:IDF_PATH }
$Python313 = Join-Path $env:LOCALAPPDATA 'Programs\Python\Python313'
if (Test-Path "$Python313\python.exe") { $env:Path = "$Python313;$env:Path" }
$env:PYTHONUTF8 = '1'
$env:IDF_TARGET = 'esp32c3'
. (Join-Path $IdfRoot 'export.ps1')
