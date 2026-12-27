# Imprint cards and Redline

After a sector, each diver picks one of three personal upgrades. It works immediately and lasts through the end of the next district. The illustration identifies the upgrade. Read the smaller symbol beside its number to compare stats. A blade means weapon damage. A burst means all damage, including elemental sources. A clock around a double chevron means dash cooldown. A clock around the power symbol means power cooldown.

[![A normal three-card hand](../design/visuals/04-normal.webp)](../design/visuals/04-normal.webp)

## Taking an upgrade

- **Redline off** is the default. Press **1**, **2** or **3**, click a card, or move the highlight and confirm with **Enter** or controller **A**.
- **Redline on** adds the chosen card’s penalty and increases your renown from future sector and boss clears by 50% for this district. Toggle it with **R**, controller **Y** or a click on the strip below the cards. The switch changes sides. The red strip shows each cost and the shared gold indicator shows the extra reward. The bar compares the regular and boosted payout for the next clear, including your difficulty, district depth and rounding. Number keys now move the highlight. Confirm with **Enter**, **A** or a click. Toggling back off before confirming is free.
- **Redline active** means a penalty is already in force. Its effect and the lock appear once beneath the cards. Later choices in this district add no further penalty. The next district releases the lock.
- When playing with friends, the automatic first pick after 30 seconds never accepts a new penalty for you.

[![Redline adds a cost to each option and shows the next payout](../design/visuals/04-redline.webp)](../design/visuals/04-redline.webp)

| Condition | Symbol | Cost |
| --- | --- | --- |
| Exposed | Split shield | Take 25% more damage |
| Drag | Dash chevrons inside a clock | Dash cooldown increases by 35% |
| Drought | Cross with a diagonal cut | Receive half as much healing |
| Blood Price | Drop with a minus sign | Spend 8 life per power cast. This cost alone cannot kill you. |
| Backfire | Warning triangle | Dashing leaves a blast that can hurt you after 0.92 s. Move clear of your starting position. |
| Blackout | Crossed-out battery | Passive energy recovery stops. Hits, pickups and abilities can still restore energy. |

Each new hand pairs three different conditions with the three cards. The cards determine their penalties, so reconnecting preserves the offer. Slipstream avoids Drag. Reclaim, Bloodroot, Carapace and Lifeline avoid Drought. A previously accepted Drought remains in force, and Carapace still fills the new life bar on installation. During Drought, Reclaim shows the reduced two life per kill and mentions the return to four after Drought expires.

## Linked imprints

Each imprint has one partner. The highlighted card names it and previews the new behavior. **Link Ready** means the other half is already installed. Keep both equipped to retain the bonus. Hold Tab to review the current build. The picker gives each eligible partner three entries in its pool and each other option one. Selection stays personal in co-op.

| Imprint | Partner | Added effect |
| --- | --- | --- |
| Sawtooth | Adrenaline | Primary kills cut both cooldowns by 0.15 s. |
| Longwave | Forked Current | Chain lightning arcs back to the first target. |
| Aftershock | High Voltage | Powers also send a shockwave around you. |
| Detonator | Brushfire | Explosions leave burning ground. |
| Slipmine | Ghost Blade | Drop a second mine where your dash ends. |
| Lifeline | Carapace | Reviving blasts nearby enemies away. |
| Flux Shield | Heat Sink | Breaking your shield resets your power. |
| Feedback | Slipstream | Perfect dodges also reset your dash. |
| Gravity Well | Open Circuit | Pulled enemies become cursed. |
| Execute | Reclaim | Executed enemies drop an energy cell. |
| Purge | Bloodroot | Each curse cleared also heals 12 life. |
| Echo | Counterpulse | The first strike after a dash also echoes. |

The [table](../src/boons.hpp) supplies the preview and lookup for every link. The [simulation](../src/reactions.inl) derives links from equipped bits. Expiration, new offers, reconnection and a district crossing all use the same lookup. [Tests](../tests/reaction_tests.cpp) exercise the mechanical effect of each pair.

## Nine new imprints

The deck has 24 cards. The first two slots favor damage and utility respectively. The third favors one of these nine effects. All three can appear in the same hand.

| Imprint | Illustration | How it works |
| --- | --- | --- |
| Detonator | Death mask with five ignition spikes | Every fifth kill explodes for 65 Fire damage within 3.4 m. Look for a weak target in the middle of a pack. |
| Slipmine | Electric mine | Dash leaves a mine with a 0.65 s fuse. It deals 52 Arc damage within 2.8 m. |
| Lifeline | Winged heart | Survive one lethal hit per district with 35% life and 1.6 s of invulnerability. The revival also clears afflictions. |
| Flux Shield | Shield with a lightning bolt | Cast your power to gain 18 shield, up to 50. |
| Feedback | Two arrows circling a crystal | A perfect dodge resets your power cooldown and adds 15% ultimate charge. |
| Gravity Well | Four vanes around a dark core | Casting a power pulls light enemies within 6 m toward a point 2 m ahead of you. |
| Execute | Guillotine | Finish non-boss enemies below 15% life on hit. |
| Purge | Rising crystal shedding fragments | Dash clears Snare, Siphon, Static and Rupture and restores 12 energy for each effect cleared. Your Redline condition stays active. |
| Echo | Three parallel blades | Every third primary repeats 45% of its damage on the same targets. |

Pull a pack together with Gravity Well and aim your fifth Detonator kill at its center. With Blackout active, a well-timed Purge can refill energy during a fight with a debuffing elite. Slipmine and Backfire can appear together. The mine hits enemies and the delayed Backfire blast threatens you.

## Reading kit-specific upgrades

**Rook’s Longwave** adds 0.9 m to sweep reach and 0.45 m to slam radius. A straight arrow shows reach and an arrow to the edge of a circle shows radius.

**Sable’s Ambush Aftershock** compares the shockwave with a full three-shot finishing volley. Each shot has 26 base damage, for 78 in total. The [shockwave](../src/skills.inl) uses 43% of a single rail’s 49 base damage, giving 21.07 before modifiers. That rounds to 27% of the volley. Landing only one shot does not shrink the shockwave.


[Back to Motherland](../README.md) · [Full controls](How-to-play.txt)
