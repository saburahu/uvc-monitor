param([Parameter(Mandatory)][string]$Zip)
$ErrorActionPreference = 'Stop'
$testDir = New-Item -ItemType Directory (Join-Path $PSScriptRoot ("dist/test-" + [guid]::NewGuid()))
Expand-Archive -LiteralPath $Zip -DestinationPath $testDir
$app = Start-Process "$testDir/UVCMonitor.exe" -WorkingDirectory $testDir -ArgumentList '--self-test' -PassThru -WindowStyle Hidden
if (!$app.WaitForExit(15000)) { throw 'timeout' }
if ($app.ExitCode) { throw "test exit $($app.ExitCode)" }
Add-Type -AssemblyName System.Drawing
$path = Join-Path $testDir 'bars.png'
$img = [Drawing.Bitmap]::FromFile($path)
try {
    if ($img.Width -ne 1920 -or $img.Height -ne 1080 -or $img.PixelFormat.ToString() -ne 'Format24bppRgb') { throw 'wrong dimensions or depth' }
    $expected = 'ffffffff','ffffff00','ff00ffff','ff00ff00','ffff00ff','ffff0000','ff0000ff','ff000000'
    for ($i=0; $i -lt 8; $i++) {
        foreach ($y in 0,540,1079) {
            if ($img.GetPixel($i*240+120,$y).Name -ne $expected[$i]) { throw "color bar $i mismatch" }
        }
    }
    if (![Text.Encoding]::ASCII.GetString([IO.File]::ReadAllBytes($path)).Contains('sRGB')) { throw 'missing sRGB' }
} finally { $img.Dispose() }
Write-Output "PASS $testDir"
