"""Cut the Overrun reel from the 0.4.1 Windows release.

Every cut uses a native 60 Hz render and that run's stereo event mix.
The recorded seed, kit and exclusive endpoint are part of the edit.
Recheck the event ticks after a change to the simulation or pilot.
"""
import argparse
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

# Weapon, district, second kit, first tick, exclusive end, view height,
# show the normal interface, required ultimate release, difficulty and depth.
TAKES = [
    ("vesper", 24017, False, 5, 182, 10.75, False, None, "cataclysm", 1),
    ("vesper", 24017, False, 1200, 1520, 11.65, True, 1483, "cataclysm", 1),
    ("sable", 24018, True, 1050, 1255, 11, False, 1171, "cataclysm", 1),
    ("rook", 24021, True, 2207, 2390, 11.25, False, 2304, "cataclysm", 1),
    ("rook", 24022, False, 6633, 6840, 12.55, False, 6776, "onslaught", 1),
    ("sable", 24024, False, 5020, 5238, 12.35, True, None, "onslaught", 1),
    ("vesper", 24023, True, 6380, 6700, 12.15, False, 6678, "cataclysm", 1),
    ("rook", 24021, False, 62526, 62812, 12.55, True, 62744, "cataclysm", 8),
    ("sable", 24021, False, 58755, 59073, 12.55, False, 58920, "cataclysm", 8),
    ("sable", 24023, False, 6784, 7010, 12.55, True, 6869, "onslaught", 1),
]
TIERS = ('story', 'standard', 'onslaught', 'cataclysm')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--ffmpeg", default=shutil.which("ffmpeg"))
    args = parser.parse_args()
    dest = args.output.resolve()
    if dest.suffix.lower() != ".mp4" or dest.exists() or dest.with_suffix(".json").exists():
        raise SystemExit("Choose a new MP4 file.")
    if not args.game.is_file() or not args.ffmpeg:
        raise SystemExit("Supply the installed game and FFmpeg.")
    dest.parent.mkdir(parents=True, exist_ok=True)
    edit = dict(compatibility=0x0be4c55d, fps=60, frames=0, shots=[])
    with tempfile.TemporaryDirectory(prefix="Motherland-overrun-") as temp:
        streams, graph, pairs = [], [], []
        for i, (diver, seed, alt, start, stop, height, hud, ultimate, tier, depth) in enumerate(TAKES):
            clip = Path(temp) / f"take-{i}.mp4"
            subprocess.run([sys.executable, "-B", Path(__file__).with_name("reel.py"),
                            args.game.resolve(), clip, "--ffmpeg", args.ffmpeg, "--seed", str(seed),
                            "--diver", diver, "--first", str(start), "--end", str(stop),
                            "--difficulty", tier, "--districts", str(depth),
                            "--zoom", str(height), "--crf", "13", "--preset", "veryfast",
                            *([] if hud else ["--clean"]), *(["--alternate"] if alt else [])], check=True)
            data = json.loads(clip.with_suffix(".json").read_text(encoding="utf8"))
            events = [line.split() for line in clip.with_suffix(".events").read_text().splitlines()]
            count = stop - start
            if (data["runSeed"] != seed or data["errors"] or data["drawn"] != count
                    or data["depth"] != depth or data["difficulty"] != TIERS.index(tier)
                    or data["diver"].lower() != diver or data["alternate"] != alt
                    or data["compatibility"] != edit["compatibility"]
                    or ultimate and not any(int(e[0]) == ultimate and int(e[3]) == 21 for e in events)):
                raise SystemExit(f"Gameplay or event timing changed in take {i}. Review the edit.")
            edit["shots"].append(dict(frame=edit["frames"], diver=diver, alternate=alt, seed=seed,
                                      first=start, end=stop, zoom=height, hud=hud, ultimate=ultimate,
                                      difficulty=tier, depth=depth, district=data["seed"],
                                      peakLiving=data["peakLiving"], kills=data["kills"]))
            edit["frames"] += count
            streams.extend(["-threads", "2", "-i", clip])
            graph.append(f"[{i}:v]trim=end_frame={count},setpts=PTS-STARTPTS,setsar=1[v{i}]")
            fade = .43 if i == len(TAKES)-1 else .025
            graph.append(f"[{i}:a]atrim=end_sample={count*800},asetpts=PTS-STARTPTS,"
                         f"afade=in:d=0.012,afade=out:st={count/60-fade:.6f}:d={fade}[a{i}]")
            pairs.extend([f"[v{i}]", f"[a{i}]"])
        if data["phase"] != 3 or data["tick"] != 6969 or data["kills"] != 363:
            raise SystemExit("Glass Widow ending moved. Review before release.")
        graph.append("".join(pairs)+f"concat=n={len(TAKES)}:v=1:a=1[vid][audio]")
        graph.append(f"[vid]fade=out:s={edit['frames']-18}:n=18[video]")
        subprocess.run([args.ffmpeg, "-nostdin", "-hide_banner", "-loglevel", "error", "-n", *streams,
                        "-filter_complex_threads", "2", "-filter_complex", ";".join(graph),
                        "-map", "[video]", "-map", "[audio]", "-c:v", "libx264", "-preset", "fast",
                        "-crf", "16", "-threads", "6", "-r", "60", "-pix_fmt", "yuv420p",
                        "-colorspace", "bt709", "-color_primaries", "bt709", "-color_trc", "bt709",
                        "-c:a", "aac", "-b:a", "224k", "-movflags", "+faststart",
                        "-metadata", "title=Motherland / Overrun", dest], check=True, cwd=temp)
    dest.with_suffix(".json").write_text(json.dumps(edit, indent=2)+"\n", encoding="utf8")
    print(dest, edit["frames"], "frames")


if __name__ == "__main__":
    main()
