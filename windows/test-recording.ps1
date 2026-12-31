param([Parameter(Mandatory)][string]$Zip)
$ErrorActionPreference = 'Stop'
$dir = New-Item -ItemType Directory (Join-Path $PSScriptRoot ("dist/movie-" + [guid]::NewGuid()))
Expand-Archive -LiteralPath $Zip -DestinationPath $dir
$watch = [Diagnostics.Stopwatch]::StartNew()
$app = Start-Process "$dir/UVCMonitor.exe" -WorkingDirectory $dir -ArgumentList '--movie-test' -PassThru -WindowStyle Hidden
$gpu = Get-Command nvidia-smi -ErrorAction SilentlyContinue
$busy = @()
while (!$app.WaitForExit(400)) {
    if ($watch.Elapsed.TotalSeconds -gt 90) { throw "timeout $dir" }
    if ($gpu) {
        $reading = & $gpu.Source --query-gpu=utilization.encoder --format=csv,noheader,nounits
        if ("$reading" -match '^\d+$') { $busy += [int]$reading }
    }
    $app.Refresh()
    if (!$app.HasExited) { $cpu = $app.TotalProcessorTime.TotalSeconds }
}
$log = Get-Content "$dir/movie-test.txt" -Encoding utf8
$log
if ($app.ExitCode) { throw "test exit $($app.ExitCode)" }
"CPU sample, machine normalized %: {0:F2}" -f (100*$cpu/[Environment]::ProcessorCount/$watch.Elapsed.TotalSeconds)
if ($busy.Count) { "GPU encoder peak %: " + ($busy | Measure-Object -Maximum).Maximum }
Add-Type -AssemblyName System.Drawing
$img=[Drawing.Bitmap]::FromFile("$dir/during.png")
try {
    if ($img.Width -ne 1920 -or $img.Height -ne 1080 -or $img.GetPixel(240,0).Name -ne 'ffffff00') { throw 'PNG during recording' }
} finally { $img.Dispose() }
if (!(Get-Command ffmpeg -ErrorAction SilentlyContinue) -or !(Get-Command ffprobe -ErrorAction SilentlyContinue)) {
    Write-Warning "App checks only. Install ffmpeg and ffprobe separately for decoder tests. $dir"
    return
}
foreach ($i in 0..5) {
    $line = $log | Where-Object { $_.StartsWith("case=$i ") }
    if ($i -eq 1 -and $line -match 'HEVC録画失敗') { Write-Warning 'HEVC unavailable'; continue }
    if ($line -notmatch 'UVC-[0-9-]+\.mp4') { throw "missing movie $i" }
    $file = Join-Path $dir $Matches[0]
    $info = ffprobe -v error -show_streams -of json $file | ConvertFrom-Json
    $v = $info.streams | Where-Object codec_type -eq 'video'
    $a = $info.streams | Where-Object codec_type -eq 'audio'
    $codec = if ($i -eq 1) {'hevc'} else {'h264'}
    if ($v.width -ne 1920 -or $v.height -ne 1080 -or $v.codec_name -ne $codec -or $v.r_frame_rate -ne '60/1') { throw "video format $i" }
    if ($i -in 0,1,3) {
        if ($a.codec_name -ne 'aac' -or $a.channels -ne 2 -or $a.sample_rate -ne 48000 -or [math]::Abs([int]$a.bit_rate-192000) -gt 5000) { throw "AAC format $i" }
        if ([math]::Abs([double]$v.duration-[double]$a.duration) -gt .05) { throw "A/V length $i" }
    } elseif ($a) { throw "unexpected audio $i" }
    if ($i -lt 4 -and [math]::Abs([double]$v.duration-@(4,4,1,3)[$i]) -gt .05) { throw "duration $i" }
    ffmpeg -nostdin -v error -xerror -i $file -f null -
    if ($LASTEXITCODE) { throw "decode failure $i" }
    "case=$i $codec frames=$($v.nb_frames) seconds=$($v.duration) audio=$($a.codec_name) bps=$($a.bit_rate)"
    if ($i -eq 3) {
        $flash = @(ffmpeg -v error -nostdin -i $file -vf 'blackdetect=d=0.1,metadata=print:file=-' -an -f null - | Where-Object {$_ -match 'lavfi.black_end='})
        $tone = @(ffmpeg -v error -nostdin -i $file -af 'silencedetect=n=-35dB:d=0.2,ametadata=print:file=-' -vn -f null - | Where-Object {$_ -match 'lavfi.silence_end='})
        if ($flash.Count -ne 3 -or $tone.Count -ne 3) { throw 'missing sync marks' }
        foreach ($j in 0..2) {
            $delta = 1000*([double]$tone[$j].Split('=')[1]-[double]$flash[$j].Split('=')[1])
            "A/V mark $j delta ms: {0:F3}" -f $delta
            if ([math]::Abs($delta) -gt 35) { throw 'sync' }
        }
    }
}
"PASS $dir"
