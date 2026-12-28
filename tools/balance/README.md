# Compare a balance change with the same pilot

These experiments exercise the checked-out simulation on **one** computer. The pilot uses game inputs, has no player profile and can lose. Compare two revisions with the same seed, depth and settings. Record the commits alongside results. A run is one attempt, even when it crosses multiple districts.

From the repository root, build the optional command-line tools with the same compiler as the game.

```sh
cmake -S tools/balance -B build/balance -DCMAKE_BUILD_TYPE=Release
cmake --build build/balance --config Release --parallel 4
```

- `motherland_pressure 24017 1 1` runs one seed through one district with seven tiers, four divers and two kits. Its arguments are first seed, number of seeds and district count.
- `route_study 24017 1` plays the same seed and depth on INSANE III with seven strategies. Any, Hunt, Tempo and Brawl play out the route with different item preferences. Rush, One and Two call the guardians after the first kill, one imprint or two imprints. **Any** is the common control across both experiments.
- `critical_curve` prints the game's clock, gear and tier curves as JSON.

### A one-seed comparison

Run these PowerShell commands from the root after building. The tools print ASCII data. Specifying the encoding keeps Windows PowerShell 5.1 from writing UTF-16 CSV. The Python readers use only the standard library.

```powershell
$bin = 'build/balance/bin'
if (Test-Path "$bin/Release/motherland_pressure.exe") { $bin = "$bin/Release" }
& "$bin/motherland_pressure.exe" 24017 1 1 | Set-Content build/pressure.csv -Encoding ASCII
& "$bin/route_study.exe" 24017 1 | Set-Content build/routes.csv -Encoding ASCII
python -B tools/critical_balance.py build/pressure.csv --depth 1 | Set-Content build/tiers.json -Encoding ASCII
python -B tools/route_balance.py build/tiers.json build/routes.csv
```

In a POSIX shell with a single-configuration generator, use the following.

```sh
build/balance/bin/motherland_pressure 24017 1 1 > build/pressure.csv
build/balance/bin/route_study 24017 1 > build/routes.csv
python3 -B tools/critical_balance.py build/pressure.csv --depth 1 > build/tiers.json
python3 -B tools/route_balance.py build/tiers.json build/routes.csv
```

Stop on a nonzero exit. Keep timeouts visible. The route comparison requires a complete matrix of clears and defeats, so inspect any timeout before interpreting the result. For multiple seeds run `route_study` once per seed and supply all the matching CSV paths to `route_balance.py`. Match `--depth` to both tools. Both experiments include the same control runs, so avoid adding their sample sizes together as independent observations.

The first result is evidence about a pilot strategy. For a player-facing change also check the real fight and the telegraph that prompted the decision. Keep personal histories out of these data sets and clean the disposable output when finished.
