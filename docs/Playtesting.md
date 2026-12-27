# What we tested

Motherland’s playtest pilot sends normal inputs at a fixed simulation rate. It helps expose changes in difficulty, timing and network behaviour. It can also react to a threat faster than a person. These results leave the feel of a long run and the fairness of late dodges open for human playtests.

## Release 0.4.1

The Windows x64 and Apple silicon builds share 177 game inputs, including 41 assets. The connection code is `0be4c55d`. The desktop suites passed on Windows and an M1 Pro, 27 tests per platform. The headless suites passed on Windows, macOS and Linux x86-64 under WSL, 13 tests per platform. A Windows and Mac party cleared two districts on a local network.

The Windows ZIP includes a portable executable. The Mac app has an ad hoc signature. Neither package has a verified publisher certificate. The [release page](https://github.com/maulmota/Motherland/releases/tag/v0.4.1) includes SHA-256 checksums.

## Where the clips came from

| Recording | Setup | Outcome |
| --- | --- | --- |
| [Solo](https://github.com/maulmota/Motherland/releases/download/v0.4.1/Motherland-Gameplay.mp4) | Vesper · Reaper · Cataclysm · 24023 | Three radio calls stopped, 470 kills and a Glass Widow clear |
| [Co-op](https://github.com/maulmota/Motherland/releases/download/v0.4.1/Motherland-Co-op.mp4) | Vesper, Rook, Sable, Rook · Onslaught · 24021 | Four clients agreed on 571 kills and an Obelisk clear |
| [Trailer](https://github.com/maulmota/Motherland/releases/download/v0.4.1/Motherland-Trailer.mp4) | Native combat excerpts, separate title and character shots, original score | Edited 38-second cut |

The pilot drove each diver. The solo run plays without cuts. The co-op run uses an authoritative recording from a local four-client session, rendered at simulation speed. The long clips use game audio. The clips were captured at 60 frames per second and exported at 30 for sharing.

## Escalation

In 0.4.0, six stock kits crossed sixteen starting seeds on each of four difficulties. Of 384 automated expeditions, the first eight districts provide the clearest comparison. The full study covered 5,149 districts. Each point measures the median of the largest **simultaneous** enemy count in each run reaching that district. An enemy waiting to enter is excluded.

[![How the four difficulties grow over eight districts](../design/visuals/04-pressure.svg)](../design/visuals/04-pressure.svg)

[Aggregate results by district](data/pressure.csv) · [Encounter rules](../src/encounters.inl)

A separate 0.3 experiment ran six kits on 64 seeds with two selection strategies, for 768 trials. Taking Redline on the first card also changes the imprint. Those experiments compare two whole strategies. They cannot isolate the price of Redline by itself.

## Playing over a slow connection

A dedicated test used one Windows server and four clients on Cataclysm seed 24022. A local proxy added delay, ±14 ms jitter per direction, 1% random loss, 110 ms outages with a 0.35% chance of starting per packet and a 3% chance of 75 ms extra delay. The proxy dropped 1,619 of 50,293 datagrams. All four finished at tick 7,811 with 739 kills, 174 Renown each, no disconnects and no hard snaps.

| Simulated round trip | Diver | Position correction p95 | Matching host pose p95 | Matched / previewed actions |
| ---: | --- | ---: | ---: | ---: |
| 35 ms | Vesper | 0.063 m | 133 ms | 198 / 215 |
| 140 ms | Rook | 0.069 m | 233 ms | 152 / 168 |
| 280 ms | Sable | 0.083 m | 400 ms | 277 / 322 |
| 350 ms | Vesper | 0.089 m | 467 ms | 207 / 231 |

The client starts a local pose immediately. On the slowest link, 95% of the matched previews saw a corresponding host pose within 467 ms. A short action may finish between updates. An unmatched preview is not proof of a rejected action. Confirmation can still feel late, particularly on a very slow connection. These are simulated links.

## Burst recovery

A separate deterministic replay on seed 24022 expected 5,435 combat events per guest. A 300 ms downlink outage recurred every 401 ticks alongside jitter, random loss and reordering. The same four guest links received different repair policies.

| Age limit and extra slices | Effects missed across four guests | Mean host UDP bytes per second per guest |
| --- | ---: | ---: |
| 250 ms · none | 415 | 14,396 |
| 450 ms · none | 63 | 14,770 |
| 450 ms · one | 0 | 14,956 |
| 450 ms · two | 0 | 14,956 |

A second replay on seed 24017 with recurring 200 ms outages went from 14 missed effects to zero. The [network tests](../tests/net_tests.cpp) check recovery without duplicate hits and verify that old strikes eventually expire. Longer outages can still cost temporary effects. The host decides hits and rewards throughout.

## Comparing images

The map and formation drawings use positions from the game generator and simulation. Each plan shows a 112 × 112 metre district, with arrows and labels enlarged for reading. The Silt Gate formation study sampled 1,200 seeds with one stationary Vesper on Standard. Each pictured opening has ten enemies and seven arriving later. The amber ring is a drawn alternative. Pursuit time measures the interval between an enemy entering the simulation and its first chase state.

The camera and warning comparisons use Rook on Cataclysm, seed 24030, district 15. Each pair uses the same pilot, time and inputs. The alternative render holds the camera framing fixed or turns off the foreground warning edge. Neither diagnostic switch is a player setting. Illustration labels distinguish proposals from the actual game.

[Back to the illustrated decisions](../design/Decisions-0.4.md)
