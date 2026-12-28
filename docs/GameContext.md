# Motherland for a new contributor

**Critical Mass · 0.6.5 source.** Start with a real run. Choose Solo Run, then a diver and difficulty. Try Vesper on Standard with seed **24017** to learn spacing, then Mote with **24021** to see how snow affects attack warnings. Turn on one AI ally with **G** for a second pass. Read the [field guide](Changes-0.6.5.md) for the exact rewards and item families.

Use this page to find the right system. Verify numbers in the checked-out source before balancing. The [creative brief](../design/Motherland.md) preserves the original intent. Older design studies and downloadable builds describe earlier versions. Update this page with changes that invalidate its examples.

## What a good run feels like

A small salvage crew fights through a city reclaimed by desert, machinery and strange life. The isometric camera should show a safe route through a crowded fight. The player's weapon has a readable wind-up, a moment of contact and a recovery. Color, reflected light, pose, sound and hit timing should agree. Danger needs a shape and an onset you can see through the spectacle, even at low resolution.

The recurring choice is **how much time to trade for power**. A player can hunt patrols for gear, risk a raid, take a normal sector reward or call the guardians early. If the optimal answer is always “stay” or always “skip”, try different divers, difficulties and routes before adjusting global health. A bot simulation helps compare patches. It cannot tell you if a warning is readable or a swing feels good.

## The expedition

1. Choose solo, host or join before the gallery. There are four seats total. The host owns difficulty and AI crew. Start with movement or an attack. WASD steers, the pointer aims, left click chains attacks, right click spends energy, Space moves and R spends a charged ultimate. Keep controller equivalents working.
2. Each district has five arenas. The first four offer personal imprint hands. On connecting roads, patrols can trail, flank or surround a player after eight seconds. Optional **Sweep**, **Survival** and **Bounty** raids pay shared drives. Survival counts 30 seconds inside the ring. Trace and the raid grid belong to this district.
3. After a kill, the first living human can hold **B** for 1.5 seconds to summon the final encounter. Bypassed rewards are lost. Respect the exclusions for an active terminal, raid or siege. Clear **every** guardian. Take the win or Push Deeper with the crew's builds.
4. Every fourth district offers a Blackout. Raiding D, breaking both relays and defeating the guardians opens **Assault Motherland**, a five-sector siege. A normal crossing resets local pressure and Redline, keeps one inherited drive and carries forward run time and builds. Defeat ends that expedition.

### Four divers, four different problems

| Diver | What the player is trying to do | What pushes back |
| --- | --- | --- |
| Vesper · cutter · 100 HP | Sweep a pack, build Cadence, spend it on the third cut. | A lone target starves the combo. |
| Rook · hammer · 145 HP | Stay close, build Bastion, burst when its shield breaks. | Sustained ranged pressure can keep him outside the exchange. |
| Sable · rail carbine · 78 HP | Line up a lane and keep four volleys on one target for Lock-On. | A forced target switch breaks the sequence. |
| Mote · staff · 85 HP | Build three stars, land Starfall for shield. Frost shatters, Gravity groups, Prism splits. | Casting slows movement. A missed payoff costs safety. |

Keep the original three circuits distinct from Mote's schools. Read `divers.hpp` and `skills.inl` for combat, `mastery.inl` and `mote_magic.inl` for payoffs, and `hero.cpp` for the pose. Mote is a machine attempting a human wizard disguise. Preserve the mechanical gait, impractical hat, painted grin and cape.

### What persists and what stacks

| Layer | How to think about it | Start reading under `src/` |
| --- | --- | --- |
| Career | Per-diver Renown survives defeat. Unlock the second kit at 100, independent mobility at 250 and ultimate at 500. Equipment is selected before the run. Preserve old saves and unknown newer formats. Mote has a separate career file. | `career.hpp`, `expedition_records.cpp`, `loadouts.inl`, `collection.inl` |
| Imprints (boons) | Three-card personal draft. One free redraw per district. Keep all ranks across districts. 30 types, 88 ranks, 15 links. Rivet rewards repeated hits, Slipguard adds a perfect-dodge shortcut. After the last eligible upgrade, Salvage awards Renown. | `boons.hpp`, `stack_rules.inl`, `imprints.inl`, `reactions.inl` |
| Redline and deals | Redline trades a district penalty for more Renown on later clears. The first hand can change how a weapon works. Scrap buys deals including Reactor, which can chain every fourth kill. Reactor upgrades add ignition and crowd control. | `modifiers.hpp`, `overdrive.hpp`, `mutations.inl`, `cascades.inl` |
| Personal item drops | 24 stackable items with diminishing copies. An occasional mob drop gives each seat a draw. Each guardian pays everyone, even downed allies. Hold I to steer future draws toward Hunt, Tempo or Brawl without improving rarity. A fresh run starts empty. | `items.hpp`, `salvage.inl`, `salvage_ui.inl` |
| Crew and world | The crew shares raid drives. Disconnects reserve a human seat. A guest recovering a seat should recover that seat's build once. A replacement bot and a returning human are different cases. | `crew.inl`, `companions.hpp`, `teamplay.inl`, `grid.hpp`, `drives.inl` |

