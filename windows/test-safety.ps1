param([Parameter(Mandatory)][string]$Zip)
$ErrorActionPreference='Stop'
$dir=New-Item -Type Directory (Join-Path $PSScriptRoot ("dist/safety-"+[guid]::NewGuid()))
Expand-Archive -LiteralPath $Zip -DestinationPath $dir
Write-Output $dir.FullName
function Invoke-SyntheticTest([string]$Mode,[string]$Path){
    $app=Start-Process "$dir/UVCMonitor.exe" -WorkingDirectory $Path -ArgumentList $Mode -WindowStyle Hidden -PassThru
    if (!$app.WaitForExit(120000)){throw "timeout $Mode"}
    if ($app.ExitCode){throw "$Mode exit $($app.ExitCode) in $Path"}
}
$legacy=New-Item -Type Directory "$dir/legacy"
"[monitor]`r`nmovieFolder=$legacy`r`ndiskId=42" | Set-Content "$legacy/test.ini" -Encoding unicode
Invoke-SyntheticTest '--legacy-test' $legacy
Invoke-SyntheticTest '--safety-test' $dir
Get-Content "$dir/safety.txt"
Invoke-SyntheticTest '--restore-test' $dir
Invoke-SyntheticTest '--minute-test' $dir
Get-Content "$dir/minute.txt"
& "$PSScriptRoot/verify-safety.ps1" -Directory $dir
