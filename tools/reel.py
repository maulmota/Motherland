"""Record one repeatable Motherland solo run from the installed game.

Uses a hidden desktop graphics context, the game's own event mix and an
external FFmpeg with libx264. No screen capture, service or microphone.
"""
import argparse
import json
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import wave


def check(ok, reason):
    if not ok:
        raise SystemExit(reason)


def run():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("game", type=Path)
    p.add_argument("output", type=Path)
    p.add_argument("--ffmpeg", default=shutil.which("ffmpeg"))
    p.add_argument("--seed", type=int, default=24017)
    p.add_argument("--diver", choices=("vesper","rook","sable"), default="vesper")
    p.add_argument("--difficulty", choices=("story","standard","onslaught","cataclysm"))
    p.add_argument("--districts", type=int, default=1)
    p.add_argument("--alternate", action="store_true", help="Record the second kit without changing a career")
    p.add_argument("--redline", type=int, choices=range(1, 4), help="Take this high-risk card on the first offer")
    p.add_argument("--width", type=int, default=1920)
    p.add_argument("--height", type=int, default=1080)
    p.add_argument("--first", type=int, default=0)
    p.add_argument("--end", type=int, default=4100, help="Exclusive final tick")
    p.add_argument("--clean", action="store_true", help="Hide the HUD")
    p.add_argument("--silent", action="store_true")
    p.add_argument("--low", action="store_true")
    p.add_argument("--zoom", type=float)
    p.add_argument("--crf", type=int, default=16)
    p.add_argument("--preset", default="veryfast")
    p.add_argument("--shot", type=int, action="append", default=[])
    args = p.parse_args()
    ffmpeg = args.ffmpeg
    output, game = args.output.resolve(), args.game.resolve()
    check(ffmpeg and game.is_file(), "Supply FFmpeg and the installed game's executable.")
    check(1 <= args.districts <= 1000, "Select 1 to 1000 districts.")
    check(args.end > args.first >= 0, "Select a nonempty tick range.")
    check(output.suffix.lower() == ".mp4" and not output.exists(), "Select a new MP4 file.")
    folder = output.parent
    folder.mkdir(parents=True, exist_ok=True)
    report = output.with_suffix(".json")
    check(not report.exists(), "Select a new run name.")
    log = output.with_suffix(".log")
    base = [str(game), "--hidden", "--fixed", "--width", str(args.width), "--height", str(args.height)]
    mux = [str(ffmpeg), "-nostdin", "-loglevel", "error", "-hide_banner", "-n"]
    with tempfile.TemporaryDirectory(prefix="Motherland-record-") as d:
        tmp = Path(d)
        # A Retina framebuffer can have a different size from the logical window.
        probe = tmp / "check.log"
        subprocess.run([game, "--selftest", *base[1:], "--log", probe], check=True)
        match = re.search(r"readback (\d+)x(\d+)", probe.read_text(encoding="utf8", errors="replace"))
        check(match, "GPU did not report a valid readback.")
        width, height = map(int, match.groups())
        check(width % 2 == 0 and height % 2 == 0, "Use an even framebuffer size for YUV420.")
        print(f"Recording {width}x{height} at 60 fps, ticks {args.first} through {args.end-1}", flush=True)
        video, audio = tmp / "scene.mp4", tmp / "game.wav"
        cmd = [*base, "--demo", "--diver", args.diver, "--seed", str(args.seed), "--from", str(args.first), "--frames", str(args.end),
               "--raw", "-", "--benchmark", "--log", log, "--report", report,
               "--events", output.with_suffix(".events"), "--out", folder]
        if args.difficulty:
            cmd.extend(["--difficulty", args.difficulty])
        if args.districts > 1:
            cmd.extend(["--districts", str(args.districts)])
        if args.alternate:
            cmd.append("--alternate")
        if args.redline is not None:
            cmd.extend(["--redline", str(args.redline)])
        if not args.silent:
            cmd.extend(["--mix", audio])
        if args.clean:
            cmd.append("--clean")
        if args.low:
            cmd.append("--low")
        if args.zoom is not None:
            cmd.extend(["--zoom", str(args.zoom)])
        for tick in args.shot:
            cmd.extend(["--shot", str(tick)])
        # Feed native, upright RGBA straight to the encoder. Keep the disk
        # footprint modest even for a full 1080p or 4K run.
        # Bound decoder and filter pools when multiplayer clients share a machine.
        encoder = [*mux, "-filter_threads", "2", "-threads", "1", "-thread_queue_size", "2",
                   "-f", "rawvideo", "-pixel_format", "rgba", "-video_size", f"{width}x{height}",
                   "-framerate", "60", "-i", "pipe:0", "-an", "-vf", "scale=out_color_matrix=bt709",
                   "-colorspace", "bt709", "-color_primaries", "bt709", "-color_trc", "bt709",
                   "-x264-params", "colorprim=bt709:transfer=bt709:colormatrix=bt709",
                   "-pix_fmt", "yuv420p", "-vcodec", "libx264", "-threads", "6", "-preset", args.preset,
                   "-crf", str(args.crf), video]
        with subprocess.Popen(encoder, stdin=subprocess.PIPE) as enc:
            try:
                result = subprocess.run(cmd, stdout=enc.stdin)
            finally:
                enc.stdin.close()
            check(enc.wait() == 0, "FFmpeg rejected the native stream.")
            check(result.returncode == 0, f"Game capture failed. See {log}")
        data = json.loads(report.read_text(encoding="utf8"))
        check(data["frames"] == args.end and data["diver"].lower() == args.diver and not data["errors"], f"Game validation failed. See {report}")
        options = []
        if not args.silent:
            with wave.open(str(audio), "rb") as wav:
                check(wav.getframerate() == 48000 and wav.getnchannels() == 2 and
                      wav.getnframes() == 800*args.end, "Unexpected in-game audio duration.")
            options = ["-ss", f"{args.first/60:.9f}", "-i", audio, "-map", "0:v", "-map", "1:a",
                       "-c:a", "aac", "-b:a", "224k"]
        theme = ("The Salt Divide", "Brineworks", "Glass Reach", "Iron Wake")[(args.seed-1) % 4]
        subprocess.run([*mux, "-i", video, *options, "-c:v", "copy",
                        "-metadata", f"title=Motherland / {args.diver.title()} / {theme} / {args.seed}", "-movflags", "+faststart",
                        output], check=True)
        print(f"{output}  {output.stat().st_size/1e6:.2f} MB  {data['kills']} kills  phase {data['phase']}")


if __name__ == "__main__":
    run()
