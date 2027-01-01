"""Verify --gaps output via FFmpeg and ffprobe, with no device access."""
from array import array
import json
from pathlib import Path
import subprocess
import sys

root = Path(sys.argv[1])
for codec in ("HEVC", "H.264"):
    for case in ("missing", "stop", "resume"):
        file = root / f"{codec}-{case}.mp4"
        status = file.with_suffix(".txt").read_text()
        frames = json.loads(subprocess.check_output([
            "ffprobe", "-v", "error", "-select_streams", "v", "-show_entries",
            "frame=pts_time", "-of", "json", file]))["frames"]
        print(file.name, len(frames), status, flush=True)
        assert len(frames) == 240 and "落ち" not in status
        assert all(abs(float(f["pts_time"]) - i / 60) < 0.0001 for i, f in enumerate(frames))
        if case == "resume":
            assert status.startswith("保存完了")
        else:
            assert status.startswith("部分保存") and "音声入力が停止" in status
        if case == "missing":
            assert "音声なし" in status
            assert not subprocess.check_output(["ffprobe", "-v", "error", "-select_streams",
                "a", "-show_entries", "stream=index", "-of", "csv", file])
            continue
        pcm = array("h", subprocess.check_output(["ffmpeg", "-v", "error", "-xerror",
            "-i", file, "-map", "0:a", "-af", "aresample=48000:async=1:first_pts=0",
            "-ac", "1", "-f", "s16le", "-"]))
        active = [i / 48000 for i in range(0, len(pcm), 48)
                  if max(map(abs, pcm[i:i+48])) > 1000]
        end = max(t for t in active if t < 1.25) + .001
        print("tone end", end, "last active", active[-1])
        assert abs(end - .5) <= .022 and active[0] <= .022
        def frequency(start):
            samples = pcm[start:start+12000]
            return 4 * sum(a < 0 <= b for a, b in zip(samples, samples[1:]))
        assert abs(frequency(4800) - 480) <= 8
        if case == "resume":
            restart = min(t for t in active if t >= 1.25)
            print("tone restart", restart)
            assert abs(restart - 2) <= .022 and abs(active[-1] - 4) <= .022
            assert abs(frequency(120000) - 900) <= 8
        else:
            assert active[-1] <= .522
