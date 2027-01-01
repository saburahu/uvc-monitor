param([Parameter(Mandatory)][string]$Directory)
$ErrorActionPreference='Stop'
$lines=Get-Content "$Directory/safety.txt","$Directory/minute.txt" -Encoding utf8
$results=foreach($line in $lines){
    $id,$written,$audio,$dropped,$hw,$trim,$discard,$result=$line -split "`t"
    if ($id -eq 'unavailable'){ Write-Warning 'HEVC unavailable'; continue }
    if ($id -in 'encoder','swap'){
        if ($result -notlike '録画失敗*'){throw $line}
        continue
    }
    if($result -notmatch 'UVC-[0-9-]+\.mp4'){throw $line}
    $file=Join-Path $Directory $Matches[0]
    $streams=(ffprobe -v error -count_frames -show_streams -of json $file | ConvertFrom-Json).streams
    $v=$streams|Where-Object codec_type -eq video
    $a=$streams|Where-Object codec_type -eq audio
    if(!$v -or $v.width -ne 1920 -or $v.height -ne 1080 -or [int]$v.nb_read_frames -ne [int]$written){throw "frame mismatch: $line"}
    ffmpeg -nostdin -v error -xerror -i $file -f null -
    if($LASTEXITCODE){throw "decode failed: $line"}
    if($id -in 'avc','hevc','ntsc','minute'){
        $length=if($id -eq 'minute'){60}else{3}
        if([int]$written -ne 60*$length -or [math]::Abs([double]$v.duration-$length) -gt .002 -or [int]$dropped -ne 0){throw "deadline: $line"}
        if($id -ne 'minute'){
            if(!$a -or $a.codec_name -ne 'aac' -or [math]::Abs([double]$a.duration-3) -gt .022){throw "audio: $line"}
            if([int]$trim -lt 1 -or [int]$discard -lt 1){throw "boundary: $line"}
        }
        if($result -notlike '保存完了・指定時間に到達*'){throw $line}
    }elseif($id -eq 'resume'){
        if([int]$written -ne 240 -or [int]$audio -ne 150 -or [int]$dropped -ne 0 -or
           !$a -or $a.codec_name -ne 'aac' -or [math]::Abs([double]$v.duration-4) -gt .002 -or
           [math]::Abs([double]$a.duration-4) -gt .022 -or $result -notlike '保存完了・通常停止*'){throw $line}
        # Reconstruct the playback timeline from AAC timestamps before checking the gap.
        $log=ffmpeg -nostdin -hide_banner -i $file -vn -af 'aresample=async=1,silencedetect=n=-45dB:d=0.2' -f null - 2>&1 | Out-String
        if($LASTEXITCODE -or $log -notmatch 'silence_start: ([0-9.]+)' -or
           [math]::Abs([double]$Matches[1]-.5) -gt .022 -or $log -notmatch 'silence_end: ([0-9.]+)' -or
           [math]::Abs([double]$Matches[1]-2) -gt .022 -or ([regex]::Matches($log,'silence_start:')).Count -ne 1){throw "audio recovery: $line"}
    }elseif($id -ne 'extend' -and $result -like '保存完了*'){throw $line}
    if ($id -eq "noAudio" -and (!$a.nb_read_frames -or $a.nb_read_frames -eq "N/A")) { $a=$null }
    if ($id -eq "noAudio" -and ($a -or $result -notlike "部分保存・音声入力停止・音声なし*")){throw $line}
    if ($id -eq "final" -and $result -notlike "*映像入力停止*MP4確定失敗*破損*"){throw $line}
    [pscustomobject]@{Case=$id;Codec=$v.codec_name;Frames=$v.nb_read_frames;Video=$v.duration;Audio=$a.duration;Dropped=$dropped;HW=$hw;LastPTS=(ffprobe -v error -select_streams v -show_entries packet=pts_time -of csv=p=0 $file | ForEach-Object {[double]$_} | Measure-Object -Maximum).Maximum}
}
$results | Format-Table | Out-String
foreach($r in $results){if($r.Case -in 'avc','hevc','ntsc' -and $r.LastPTS -ge 3){throw 'post-deadline video'}}
"PASS $Directory"
