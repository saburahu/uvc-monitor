param([string]$Destination = "$PSScriptRoot/dist")
$ErrorActionPreference = 'Stop'
$Destination = (New-Item -ItemType Directory -Force $Destination).FullName
$name = 'UVC-Monitor-Windows-x64-RangePreview.zip'
$path = Join-Path $Destination $name
$paths = "$PSScriptRoot/dist/x86_64/UVCMonitor.exe","$PSScriptRoot/../LICENSE","$PSScriptRoot/README.md"
foreach ($source in $paths) { if (!(Test-Path -LiteralPath $source -PathType Leaf)) { throw "Missing $source" } }
$zip = [IO.Compression.ZipFile]::Open($path,[IO.Compression.ZipArchiveMode]::Create)
try {
    foreach ($source in $paths) {
        $entry = $zip.CreateEntry([IO.Path]::GetFileName($source))
        $entry.LastWriteTime = [DateTimeOffset]::new(2000,1,1,0,0,0,[TimeSpan]::Zero)
        $stream = $entry.Open()
        try {
            $data = if ($source.EndsWith('.exe')) { [IO.File]::ReadAllBytes($source) } else {
                [Text.Encoding]::UTF8.GetBytes([IO.File]::ReadAllText($source).Replace("`r`n","`n"))
            }
            $stream.Write([byte[]]$data,0,$data.Length)
        } finally { $stream.Dispose() }
    }
} finally { $zip.Dispose() }
$hash = (Get-FileHash $path -Algorithm SHA256).Hash.ToLowerInvariant()
"$hash  $name" | Set-Content (Join-Path $Destination 'SHA256SUMS-Windows-x64-RangePreview') -Encoding ascii
Write-Output $path
