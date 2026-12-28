# Your run history

Motherland can keep a private record of your own fights. Press **F8** or click **Run History** on the title or pause screen. The label shows the saved setting. Turn it on before you start if you want to see the whole trip. A fresh profile starts with history off.

![The Run History switch on the title screen](../design/visuals/064-history.png)

## Read the last five runs

From the source folder, run `python -I -B tools/run_history.py --recent 5`. The top section shows your newest matching runs, including unfinished attempts. Below that, the balance section uses all retained complete results for each build, compatibility code, party type, difficulty and depth.

To investigate the last fight, look for the sector where you fell, the lowest life you reached, hit and healing totals, time alive below 25% HP and the peak enemy count. Compare similar fights and weapon kits. A difficult boss reached with 8 HP may point to a problem in the preceding raid.

To inspect your own choices, compare how often a card was offered with how often you took it. A redraw counts as declining that hand. The reader separates repeat ranks from new cards. Timed-out automatic picks and offers the client could not see are omitted from preference counts.

## What the game keeps

- Each district gets one JSON file. Pushing deeper keeps a random local run ID across districts. The game updates the file around transitions, after about 30 seconds of active play and on exit. A crash can lose the last interval.
- Files include a UTC start time, seeds, build, difficulty, hero, kit, party size, your choices and ranks, Reactor effects, health changes, low-life time, attacks, powers, dashes, revives, objectives, kills, results and connection timing. Aggregate party kills and party size give context. Other players have no individual report on your PC.
- In Critical Mass, compare entry and exit gear, personal drop focus, time spent hunting, kills and peak pressure between sectors, sectors skipped by a boss call and the Threat rank of each fight. Older reports omit these fields.
- A guest uses confirmed host updates. Short events can be missed between updates. Health totals track visible changes and are not an exact damage log. The game does not store names, invite secrets, network addresses, raw controls, voice or video.
- There is no upload or automatic tuning. Automated playbacks and benchmarks do not write personal reports. Each friend can turn recording on for their own device.
- The game retains at most **256 district reports or 16 MiB**, whichever fills first. A fresh installation cannot reconstruct earlier play.

On Windows, the files live in `%LOCALAPPDATA%\Motherland\RunHistory`. On macOS, use `~/Library/Application Support/Motherland/RunHistory`. The separate switch lives in `run-history.cfg`. Turning history off stops new records and leaves existing ones. To erase them, close the game and remove only the reports in RunHistory. Your career and settings have separate files.

## Questions for the next balance pass

1. Where do runs end, and how healthy were you entering that fight? Check enemy density, time low on life, heals, downs and the party's composition before changing damage.
2. Do new cards get taken when offered? Compare first ranks to upgrades. A frequent pick can reflect emphasis in the draft or synergy with a popular kit. It does not by itself prove a card is too strong.
3. Can the same hero advance farther with bots than with friends? Compare matching tier, kit, district and depth, then check the seeds. Keep solo, one human with bots, human co-op and mixed parties separate.
4. Use the review flags as prompts for a replay. A fight needs 12 attempts and at least half defeats. A card needs 20 offers across at least 12 runs and a pick rate of at most 10% or at least 75%. Check several seeds before changing a rule.

## Read a narrower sample

The [read-only analyzer](../tools/run_history.py) uses Python 3.9 or newer and the standard library. From the project root, run any of the following.

```text
python -I -B tools/run_history.py --recent 5
python -I -B tools/run_history.py --mode solo --hero Rook --depth 1
python -I -B tools/run_history.py --mode coop --difficulty INSANE --recent 3
python -I -B tools/run_history.py --mode bots --recent 0
python -I -B tools/run_history.py --mode mixed --json
```

Abandoned, restarted, disconnected, resumed, mid-run joins and unfinished districts remain visible for diagnosis. Only complete, uninterrupted wins and defeats count toward balance rates. A higher district's clear rate describes players who reached it. Use the number of starts if you want to study survival across an entire expedition.
