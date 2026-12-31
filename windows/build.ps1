param(
    [string]$Compiler = 'clang++.exe',
    [ValidateSet('x86_64','aarch64')][string]$Arch = 'x86_64',
    [switch]$WithProbe
)
$ErrorActionPreference = 'Stop'
$bin = Join-Path $PSScriptRoot "dist/$Arch"
New-Item -ItemType Directory -Force $bin | Out-Null
$tools = Split-Path (Get-Command $Compiler).Source
$windres = Join-Path $tools "$Arch-w64-mingw32-windres.exe"
& "$PSScriptRoot/icon.ps1" -Destination "$bin/UVCMonitor.ico"
Push-Location $bin
try {
    & $windres -I . -i "$PSScriptRoot/icon.rc" -O coff -o icon.obj
    if ($LASTEXITCODE) { throw 'Icon resource build failed' }
} finally { Pop-Location }
$common = @("--target=$Arch-w64-windows-gnu", '-std=c++17','-O3','-static','-s','-Wl,--no-insert-timestamp','-municode','-DUNICODE','-D_UNICODE',
    '-lmfplat','-lmf','-lmfreadwrite','-lmfuuid','-lole32','-luuid','-ld2d1','-lwindowscodecs','-lcomdlg32',
    '-lcomctl32','-lcfgmgr32','-lshell32','-lpropsys','-lgdi32')
& $Compiler "$PSScriptRoot/main.cpp" "$bin/icon.obj" -mwindows @common -o "$bin/UVCMonitor.exe"
if ($LASTEXITCODE) { throw 'UVCMonitor build failed' }
if ($WithProbe) {
    & $Compiler "$PSScriptRoot/probe.cpp" @common -o "$bin/Probe.exe"
    if ($LASTEXITCODE) { throw 'Probe build failed' }
}
Write-Output $bin
