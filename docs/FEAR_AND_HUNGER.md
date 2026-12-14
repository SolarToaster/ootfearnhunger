# Fear & Hunger mod: handoff notes

A Fear & Hunger-inspired total gameplay mod for Ocarina of Time, built as a fork of Ship of Harkinian on the
`feature/left-arm-test` branch. Fights become turn-based battles in a dark arena around Link, with limb damage,
severing, real-time defence against enemy attacks, and harsher survival. The author tests every change in game
on Windows; there are automated tests for the battle rules only.

Enemy and boss data is being planned in a spreadsheet (Enemies, Parts, Attacks and Gear tabs):
https://claude.ai/artifact/BjcPLw9XDRVNMkcSkX2o69. The code does not read it; values are copied in by hand.

## Working on it

- Follow `AGENTS.md`: clang-format 14 exactly, `scripts/check-whitespace.sh`, GameInteractor hooks
  (`COND_HOOK`, `COND_VB_SHOULD`, `RegisterShipInitFunc`) rather than logic in `z_*.c`, no ROM help.
- The author builds with `build-fearhunger.bat` on his PC (not in the repo). The exe ends up in
  `x64\Release\soh.exe`, with `soh.o2r` copied over from `build\x64\soh\`.
- The Windows CI build treats warnings as errors. The usual offenders are C4267 (`size_t` to `int`) and C4244
  (`int` or `double` to `float`), so cast explicitly.
- `OPEN_DISPS`/`CLOSE_DISPS` code must be at global scope, not inside a C++ namespace, or it fails to link.
  The arena files close the namespace and use `using namespace` for their drawing code.
- Decomp functions the mod calls are declared in an `extern "C"` block at the top of the file that uses them,
  for example `func_80838940` (start a jump) and `func_80839F90` (back to standing) from `z_player.c`.
- In-game test keys, holding L:
  - D-pad Up turns the mod on or off.
  - D-pad Down spawns a Stalfos.
  - D-pad Left cuts off or restores Link's left arm.
  - D-pad Right restores limbs and hearts.
- The mod only runs for adult Link, and is skipped in randomizer saves where noted.

## Files (`soh/soh/Enhancements/FearAndHunger/`)

| File | What it does |
| --- | --- |
| `CombatLogic.h/.cpp` | The battle rules as plain C++ with no game code. `Battle` is a state machine stepped once per frame with an `Input` and returning a `StepResult` (sound, event, damage). Also holds `Body` (Link's limbs), `Loadout`, `EnemyStats` and `Foe`. |
| `Combat.cpp/.h` | Connects the rules to the game: starts fights, builds the loadout from the save, reads input, plays sounds, spends ammo and magic, applies damage, and hosts the battle window. |
| `Arena.h/.cpp` | Everything seen in a fight: the zoom-in, the dark drum arena and fog, the camera, posing Link and the enemies, attack, hurt and death animations, part glow, Z-target reticles, the real-time defence, and hiding the HUD. |
| `CombatWindow.cpp` | The battle screen in ImGui, laid out from the author's mockup: party with hearts and magic meter on the left, enemies on the right, the command box, the minigame box (skill timing, Flurry, energy-ball rally), the dialogue and the log. Optional panel art goes in `textures/fearhunger/battle_*`. |
| `Enemies.h/.cpp` | The table of fightable enemies (`EnemyDef`): actor, stats, animations, hit frame, sounds, part limbs, speed, how its attacks can be stopped, and lock-on height. `RegisterEnemy` adds custom enemies. Skulltulas are left out on purpose. |
| `BattleMusic.cpp/.h` | Battle and boss music on the sub BGM player while the main track is muted. Custom tracks go under `custom/music` in a folder whose path contains `/battle/` or `/boss/`. |
| `Graveyard.cpp/.h` | Enemies killed in battle stay dead until the next day; bosses are skipped. In memory only, not saved. |
| `Loot.cpp` | Random crate loot (gear is rare: swords, shields, tunics, boots, gauntlets) and Deku Sticks from grass, bushes and pots. Off in randomizer. |
| `AnimationBrowser.h/.cpp` | Dev Tools > Link Animations: lists every `gPlayerAnim_` in the archive and plays the chosen one on Link with frame controls. |

Changes outside this folder:
- `GIVanillaBehavior.h` adds two VBs: `VB_DRAW_SKELETON_LIMB` and `VB_PLAY_LOW_HEALTH_ALARM`.
- `z_skelanime.c` wraps every limb `gSPDisplayList` in `VB_DRAW_SKELETON_LIMB`.
- `z_lifemeter.c` wraps the low health alarm, which plays quieter.
- `SohGui.cpp` and `SohMenuDevTools.cpp` register the battle and animation windows.

## How a fight works

1. **Starting.** A fight starts only on contact; walking near an enemy does nothing.
   - If an enemy hits Link, or its projectile does, the enemy side moves first.
   - If Link hits an enemy with his sword, an arrow or anything else, Link moves first. A jump attack counts,
     and the fight is then held on the ground below.
   - If they just bump into each other, speed decides who moves first.
   - The hit that starts a fight does no damage. Nearby enemies in sight join, up to 4.
   - Bosses would start as soon as their intro is over (`EnemyDef::introOver`), but no boss is registered yet.

   This is `WatchForHits` and `LookForBoss` in `Combat.cpp`.
2. **The arena.** A blurred zoom, the enemy lock-on sound, then a dark drum around the ground Link stood on,
   with black fog and dimmed lights. Battle music starts, and the HUD is hidden in favour of the battle screen.
3. **Turns.**
   - Link's menu has Attack, Guard, Skills, Items and Flee.
   - Attack covers the weapons, Deku Sticks (which can break) and the Bow, which uses arrows and has an
     elemental arrow dropdown.
   - Skills are Jump Slash, Shield Bash, Flurry (once a fight) and Magic (Din's, Nayru's, Farore's).
   - Items are tools (Bombs, Bombchus, Nuts, Boomerang, Hookshot) and bottles.
   - Link then picks an enemy, then a part. Parts are body, head, weapon arm and legs.
   - Enemies have a speed of about 10, varying by up to 3 each fight; Link's is 10. Faster enemies act before
     Link each round, and the intent text says "before you".
4. **Enemy attacks: the real-time defence.**
   - Link gets his real controls back, locked on to the attacker, with an over-the-shoulder camera, and can
     move up to 160 units from his spot.
   - A with a direction sidehops or backflips. Forward or neutral A is a forward jump instead of a roll or a
     jump attack. B, Z and the C buttons are off.
   - R blocks for half damage, or none if Link chose Guard. A press within 6 frames before the shield is
     struck counters: no damage, and a slash back.
   - The enemy's swing is a real collider (`ColliderJntSph`) along its weapon limbs, or its head or body, so it
     has to actually touch Link.
   - The weapon glints as the swing commits:
     - White: block or dodge.
     - Gold: keeps tracking Link, so block it.
     - Blue: breaks through guards, so dodge it.
   - The arena reports `Defense::HIT`, `BLOCKED`, `COUNTERED` or `DODGED` back to the battle. A swing that
     touches nothing by `MissFrame()` is a dodge.
5. **Limbs.**
   - Link's arms can be severed. He fights with whatever is left, down to a kick or a headbutt.
   - His legs are never lost. At 50 HP or less a leg is injured, and at 20 or less it is crippled. That lowers
     his speed and his chance to flee, slows his running outside fights, and a crippled leg blocks Jump Slash.
   - Enemy parts have their own HP. A severed arm removes attacks, and broken legs stagger the enemy and raise
     the head hit chance.
6. **Floating enemies** (`EnemyStats::floating`, meant for Phantom Ganon):
   - They can't be reached in melee; the bow, tools and magic still work.
   - Their attack is an energy-ball rally: press A, then B, then A as the ball arrives each time. It gets
     faster, and needs more returns, as their HP drops.
   - Winning the rally grounds them for a turn and does 20 damage.
7. **The end.** On a win, enemies play their death animation and puff away, and stay dead until the next day.
   On a flee, Link gets a short cooldown before another fight can start.

## Untested in game (check these first)

The real-time defence was the last change and has not been played yet:
- **Stick directions:** pushing up should move Link toward the enemy. If the controls feel rotated, the
  player is reading input relative to the old main camera rather than the arena camera.
- **Reach:** whether sword swings reach Link from 60 units (`MELEE_DISTANCE`). Biters close to 25. The hit
  spheres are 16 for weapons and 28 for bodies, in `SubmitStrike`.
- **Forward jump:** its height and distance (`ForwardJump`).
- **Glint timing:** whether the glint and the blow line up with each enemy's real hit frame
  (`EnemyDef::hitFrame`).
- **Lock-on heights and Moblin limbs:** lock-on heights for Moblin, Iron Knuckle, Deku Baba and Keese are
  guesses, and so are the Moblin part limb numbers. Tektite, Keese and Octorok have no part limbs mapped.

## Open work

- **Octorok rock spit:** the Octorok needs a real rock projectile in its attack. For now its hit comes from its
  snout and will likely always miss.
- **Bosses:** Gohma, King Dodongo, Phantom Ganon and his horse, and Morpha. Each needs an `EnemyDef` with an
  `introOver` check (the boss intro event flag). Phantom Ganon needs `floating` set and the horse as a separate
  enemy. Their parts and ideas are on the sheet's Parts tab.
- **Dinolfos:** a second sword on its left hand, and mirrored attacks (Off-hand slash, Twin Flurry). These are
  on the sheet but not built. Mirroring means swapping each left and right limb's rotation after the
  animation updates.
- **Stalfos shield arm:** it blocks 30% of attacks and parries 10%. On the sheet, not built.
- **Multiple parts and attacks per enemy** from the spreadsheet. Right now each enemy has one attack.
- **Pause menu:** a redesign from the mockups, with a bottom bar of Equip, Status, Map and Quit. Equip has
  Zelda-style dropdowns for Sword, Shield, Tunic, Gloves and Boots. Status shows Link's figure with limb
  health, status effects, health, hunger and sanity, and quick switching between party members.
- **Survival:** party members, hunger, and sanity.
- **Smaller items:**
  - Show the Deku Stick model when Link swings one.
  - Possibly save the graveyard to the save file.
  - Custom levels.
- **Tests:** the battle rules have a standalone test that is not in the repo yet. It is worth adding one that
  builds `CombatLogic.cpp` on its own and runs random battles to make sure none get stuck.
