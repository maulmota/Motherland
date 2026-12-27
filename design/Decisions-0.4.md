# Motherland · Overrun in pictures

[**Download the interactive design book**](https://github.com/maulmota/Motherland/releases/download/v0.4.1/Motherland-Design-Book.html) · [Play Motherland](../README.md)

Open the downloaded HTML file in a browser. All images are included. Use the view buttons to compare alternatives, and click a frame to inspect it at full size.

These 32 decisions cover Overrun 0.4.0 and the 0.4.1 network patch. Screenshots show the game. **Alternative** marks a proposal or a diagnostic render. **Study** marks a diagram or a studio view. Measured panels use actual simulation data.

[Setting and combat brief](Motherland.md) · [44 earlier decisions](Decisions-0.3.md) · [Playtest method](../docs/Playtesting.md)

[First screen](#where-do-you-choose-a-diver) · [Gallery](#how-big-should-the-weapon-be) · [Difficulty](#what-makes-a-later-run-harder) · [Districts](#how-does-the-road-change-the-fight) · [Arrivals](#where-can-the-next-group-appear) · [Radio](#is-it-worth-leaving-the-line) · [Bandits](#can-you-read-a-silhouette-in-a-crowd) · [Elites](#can-four-penalties-share-a-colour) · [Bosses](#which-way-is-safe) · [Diver traits](#what-rewards-good-aim) · [Imprint links](#what-should-one-more-card-change) · [Redline](#how-much-risk-do-you-want) · [Camera](#what-should-fit-in-the-frame) · [Warning edges](#which-part-of-a-warning-must-survive) · [Sound](#can-you-hear-the-next-hit) · [Co-op](#what-should-happen-while-you-wait)

## Where do you choose a diver?

The old menu put the hero, seed and mode in one place. Overrun gives the invitation its own first step, then makes room to compare gear.

| **Choose the mode** · In game | **Then the gallery** · In game |
| --- | --- |
| [![The only decision at launch is how to play. The build number stays beside the title.](visuals/04-title.webp)](visuals/04-title.webp) | [![Solo and Host put the seed and four difficulty settings beside the selected diver. A guest joins the host’s rules.](visuals/04-rook.webp)](visuals/04-rook.webp) |
| The only decision at launch is how to play. The build number stays beside the title. | Solo and Host put the seed and four difficulty settings beside the selected diver. A guest joins the host’s rules. |

[![Expeditions put the seed, district, loadout and three characters on the opening screen.](visuals/03-opener.webp)](visuals/03-opener.webp)

*Earlier build · Expeditions put the seed, district, loadout and three characters on the opening screen.*

| Decision | Other options considered | Why |
| --- | --- | --- |
| Put four actions on the first screen. Open the gallery after Solo, Host or Join. Open connection setup last. | Connection form before the gallery, or all options on one screen | An invitation has a clear place to go and the first decision fits on a small display. |
| Use the name Overrun and put the patch number on the title and window. | Keep the Expeditions label on successive updates | Players can check a co-op match before passing around an invitation. |

## How big should the weapon be?

One model leaves space for its weakness and all four actions. Three at once make a better silhouette comparison. Look at the space the hammer takes in each.

| **One diver** · In game | **Three at once** · Alternative |
| --- | --- |
| [![Rook’s piston hammer occupies the middle of the frame. His trait and weak matchup stay beside it.](visuals/04-rook.webp)](visuals/04-rook.webp) | [![A studio render of the three starting kits using the actual rigs. Everyone fits, but there is less room for the loadout.](visuals/04-model-lineup.webp)](visuals/04-model-lineup.webp) |
| Rook’s piston hammer occupies the middle of the frame. His trait and weak matchup stay beside it. | A studio render of the three starting kits using the actual rigs. Everyone fits, but there is less room for the loadout. |

| **Second kits** · Studio study | **Equipped kit** · In game |
| --- | --- |
| [![Compare the hooked Leech Edge, Kiln hammer and triple-bore Scatter rail. This uses the same lighting and framing as the lineup.](visuals/04-model-alt.webp)](visuals/04-model-alt.webp) | [![Sable’s weapon preview changes when her second kit is equipped.](visuals/04-equipped.webp)](visuals/04-equipped.webp) |
| Compare the hooked Leech Edge, Kiln hammer and triple-bore Scatter rail. This uses the same lighting and framing as the lineup. | Sable’s weapon preview changes when her second kit is equipped. |

| Decision | Other options considered | Why |
| --- | --- | --- |
| Give the gallery three portraits, one moving full-body model, a weakness, four equipped actions and the diver's rank. | Three full character models at once, a carousel or painted portraits alone | The actual weapon and stance stay large enough to compare. Layout checks covered 960×540 and 1600×900. |
| Keep the seed and tier in the Solo and Host gallery. Let the host set the party's tier. | An extra confirmation screen, a party vote or separate levels per guest | A host can replay one route without asking guests to reproduce the settings. |

## What makes a later run harder?

The director sends more enemies, with less time between crews. The bottom of the chart compares one tougher target with four lighter bodies.

[![Across 384 automated expeditions, 76 of 96 Cataclysm runs reached district eight. Their median peak was 70 live enemies.](visuals/04-pressure.svg)](visuals/04-pressure.svg)

*Measured · Across 384 automated expeditions, 76 of 96 Cataclysm runs reached district eight. Their median peak was 70 live enemies.*

| **Opening patrol** · In game | **District 15** · In game | **Scrap Line** · In game |
| --- | --- | --- |
| [![The first approach leaves space to identify the crew and decide which side to take.](visuals/04-opening.webp)](visuals/04-opening.webp) | [![Hull Nine has 116 fighters in play and 86 waiting. A radio call can still add to the queue.](visuals/04-hull-nine.webp)](visuals/04-hull-nine.webp) | [![Sable has a sightline only while the flank stays clear.](visuals/04-surrounded.webp)](visuals/04-surrounded.webp) |
| The first approach leaves space to identify the crew and decide which side to take. | Hull Nine has 116 fighters in play and 86 waiting. A radio call can still add to the queue. | Sable has a sightline only while the flank stays clear. |

| Decision | Other options considered | Why |
| --- | --- | --- |
| Story, Standard, Onslaught and Cataclysm use 80%, 100%, 135% and 175% Renown. Standard is the default. | Three tiers, a continuous slider, hidden scaling, or locking harder tiers behind clears | Players can start at the pressure they want. One ordinary Standard clear still earns a second kit. |
| Keep a finite wave allowance of up to 248, then add up to 36 from a call. Admit 116 live enemies with 128 body slots. | Unbounded spawning, deleting overflow, or increasing only enemy health | Old enemies and new arrivals overlap. Fading bodies keep space, the encounter can end and the hardware budget stays measurable. |
| Scale count and cadence heavily, with smaller life and damage changes. Let the shortest gap reach 0.8 seconds. | Multiply life at each depth, or make every attack much faster | A good sweep can still kill several light enemies. Space becomes the scarce resource. |

## How does the road change the fight?

Each panel follows a five-sector district built from a different seed. The floor cells come from the generator. The first route in each set uses the original course family with current cover.

[![The stepped locks turn at every middle platform. The outer breakwater turns once at the Narrows.](visuals/04-routes.svg)](visuals/04-routes.svg)

*Generated data · The stepped locks turn at every middle platform. The outer breakwater turns once at the Narrows.*

| **Salt Divide** · Generated data | **Glass Reach** · Generated data | **Iron Wake** · Generated data |
| --- | --- | --- |
| [![On the viaduct, the main road doubles back at Jackal Row. The beltway curves around salvage.](visuals/04-salt-divide.svg)](visuals/04-salt-divide.svg) | [![Seed 24027 turns back at Mirror Field. On 24023 both salvage caches sit outside the curve.](visuals/04-glass-reach.svg)](visuals/04-glass-reach.svg) | [![Staggered berths move between banks, while the dry dock makes one long turn around the bay.](visuals/04-iron-wake.svg)](visuals/04-iron-wake.svg) |
| On the viaduct, the main road doubles back at Jackal Row. The beltway curves around salvage. | Seed 24027 turns back at Mirror Field. On 24023 both salvage caches sit outside the curve. | Staggered berths move between banks, while the dry dock makes one long turn around the bay. |

[See the route on the in-game map](visuals/04-record.webp)

| Decision | Other options considered | Why |
| --- | --- | --- |
| Four route families in each of four districts. Keep the five-sector rhythm. | A fifth colour palette, fully free-form rooms, or a single endless arena | A viaduct, quay, divided array and shipyard have different lines of fire. Retaining the boss and rewards keeps runs comparable. |
| Give each sector three landmark variants, some side roads, and cover with a route on both sides. Reserve clear approaches for spawns. | Dense random debris everywhere or empty flat fighting spaces | A diver can break a firing line or change sides. Reinforcements need a legal route into the fight. |
| Keep a few known seeds for comparisons and let the remaining choices draw independently. | Change every detail with a single random stream, or fix each biome to a boss | A loot roll cannot reshuffle the spawn plan. Friends can reproduce a route and a tester can compare revisions. |

## Where can the next group appear?

A perfect ring would close every exit at once. In these openings the diver stays still while the director picks the follow-up crew, angle and timing.

[![The amber ring is a proposed placement. The actual seven enemies on seed 24049 appeared at 3.47 seconds. Their pursuit began at different times.](visuals/04-timing.svg)](visuals/04-timing.svg)

*Study + data · The amber ring is a proposed placement. The actual seven enemies on seed 24049 appeared at 3.47 seconds. Their pursuit began at different times.*

[![Each sampled run starts with ten and receives seven more. Every coloured location except the amber example came from a spawn event.](visuals/04-formations.svg)](visuals/04-formations.svg)

*Study + data · Each sampled run starts with ten and receives seven more. Every coloured location except the amber example came from a spawn event.*

[See the pump deck in a fight](visuals/04-brineworks.webp)

| Decision | Other options considered | Why |
| --- | --- | --- |
| Show a small humanoid patrol immediately. Vary what follows with six crew formations, angles, delays and overlapping groups. | Fully shuffled first contact, a fixed script or an enemy circle centred on the player | Players meet the cyberbandits in every opening. Later fights can turn into a pincer, convoy or siege. |
| Protect a 3.7 m arrival gap and show the emergence of later arrivals for at least 0.62 seconds. | Teleport directly behind the diver or always enter from one door | A surprise should leave time to react. |

## Is it worth leaving the line?

The operator gives the party a problem to solve in the middle of an existing wave. One diver can hold a gap while another chases the gold signal.

[![The gold radio and countdown distinguish the target from other bandits. There are 5.5 seconds to interrupt the call.](visuals/04-interrupt.webp)](visuals/04-interrupt.webp)

*In game · The gold radio and countdown distinguish the target from other bandits. There are 5.5 seconds to interrupt the call.*

| **Fixed vs interruptible** · Study | **Call stopped** · In game |
| --- | --- |
| [![A clock pays no attention to the party. With the operator alive, even a crowded wave can queue another 10 to 36 enemies.](visuals/04-radio.svg)](visuals/04-radio.svg) | [![A successful interrupt prevents the extra crew and charges the ultimate of each living ally by 12 points.](visuals/04-jammed.webp)](visuals/04-jammed.webp) |
| A clock pays no attention to the party. With the operator alive, even a crowded wave can queue another 10 to 36 enemies. | A successful interrupt prevents the extra crew and charges the ultimate of each living ally by 12 points. |

| Decision | Other options considered | Why |
| --- | --- | --- |
| Give a gold radio operator 5.5 seconds to call a pack. Reward a kill with 12 points of ultimate for every living ally. | Grant a passive wave bonus, place a static console or pay only the killer | Players can split jobs mid-fight. A risky chase can prevent the next pack, while the teammate holding the line also benefits. |

## Can you read a silhouette in a crowd?

At game scale the face almost disappears. Compare the overhead shapes below each figure. The Warden’s shield needs to be readable before the shot lands.

| **Distinct equipment** · Game models | **Recolours only** · Alternative |
| --- | --- |
| [![The Raider has a heated blade, the Gunner a rifle, the Warden a riot shield and the Hexer an EMP launcher. These are studio renders of their combat rigs.](visuals/04-bandits-live.webp)](visuals/04-bandits-live.webp) | [![The same Gunner appears in four colours. All four outlines carry an identical rifle.](visuals/04-bandits-study.webp)](visuals/04-bandits-study.webp) |
| The Raider has a heated blade, the Gunner a rifle, the Warden a riot shield and the Hexer an EMP launcher. These are studio renders of their combat rigs. | The same Gunner appears in four colours. All four outlines carry an identical rifle. |

[See them in the Silt Gate patrol](visuals/04-opening.webp)

| Decision | Other options considered | Why |
| --- | --- | --- |
| Give bandits visible heads, limbs, cloth, equipment and distinct stances. Wardens block frontal primary damage, Hexers predict a strike. | Recolour existing beasts, or give every bandit a similar gun | A distant silhouette tells the player whether to close, flank or move off a mark. |

## Can four penalties share a colour?

If every warning turned the same red, its geometry would still need to tell you where to move. Temporary effects give the player a way to recover.

[![Here every danger uses the same colour. Two pins, a pool, a predicted strike and a moving ring each leave a different escape.](visuals/04-elites.svg)](visuals/04-elites.svg)

*Study · Here every danger uses the same colour. Two pins, a pool, a predicted strike and a moving ring each leave a different escape.*

[![The timer under the objective shows how long the effect lasts. A dash with Purge clears active elite penalties.](visuals/04-static.webp)](visuals/04-static.webp)

*In game · The timer under the objective shows how long the effect lasts. A dash with Purge clears active elite penalties.*

| Decision | Other options considered | Why |
| --- | --- | --- |
| Four timed elite penalties use different hardware, shapes, HUD icons and expiry bars. Story disables the elite curse turns. | Permanent reductions, colour alone, random unavoidable penalties, or more elite health | Snare changes movement, Siphon changes spending, Static changes timing and Rupture changes risk. Each has an avoidable attack and an end. |

## Which way is safe?

The three roaming hunts use different parts of the floor. Their attack patterns force a sideways dodge, a race to open ground, or a step between turning beams.

[![One attack per boss on an open floor. Dotted spokes show the Obelisk’s next position.](visuals/04-hunts.svg)](visuals/04-hunts.svg)

*Study · One attack per boss on an open floor. Dotted spokes show the Obelisk’s next position.*

| **Harvester** · In game | **Glass Widow** · In game | **Obelisk** · In game |
| --- | --- | --- |
| [![Try 24022. Step out of the lane. Its jaws close at the far end.](visuals/04-harvester.webp)](visuals/04-harvester.webp) | [![Try 24023. Reach the open side before poison and hatchlings fill it.](visuals/04-glass-widow.webp)](visuals/04-glass-widow.webp) | [![Try 24021. Each set of beams locks to a new angle.](visuals/04-obelisk.webp)](visuals/04-obelisk.webp) |
| Try 24022. Step out of the lane. Its jaws close at the far end. | Try 24023. Reach the open side before poison and hatchlings fill it. | Try 24021. Each set of beams locks to a new angle. |

[Regional guardian · The Drowned Bell uses an expanding pressure wave on the Brineworks deck. The roaming hunts share the world with these regional guardians.](visuals/03-drowned-bell.webp)

| Decision | Other options considered | Why |
| --- | --- | --- |
| Three roaming bosses alternate with the original four. Each gets four moves, reinforcement types and three stages. | Regional reskins, one large extra boss or a boss every wave | The Harvester threatens a lane, the Widow takes space and the Obelisk turns the safe gaps. Their jobs also change which diver has an advantage. |
| Show discrete turns of the Obelisk beams. Lock the plow to a valid path and the Widow to actual foot contacts. | A continuously rotating damage test, physics-driven wheels or cosmetic movement disconnected from impact | Guests see where a hit will land before the host settles it. Terrain and the model agree with the danger mark. |

## What rewards good aim?

Vesper wants a crowd, Rook wants contact, and Sable wants the same enemy in her sights. In each case a different encounter can deny the payoff.

[![Compare the actions that fill each meter. Class-wide damage bonuses would leave those decisions unchanged.](visuals/04-traits.svg)](visuals/04-traits.svg)

*Study · Compare the actions that fill each meter. Class-wide damage bonuses would leave those decisions unchanged.*

| **Vesper** · In game | **Rook** · In game | **Sable** · In game |
| --- | --- | --- |
| [![Extra contacts fill Cadence. The third cut at full charge sends out a shockwave.](visuals/04-cadence.webp)](visuals/04-cadence.webp) | [![Close hits build a shield. Breaking it can blast space around the hammer.](visuals/04-bastion.webp)](visuals/04-bastion.webp) | [![A fourth volley adds a hit if the leading target stays the same.](visuals/04-lock-on.webp)](visuals/04-lock-on.webp) |
| Extra contacts fill Cadence. The third cut at full charge sends out a shockwave. | Close hits build a shield. Breaking it can blast space around the hammer. | A fourth volley adds a hit if the leading target stays the same. |

[Skywire · Sable rewards a clean line through a pack. An enemy crossing her aim can steal the next mark.](visuals/04-rail-storm.webp)

| Decision | Other options considered | Why |
| --- | --- | --- |
| Vesper earns Cadence with extra contacts and releases it on her third cut. | Build a meter by waiting or grant permanent bonus damage against groups | Steering one swing through several bodies pays off on the next finisher. A lone boss starves the meter. |
| Rook earns 7 shield on each of the first two close hits, capped at 32, and blasts nearby enemies when it breaks. | Always-on armour, a held block, or unlimited shielding per enemy | He can hold a line without becoming invulnerable in a pack. Shooters can deny him the distance he needs. |
| Sable's fourth volley on one leading target adds a 104-damage hit. A scatter volley counts once. | A flat bonus against bosses, automatic critical hits or a mark on each pellet | She can finish a priority enemy or focus a boss. A crowd that forces target changes interrupts the payoff. |

## What should one more card change?

A second mine changes where you choose to finish a dash. Compare that with a percentage bonus on the original mine.

[![Slipmine and Ghost Blade place a mine at each end of the dash. Backfire can make the starting position dangerous to its owner.](visuals/04-link.svg)](visuals/04-link.svg)

*Study · Slipmine and Ghost Blade place a mine at each end of the dash. Backfire can make the starting position dangerous to its owner.*

| **Offer** · In game | **Icon alternatives** · Study |
| --- | --- |
| [![Each of the 24 imprints names one partner. Preview the interaction before committing.](visuals/04-normal.webp)](visuals/04-normal.webp) | [![The larger illustration identifies the imprint. A smaller, consistent symbol identifies the stat.](visuals/03-imprint.svg)](visuals/03-imprint.svg) |
| Each of the 24 imprints names one partner. Preview the interaction before committing. | The larger illustration identifies the imprint. A smaller, consistent symbol identifies the stat. |

| Decision | Other options considered | Why |
| --- | --- | --- |
| Give each of 24 imprints one named partner, with a preview and increased draw weight for eligible partners. | Unrestricted pairwise interaction, saving a recipe tree for later or only adding percentage bonuses | All twelve links have a specific consequence that can be explained on the card and tested against the real simulation. |

## How much risk do you want?

On the same hand, turn Redline on to compare three prices. You can accept one penalty for the rest of this district or keep the ordinary reward.

| **Ordinary offer** · In game | **Compare risks** · In game |
| --- | --- |
| [![The three offers keep their normal effects. Pressing a number installs that card immediately.](visuals/04-normal.webp)](visuals/04-normal.webp) | [![The same three cards now show their costs. Numbers move the focus. Confirm the chosen trade with Enter.](visuals/04-redline.webp)](visuals/04-redline.webp) |
| The three offers keep their normal effects. Pressing a number installs that card immediately. | The same three cards now show their costs. Numbers move the focus. Confirm the chosen trade with Enter. |

| **Already accepted** · In game | **Active cost** · In game |
| --- | --- |
| [![A later hand with Drag active. The next offer cannot stack a second penalty.](visuals/04-contract.webp)](visuals/04-contract.webp) | [![The objective shows the price and the extra reward together.](visuals/04-risk-hud.webp)](visuals/04-risk-hud.webp) |
| A later hand with Drag active. The next offer cannot stack a second penalty. | The objective shows the price and the extra reward together. |

[Compare the three Renown paths](visuals/03-progression.svg)

| Decision | Other options considered | Why |
| --- | --- | --- |
| Expand Redline to six possible costs. Choose one per district for 50% more Renown on subsequent clears. | Stack all penalties, lock them to the entire run or accept one automatically on timeout | Blood Price, Backfire and Blackout alter decisions in combat. The next crossing is a reset point and an absent guest cannot accidentally opt in. |
| Keep new difficulty rewards compatible with the 100, 250 and 500 milestones. | Add a new currency or permanent character stats | Returning players keep the kits they earned. Beating hard groups unlocks combinations without forcing a gear grind. |

## What should fit in the frame?

Rook, Cataclysm, seed 24030, district 15. The same input at frame 130162 shows how much of the flank fits when the crowd pushes in.

| **Adaptive framing** · In game | **Fixed framing** · Alternative |
| --- | --- |
| [![Look at the two approaches on either side of Rook as well as the far end of the lane.](visuals/04-open.webp)](visuals/04-open.webp) | [![A diagnostic render with the crowd adjustment disabled. The weapon stays large, but the edges hide approaching enemies.](visuals/04-fixed.webp)](visuals/04-fixed.webp) |
| Look at the two approaches on either side of Rook as well as the far end of the lane. | A diagnostic render with the crowd adjustment disabled. The weapon stays large, but the edges hide approaching enemies. |

| Decision | Other options considered | Why |
| --- | --- | --- |
| Ease the camera wider under pressure. Keep a motion reduction setting. Lower the intensity of ordinary crowd lights and preserve the gold operator. | A permanently distant camera, abrupt zoom steps or bright highlights on every enemy | The default keeps weapon motion large. The wider shot gives time to see the next approach. |

## Which part of a warning must survive?

At frame 130229 the horde covers the floor. Focus on the red rim below and left of Rook. Only the foreground edge pass changes in this pair.

| **Imminent rim** · In game | **Floor only** · Alternative |
| --- | --- |
| [![A thin line brings the edge of the closest hazard in front of the bodies covering it. Both views are stored losslessly.](visuals/04-rim.webp)](visuals/04-rim.webp) | [![A diagnostic render of the same frame. The floor still carries the warning, but the crowd can hide its boundary.](visuals/04-buried.webp)](visuals/04-buried.webp) |
| A thin line brings the edge of the closest hazard in front of the bodies covering it. Both views are stored losslessly. | A diagnostic render of the same frame. The floor still carries the warning, but the crowd can hide its boundary. |

| Decision | Other options considered | Why |
| --- | --- | --- |
| Redraw only imminent warning edges through dense crowds while protecting the hero. | Draw all hazards over everything, or allow bodies to hide the floor | The art review found hidden red rings in a full wave. Thin edges preserve the boundary without flooding the screen. |
| Cull off-screen pose work including weapon reach, shadows and reflections. Build visible groups in actor order with up to four workers. | Reduce the live cap or use a separate low-detail combat simulation | Combat remains identical across machines. F2 can lower the cost of the scene independently. |

## Can you hear the next hit?

A four-person party can fire dozens of shots together. Grouping related sounds leaves room for an incoming warning and a teammate’s ultimate.

[![The marks illustrate timing. Hear the native mix in either uninterrupted gameplay clip.](visuals/04-audio.svg)](visuals/04-audio.svg)

*Study · The marks illustrate timing. Hear the native mix in either uninterrupted gameplay clip.*

[![The four-client game in Jackal Row is one of the moments where effects compete.](visuals/04-party.webp)](visuals/04-party.webp)

*In game · The four-client game in Jackal Row is one of the moments where effects compete.*

| Decision | Other options considered | Why |
| --- | --- | --- |
| Give danger sounds priority and group rapid related attacks. Preserve every kill event and the distinct major releases under event pressure. | Play a full-strength sound for every ray or keep only the earliest effects | A teammate's big cast should remain visible and the local threat should still be audible. |

## What should happen while you wait?

The guest moves and starts a swing locally. The host decides whether it lands. In a separate replay, a small extension to effect recovery prevented missed cues during a repeated outage.

[![The left side illustrates the input path. The right side measures lost effects in a replay with 300 ms outages. It does not predict every internet connection.](visuals/04-network.svg)](visuals/04-network.svg)

*Study + data · The left side illustrates the input path. The right side measures lost effects in a replay with 300 ms outages. It does not predict every internet connection.*

[![This capture used four clients on a local connection. All four agreed on the Obelisk clear and 571 kills.](visuals/04-party.webp)](visuals/04-party.webp)

*In game · This capture used four clients on a local connection. All four agreed on the Obelisk clear and 571 kills.*

| Decision | Other options considered | Why |
| --- | --- | --- |
| Predict local movement and attack starts, smooth corrections around obstacles and buffer remote poses according to arrival variation. | Wait for each round trip, trust guest damage claims or roll back every actor | The local character can move and wind up immediately while the host owns damage, kills and rewards. |
| Allow a short dodge grace period based on measured latency, up to ten simulation ticks. | No compensation or rewinding a whole horde using a guest-provided clock | A late guest command has a chance to count without trusting an arbitrary delay or interrupting the other seats. |
| Recover movement and effect updates from acknowledged state. Retry committed cards by offer ID. | A single ordered stream for everything, or one unreliable click | A lost pose should not delay movement. A lost choice should still apply once to its original hand. |
| Keep at most 27 ticks or 450 ms of pending effects and allow one extra data slice with repair. | A 250 ms cap, longer history alone or two extra data slices | In the repeated 300 ms outage test the three useful outcomes were 415, 63 and zero missed effects. A second extra slice produced no further gain. See [measurements](../docs/Playtesting.md#burst-recovery). |
| Keep direct internet invitations and optional private servers. | A relay service or a public account and matchmaking backend | The desktop host and the standalone server can run the same simulation. A relay, accounts and public matchmaking remain outside this release. |

The [verification guide](../docs/Playtesting.md) separates automated pilots, actual packaged LAN sessions and imposed network conditions. Human balance, especially Rook's relative survival and the feel of late confirmation, remains a playtest question.
