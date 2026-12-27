# Motherland · Expeditions in pictures

[**Download the interactive design book**](https://github.com/maulmota/Motherland/releases/download/v0.4.1/Motherland-Design-Book.html) · [Play Motherland](../README.md)

Open the downloaded HTML file in a browser. All images are included. Use the view buttons to compare alternatives, and click a frame to inspect it at full size.

These 44 earlier decisions cover Expeditions 0.3. [Overrun](Decisions-0.4.md) revisits the menus, difficulty, imprints, enemies and co-op.

Open any image for a closer look. The screenshots come from *Expeditions*. The seven **design studies** are new drawings that compare the chosen rules with ideas considered during development.

## First pass • World and runs

| Brineworks · District clear | Glass Reach · Sun Gate |
| --- | --- |
| [![Brineworks scorecard offering Push Deeper with enemy and Renown increases](visuals/03-victory.webp)](visuals/03-victory.webp) | [![Sable enters district 2 at Sun Gate with 78 of 78 life](visuals/03-crossed.webp)](visuals/03-crossed.webp) |
| Before crossing, Sable can see the price of Glass Reach. Enemies gain 18% life and 12% damage. Renown rises by 20%. | On the other side, the sector counter returns to 01. Sable starts at full life with the four Brineworks imprints. |

| Decision | Other options considered | Why this choice |
| --- | --- | --- |
| One expedition can cross as many five-sector districts as the party survives. The victory screen offers an explicit crossing. | Roll immediately into a new map, or keep one map and spawn endless waves. | The boss still offers a stopping point, and friends have a moment to regroup. New layouts keep traversal in play. |
| Keep the original Salt Divide and add Brineworks, Glass Reach and Iron Wake. | A second downtown, an indoor lab, or more recolors of the same city. | An offshore pump complex, solar mirror field and dismantling yard use different silhouettes, sightlines and movement routes while sharing a derelict industrial world. |
| A seed names one district, with a reproducible four-theme rotation and remixed geometry on subsequent laps. | Random rolls with repeats, a mandatory city opener or a biome vote at each exit. | Friends can share a route with a single number, every four crossings cover all themes, and testing a specific biome takes one seed. |
| Add an outlaw with a blade, a gunner, a sentry drone and a heavy breaker. | More sizes of hound, allied NPC factions or bosses only. | The player must read a rushing attacker, a spread, a line and a heavy commitment. Each silhouette can communicate a new decision. |
| Bring the four freshly installed imprints into the next district, replacing the previous carry-over. | Drop every upgrade on crossing, carry all until the 15-card pool empties, or periodically wipe the build in return for a flat bonus. | The immediately preceding choices matter on the other side of the gate. Four new choices remain available every district. |
| Add one melee fighter at depths 2, 4 and 6. Each extra depth adds 18 percentage points of enemy life, 12 of enemy damage and 20 of Renown. Show the actual modifiers before crossing. | A real-time difficulty clock, a larger health pool alone, or unlimited simultaneous enemies. | People can read the cards or wait for a teammate without paying a time penalty. Bounded crowds protect the frame budget. |

[![Four newly installed imprints cross the gate. The other options would carry none or all eight.](visuals/03-crossing.svg)](visuals/03-crossing.svg)

*On the second crossing, the distinction matters. The four imprints from district 1 have already travelled once. The four from district 2 get their turn.*

## First pass • Character progression

| Sable · 0 Renown | Sable · 500 Renown |
| --- | --- |
| [![Sable previews the three bores of the locked Ambush kit while Marksman is equipped](visuals/03-locked.webp)](visuals/03-locked.webp) | [![The Ambush preview combines the Scatter rail with Slip and Skywire](visuals/03-mixed.webp)](visuals/03-mixed.webp) |
| The preview shows the Scatter rail before Sable earns it. Marksman still says **Equipped**. | The same weapon now accepts Slip and Skywire from Marksman. **Equip** commits that combination. |

| Decision | Other options considered | Why this choice |
| --- | --- | --- |
| Bank Renown after each sector on the device that controls the diver. Keep separate records per diver. | Pay only for boss kills, pool a global currency or require a server account. | Partial runs count and solo progression works offline. A private co-op host remains responsible for the combat outcome. |
| Unlock a second kit for a diver at 100 Renown, the value of one complete first district without a handicap. | Random unlocks, specific obscure feats or a shop with repeat purchases. | A first successful clear opens the new style. Several short attempts add up to the same reward. |
| Build around a choice of two coherent kits per diver, keeping the existing right-click technique and adding a separate ultimate. | Replace the technique with an ultimate, or let each slot mix independently immediately. | Six different playstyles remain learnable, and familiar abilities keep their controls. |
| Further ranks grant titles and records. Avoid permanent health and damage escalators. | A permanent stat tree, spending Renown on consumables, or no goals beyond the second kit. | An experienced player can join a friend without making the earlier encounters trivial. |
| One optional personal handicap lasts to the end of the current district. Accept it alongside a card for 50% extra Renown on future clears there. | Forced penalties, party-wide votes, stacking every room, or a cosmetic currency with no effect on unlocks. | A player can wager their own survivability without imposing a penalty on friends. It is always safe to pick a normal card. |
| Offer increased damage taken, slower dash recharge, or half healing. | Slower basic movement, reducing visibility, or random input disruption. | These create different build tradeoffs while preserving responsiveness and readability. |

[![Changing the weapon, mobility and ultimate in stages opens one, two, four and eight builds per diver. Fixed kits stop at two. Free mixing opens all eight at the start.](visuals/03-progression.svg)](visuals/03-progression.svg)

*The second pass added two milestones to the original kit unlock. At 250 Renown, Sable can keep the Scatter rail and borrow Slip. At 500, she can take Skywire as well.*

## Second pass • Movement, targeting and loadouts

[![Travel changes direction on tick four. Sable can keep the carbine aimed right as she moves left.](visuals/03-motion.svg)](visuals/03-motion.svg)

*Study · Travel changes direction on tick four. Sable can keep the carbine aimed right as she moves left.*

[![Rook casts Meltdown in Iron Wake. A dark outline separates the white aiming ring from the fire to his right.](visuals/03-meltdown.webp)](visuals/03-meltdown.webp)

*Look just right of Rook's hammer. The white sight crosses the brightest part of Meltdown. Its dark outline keeps the ring visible against both flame and steel.*

| Decision | Other options considered | Why this choice |
| --- | --- | --- |
| Accelerate for three simulation ticks and brake in two. On a reversal, decelerate through the line of travel and let the body turn through the shorter arc. | Turn instantly, arc around the old heading at full speed, ease only the camera or play a canned turn animation. | The first frame reacts to input. Feet, torso and momentum connect without a loop out into danger. Guest prediction uses the same steering. |
| Vesper and Rook turn into a stride between swings. Sable can backpedal while tracking a target. Dashes commit immediately. | One gait for everyone, repeated 180-degree turns on the spot or locking movement to the mouse. | A melee attack stays committed to its opening aim. The carbine can track until release. |
| Use an open reticle with a dark rim, weapon-specific aim lanes, short contact feedback and enemy brackets. The radius is 15 in combat and 12.6 in travel. | An OS pointer, decorative glow, a second marker or keeping the rail sight everywhere. | One marker survives bright casts. Side brackets and the true reach make cover and targeting legible. The ring draws over the HUD while guide lines stay behind it. |

[![The same illustrated burst with an open sight, a desktop pointer and a second marker.](visuals/03-sight.svg)](visuals/03-sight.svg)

*The enlarged sights share a single background. In the game the ring has a radius of 15 in combat and 12.6 in travel.*

| Decision | Other options considered | Why this choice |
| --- | --- | --- |
| Send ultimate windup state in a spare bit. | Infer the skill from the last full meter and watched cooldown. | A connecting guest can see the correct cast even after the meter was spent. It does not enlarge the packet. |
| Draw the alternative models on the same contact rigs. Vesper gains a hooked siphon blade, Rook a furnace press, Sable a three-bore rail. | Three palette swaps, full suit replacements or different hit timing on each model. | The choice is visible in the roster and at play scale. Existing footwork, grips, contact points and faction colours stay consistent. |
| Earn ultimate through actual damage and kills. Keep normal power and its charge available separately. | Recharge on time, pay energy, refill on overkill or spend existing pressure and rail cells. | Active fighting fills a legible meter without rewarding idle waiting. An ultimate can rescue a player during an ordinary cooldown. |
| Unlock each complete second kit at 100, independent mobility at 250, then independent ultimate at 500 Renown. | Offer free mixing at the start, stop at two kits, lock individual slots behind unrelated feats, or raise base stats. | The first kits teach a coherent style. Early automated runs outlasted all named ranks. Later milestones open eight combinations per diver without permanent stat inflation. |
| Show locked weapons in the live loadout preview and mark a preview separately from equipped gear. Remember each diver's selected combination. | Hide locked kit effects, open a separate shop, or always reset the rifle, blade or hammer on return. | Players can see the target of a partial run and return to the same build on a later launch. |
| Give each diver a personal set of five evolving rank insignia and titles, then keep numbering ranks. | Use a common XP number or permanently increase base damage. | Awards stay recognizable after both kits are unlocked without separating friends by power. |

## Second pass • Imprints and flow

[![Reclaim as a card with its stat and value, a text-only version and an emblem alone.](visuals/03-imprint.svg)](visuals/03-imprint.svg)

*The large emblem identifies Reclaim. The small cross beside +4 identifies life, and the line below tells you when you get it.*

| Decision | Other options considered | Why this choice |
| --- | --- | --- |
| Pair a custom card emblem with a separate stat glyph, a large value and a short label. Reuse that glyph for the same stat everywhere. | Text paragraphs alone, icon-only mystery cards, a single illustration for every damage effect. | New players can read the meaning. Returning players can compare effects by shape and number. |
| Keep one amber selection border. Use family colour for the card, coral for costs and gold for reward. | Use red for all damage cards or indicate focus only by saturation. | Penalties never rely on colour alone. Warm element effects cannot masquerade as a penalty. |
| Redline is off by default. R or Y reveals the active comparison. While armed, number keys focus and a click or confirm accepts. | Always charge the penalty, auto-arm on hover or let a habitually pressed number take it instantly. | Deliberate consent matters more than one extra key in an optional high-risk choice. A normal number press remains instant. |
| Compute the penalty from the whole hand and avoid cancelling the offered stat. Show the next payout numerically. | Match the penalty to a fixed column, roll a hidden penalty or show only a generic multiplier. | The player sees the actual personal cost, including the adjusted value of healing cards, and the precise rounded reward. |

| Redline off · Install | Redline on · Compare first |
| --- | --- |
| [![Longwave has the amber border. The middle card offers four life per kill and the Redline switch is off.](visuals/03-normal.webp)](visuals/03-normal.webp) | [![Reclaim is focused. Redline adds 35 percent to dash cooldown and raises the next payout from 15 to 23.](visuals/03-redline.webp)](visuals/03-redline.webp) |
| Press **2** to install Reclaim immediately. Its +4 life per kill comes without a penalty. | Press **2** to focus Reclaim. Confirm to accept a 35% longer dash cooldown. The next clear pays 23 Renown instead of 15. |

[![The shortcut would turn a single misplaced keystroke into a district-long handicap.](visuals/03-redline.svg)](visuals/03-redline.svg)

*Study · The shortcut would turn a single misplaced keystroke into a district-long handicap.*

*The [Pump Hall HUD](visuals/03-risk-hud.webp) keeps the accepted cost and the 50% Renown bonus together under the objective.*

| Decision | Other options considered | Why this choice |
| --- | --- | --- |
| Let the title and host open on a random district, any chosen theme or an exact seed. An exact seed fixes the biome. | Require seed memorization or a map playlist that always starts in Salt. | Fresh layouts can start on a chosen map, and the entered seed remains authoritative. |
| Label enemy increases and the next Renown multiplier separately, with carry and expiry on the boss scorecard. | Unlabelled percentages, an automatic transition or a separate post-boss shop. | The decision to take another district is made with the consequences visible. |
| Host controls the next district in a player-hosted run. Any remaining dedicated guest can continue after a short hold. | Unanimous vote, privilege slot zero, automatically close immediately after each boss. | One player leaving cannot block a surviving party. Reconnecting and late joiners keep separate reward receipts. |

## Third pass • World and enemy identity

| Brineworks · Drowned Bell | Glass Reach · Mirror Saint | Iron Wake · Shipbreaker |
| --- | --- | --- |
| [![A narrow red wave surrounds the Bell and the diver on the pump deck](visuals/03-drowned-bell.webp)](visuals/03-drowned-bell.webp) | [![Three red lanes spread out from the crystal-crowned Saint](visuals/03-mirror-saint.webp)](visuals/03-mirror-saint.webp) | [![Five circular press warnings cut across Sable’s radial shot beside the crane](visuals/03-shipbreaker.webp)](visuals/03-shipbreaker.webp) |
| The bell yoke hangs above the diver. Step back in after the red rim passes. | The crystal crown marks the Saint. Look for a gap between the three lanes. | Below the crane, five presses form a line. Dodge across the row to clear it. |

| Decision | Other options considered | Why this choice |
| --- | --- | --- |
| Give each district its own route. Brineworks splits bridges over water, Glass Reach visits a partial ring of collectors, Iron Wake crosses a dismantled keel. | Reroll Salt's route and change only the prop set, or generate an unconstrained maze. | The player reads the next fight differently from a narrow service bridge, a long sightline or a staggered ramp. |
| Show the ecology through reflected light, weather and materials. Use teal water below the deck, grazing violet light on solar mirrors and hot iron with cool steel edges. | A district-wide colour filter, extra global bloom, a literal eclipse floating in view. | A player can recognize the district with the interface hidden. The colours of attacks and warnings survive the change of scene. |
| Keep the Choir's body and reach, then animate three sets of armour and working machinery. Brineworks carries a bell yoke, Glass Reach a crystal crown and Iron Wake a crane. | Palette-only variants or three unrelated monsters with independent rigs. | The shared chassis places the guardians in one world. The equipment gives each a readable silhouette and keeps the contact poses valid. |
| Give each guardian a new opening pattern and regional reinforcements. The Bell sends a wave out from a mark. The Saint splits the floor with a fan. The Shipbreaker drops a transverse line of presses. | Keep the same attacks with different colours, add life only or change every phase at once. | Each new pattern rewards a different answer. Get out and back in, find a gap, or dodge along the line of approach. |
| Keep a small margin above the projected boss crown, limited by where the player would land on screen. | Lock to the arena centre, zoom out for the entire room, shift the health bar each frame. | Nearest threats and the diver's feet stay visible. A deliberately tight zoom can still crop the crown. Reduced motion cancels the adjustment. |
| Key the perimeter and inner timer of enemy circles against friendly fire. Leave the centre of an expanding wave clear. | Dim the entire Furnace ultimate, fill the safe area or hide the timer whenever the main edge survives. | During Meltdown the new impact ring can be read over the flames. Empty ground behind a wave stays walkable. |

[![The Bell’s expanding rim leaves the centre visible. A filled warning would cover ground the wave had already crossed.](visuals/03-wave.svg)](visuals/03-wave.svg)

*Both drawings put the diver in the same spot. Once the wave has passed, the floor inside its rim is open to movement again.*

## Third pass • Build choices and feedback

[![Vesper sweeps the hooked Reaper blade through a group of hounds on a wet deck.](visuals/03-reaper.webp)](visuals/03-reaper.webp)

*One cut can catch several hounds. Reaper heals Vesper once for that swing, however many targets it reaches.*

| Decision | Other options considered | Why this choice |
| --- | --- | --- |
| Vesper's Reaper gives up 20% of the cutter's direct damage to heal once per connected cut. Pair it with a damaging dash and a pulling vortex. | Heal per enemy, lifesteal proportional to total damage, a second burst-only blade. | A packed doorway improves survival without instantly refilling the bar. Inward hooks in the blade trail repeat the idea of drawing life back. |
| Rook's Furnace trades 20% direct damage for ignition, leaves a burning trail and can set a whole area on fire. | Slower hit timing, a heavier single slam, or a direct damage upgrade. | The alternate controls territory. Bulwark keeps the better immediate hit and a ranged line of impacts. |
| Sable's Ambush uses three bores, a trap on departure and a radial escape shot. Assist the centre at close range. Count each struck body once for charge. | Long-range assistance, a second precision carbine, a charge for every pellet. | A close spread rewards taking a risk while preserving the original kit's advantage across open ground. |
| Keep each diver's dodge window across both weapons. Put the variation in damage, movement effects and traps. | Extra charges, a teleport, a longer evade or a separate stamina pool. | Learned dodge timing remains useful when trying a new kit or mixing skills. |

| Sable · Skywire | Sable · Crossfire |
| --- | --- |
| [![Sable fires three parallel beams along the Pump Hall deck](visuals/03-skywire.webp)](visuals/03-skywire.webp) | [![Sable fires outward in every direction among enemies in Glass Reach](visuals/03-crossfire.webp)](visuals/03-crossfire.webp) |
| Three parallel beams reward lining up a crowd in front of Sable. | With enemies on several sides, the radial shot opens a way out. |

| Decision | Other options considered | Why this choice |
| --- | --- | --- |
| Use 15 card emblems, 19 stat and reward symbols and 18 equipment and ability icons. The three open muzzles and the leaning skid distinguish Scatter and Slip at small sizes. | Abbreviations, a shared rifle, icons based only on colour, a larger illustration that squeezes out the number. | Players can learn one shape per stat. The illustration identifies the upgrade, and the symbol next to the number tells you what changes. |
| Each weapon remembers both skill choices. Clicking its body focuses a customizable weapon. The swap controls name the target kit and the resulting skill. Equip commits. | One shared preference per diver, commit every click, reset on weapon switch or use generic Swap labels. | Trying a new mix doesn't erase a familiar setup. The preview and the weapon selected for the next run remain distinguishable. |
| Put both lifetime and current-run Renown on the choice screen. Show the next milestone and the unlocked weapon icon after victory. | Only show progress back at the title, or interrupt the run with a full-screen unlock. | Players can see what they earned and still move straight into the next district with friends. |
| Pressing Tab gives the map the right-hand corner. Hide the ability cluster and the offscreen objective arrow while it is open. | Keep every label visible under a transparent map or pause the whole party. | This clears a collision between rank, sector and weapon labels in the smallest window. |
| Reuse short edits of the game's own weapon sounds. Group the onset of a volley but preserve individual impacts. | A separate launch for every ray, new media for every variation or frame-timed audio layers. | Crossfire stays distinct in a four-player fight without twelve simultaneous shot transients. The gameplay cut carries the actual game mix. |
| Save awards on each clearance and restore only from verified local records. Preserve the latest earned rank after a crash or wipe where the save succeeded. | Save only on leaving the run, require an account, share a single file on the network drive. | Individual progress works offline. Each machine has its own career. There is no cloud sync or saved mid-run checkpoint in this build. |

## Playtest notes

- A [repeatable 768-run comparison](../docs/Playtesting.md#escalation) suggests Sable's long-range kit lives longest under automated control. The alternative was to lower her damage immediately. Keep the current values until people have tried manual aim under pressure.
- Brineworks ended more boss fights in defeat than the other districts in that study. The alternative was to reduce the Bell's new wave damage. Its shared Arc attack accounts for many of the deaths, so test recognition and positioning first.
- The original gameplay capture uses the real solo pilot, in-game capture controls and the game's stereo mix. [Redline](visuals/03-redline.webp) and [loadout](visuals/03-mixed.webp) captures use an isolated test career.
