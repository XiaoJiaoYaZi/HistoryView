param(
    [string]$BuildDir = 'build-qt6',
    [string]$InstallPrefix = 'build-qt6\history-install',
    [string]$QtBin = $(if ($env:QTDIR) { Join-Path $env:QTDIR 'bin' } else { 'D:\Qt\6.11.1\mingw_64\bin' })
)

$ErrorActionPreference = 'Stop'
$oldPath = $env:PATH
Push-Location (Join-Path $PSScriptRoot '..')
try {
    $mingw = if ($env:MINGW_BIN) { $env:MINGW_BIN } else { Join-Path $QtBin '..\..\..\Tools\mingw1310_64\bin' }
    $env:PATH = "$QtBin;$mingw;$oldPath"
    cmake --install $BuildDir --config Release --prefix $InstallPrefix
    if ($LASTEXITCODE -ne 0) { throw "Installation failed with exit code $LASTEXITCODE" }
    $exe = Join-Path $InstallPrefix 'bin\mapnative-history.exe'
    & (Join-Path $QtBin 'windeployqt.exe') --release --qmldir 'src\qml' --no-translations $exe
    if ($LASTEXITCODE -ne 0) { throw "windeployqt failed with exit code $LASTEXITCODE" }
    Write-Host "Packaged: $exe"
    Write-Host 'Runs the repository atlas by default. Use --history-data for another atlas.'
} finally {
    $env:PATH = $oldPath
    Pop-Location
}