### Maps and escalating pressure

The host picks a run seed. `themes.hpp` derives the next district seed and cycles all six climates. `map.cpp` generates five connected arenas, roads and raid sites on a 152 × 152 metre grid. Scenery, collision and guidance must agree. The same number can mean a different layout on an old build.

| Starting seed | What to inspect |
| ---: | --- |
| 24017 · Salt Divide | Ruined asphalt, neon against sand, melee readability |
| 24018 · Brineworks | Conveyor and return paths over water |
| 24019 · Glass Reach | Long sightlines between solar collectors |
| 24020 · Iron Wake | Narrow turns, staggered ramps and flanking |
| 24021 · Rime Array | Snow, ice galleries, Skaters, Howitzers and the Whiteout Engine's drill |
| 24022 · Floodline | Rain, fords, Leeches, Conduits and the Maelstrom's jets |

Difficulty sets starting pressure and growth. Combat and travel advance Threat across districts. Choices pause it. Every 20 seconds hits and newly spawned health scale. Every two minutes the next groups grow. Gear can add bodies and health to new spawns. It cannot heal living enemies or raise incoming damage by itself.

INSANE, II and III use 3×, 4× and 5× Cataclysm mob budgets and simultaneous guardian counts of three, four and five. Reserve queues are deliberate. Preserve bounded live counts, readable spawn space and rare heals. Read `difficulty.hpp`, `run_clock.hpp`, `encounters.inl` and `hunting.inl` together. District depth still matters to rewards and the route.

## Boundaries that matter

- **Simulation first.** Native C++20. `game.hpp` defines state and inputs. `sim.cpp` includes the rule fragments and advances a fixed 60 Hz host clock. One random draw per statement and independent seeded streams keep maps and rewards reproducible across compilers. Bot seats submit normal inputs. Bound indirect damage so one triggered effect cannot call itself forever.
- **Show what happened.** `session.hpp` connects input, host and presentation. `ui.cpp`, `gallery.inl`, `deal_ui.inl` and `grid_ui.inl` issue commands. `renderer.cpp`, `district.cpp`, `hero.cpp`, `monsters.cpp`, `fx.cpp`, `assets/shaders/` and `audio.cpp` present the result through raylib 5.5 and OpenGL 3.3. Sample the same weapon pose for the hit and trail. A replayed spark must never apply another hit.
- **Client and host.** `net.hpp`, `net.cpp` and `net_frames.inl` own wire layout, validation and snapshots. `guest.cpp` predicts and reconciles. ENet handles direct networking. The optional locked Rust/iroh transport supports encrypted invitations and relay fallback. Keep damage, rewards, timers and unlock decisions authoritative. Never log live invitations or rejoin secrets.
- **Compatibility.** Append stable IDs. Check save migrations, bit widths, caps, snapshot validation and rejoin tests. Include new gameplay-affecting inputs in `game_fingerprint` in `CMakeLists.txt`. Review `NetProtocol` when the wire representation changes. Reconfigure, compare the eight-digit compatibility code on both ends and test incompatible peers. Do not edit a code to make two builds agree.
- **Privacy.** F8 enables optional local history. `run_history.cpp` and `history_store.cpp` must not affect rules. Update `tools/run_history.py` and synthetic fixtures when outputs change. Keep history off by default and separate human runs from pilots.

## Picking a regression test

CTest names are case sensitive. Use the [native presets](../CONTRIBUTING.md#build-on-this-computer) and inspect `tests/<name>_tests.cpp`. Test both the benefit and the limit.

| Change | Useful starting tests | Also check |
| --- | --- | --- |
| Boon, mutation or item | `draft`, `stack`, `reaction`, `mutation`, `cascade`, `salvage` | Capped rank, partner order, hand preview, rejoin without a second payout |
| Diver or progression | `skill`, `mastery`, `mote`, `career`, `expedition_records` | Alternate kit, old save, crossing, solo and crew |
| Route, mob, raid or boss | `map`, `site_map`, `raid`, `director`, `regional_combat`, `hunting`, `insane` | Seed replay, road exits, skipped rewards, queued bodies, final guardian |
| Co-op | `net`, `guest`, `server`, `crew`, `companion`, `security` | Drop and return mid-fight or during a hand. Use `internet` for invite-specific tests. |
| Presentation or telemetry | `ui`, `grid_ui`, `hero`, `fx`, `audio`, `run_history`, `history_store` | Desktop preset, keyboard and controller, low resolution, no leaked user data |

For a balance comparison, build the optional `motherland_pressure` target with `cmake --build --preset rules --target motherland_pressure`. Run that executable with `24017 1 1` for a single seed and district across all divers, both kits and seven tiers. Look in `build/rules` or its `Release` subdirectory. Keep raw output outside Git. Compare like-for-like inputs, report defeats and timeouts, and say when a result came from the pilot.
