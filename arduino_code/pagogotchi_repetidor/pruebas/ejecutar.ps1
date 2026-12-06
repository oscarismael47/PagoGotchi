# Compila y ejecuta las pruebas de reenvio.cpp con MSVC (Visual Studio 2022).
# Uso: powershell -File pruebas/ejecutar.ps1
$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$sketch = Split-Path -Parent $here
$out = Join-Path $env:TEMP 'pagogotchi_repetidor_pruebas'
New-Item -ItemType Directory -Force $out | Out-Null

$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$install = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $install) { throw 'No se encontro MSVC (Visual Studio con C++).' }
$vcvars = Join-Path $install 'VC\Auxiliary\Build\vcvars64.bat'

# La carpeta de pruebas va primero para que su Arduino.h sustituya al real.
$compile = "cl /nologo /std:c++17 /EHsc /W4 /D_CRT_SECURE_NO_WARNINGS /I`"$here`" /I`"$sketch`" " +
           "`"$sketch\reenvio.cpp`" `"$here\prueba_reenvio.cpp`" " +
           "/Fo`"$out\\`" /Fe`"$out\prueba_reenvio.exe`""
cmd /c "`"$vcvars`" >nul && $compile"
if ($LASTEXITCODE -ne 0) { throw 'La compilacion fallo.' }
& "$out\prueba_reenvio.exe"
exit $LASTEXITCODE
