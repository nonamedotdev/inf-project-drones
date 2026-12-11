$ErrorActionPreference = 'Stop'
$compilerCommand = Get-Command g++ -ErrorAction SilentlyContinue
$compiler = if ($compilerCommand) { $compilerCommand.Source } else {
    Join-Path $env:USERPROFILE '.platformio\packages\toolchain-gccmingw32\bin\g++.exe'
}
if (-not (Test-Path -LiteralPath $compiler)) {
    throw 'Kein MinGW-g++ gefunden. MinGW installieren oder g++ zum PATH hinzufügen.'
}
$previousPath = $env:PATH
$env:PATH = (Split-Path -Parent $compiler) + ';' + $previousPath
try {
    $flags = @('-std=c++11', '-O2', '-Wall', '-Wextra', '-Werror', '-static')
    & $compiler @flags (Join-Path $PSScriptRoot 'controller.cpp') '-lws2_32' '-ladvapi32' '-luser32' '-o' (Join-Path $PSScriptRoot 'controller.exe')
    if ($LASTEXITCODE -ne 0) { throw 'Controller-Build fehlgeschlagen.' }
    Write-Output 'controller.exe wurde gebaut.'
} finally {
    $env:PATH = $previousPath
}
