# Changelog

Version entries describe the implemented prototype and its recorded validation. Dates below follow the project development notes. New versions must update this file and both README language versions in the same change.

## Unreleased

### Portability and tooling

- Added UE 4.27.2 auto-detection (`Resolve-UE4Root`) to `Tools/BuildProject.ps1`, `Tools/PlayPrototype.ps1`, `Tools/TestPrototype.ps1` and `Tools/CompareRuins.ps1` so `-EngineRoot` is optional.
- Removed machine-specific VS 2019 / Windows SDK pins from `Source/AshenRift.Target.cs` and `Source/AshenRiftEditor.Target.cs`, and removed the project-local `[InstalledDerivedDataBackendGraph]` override from `Config/DefaultEngine.ini`.
- Replaced hardcoded local developer paths in `Docs/04_CPP_Blueprint_Integration.md` with generic placeholders and updated both README launch examples.
- Aligned `README.md` and `README.zh-CN.md` with the unpinned build targets and prebuilt submission archive workflow, replaced remaining local engine paths in `Data/AudioSource/README.md` and `Docs/27_Warden_Telegraphs.md`, and recorded v0.47 regression validation in `CHANGELOG.md`.

### Screenshot repairs

- Replaced eleven documentation PNGs with opaque copies of their original Unreal Engine frames. The full scene is visible on GitHub, including the Classic camp and dungeon, the Ember Altar warning and the infirmary treatment table. All screenshot paths and original RGB values are preserved.

### Documentation and repository preparation

- Recorded the requirement to publish each completed project update and its changelog together on GitHub and verify the remote result.

- Aligned the Chinese README with the English README as complete translations, including matching sections, tables, code examples, screenshots and links.
- Added combat and camp screenshots with Chinese captions to `README.zh-CN.md`.
- Added an English GitHub README and preserved the Chinese instructions as `README.zh-CN.md`.
- Added repository screenshots under `Docs/Images` so they are available without the ignored `Saved` directory.
- Added this changelog and project instructions requiring README and changelog updates for every version change.
- Added the canonical GitHub repository link and clone instructions for `Aprine/Ashen-Rift-The-Lost-Frontier`.
- Excluded generated build output, caches, player saves, installers, backups and local environment files from repository uploads.

## 0.47 — 2026-12-01

### Changed

- Integrated manually placed invisible collision barriers in Dungeons 1–3 and the Warden arena to block falls into the void.
- Integrated surrounding geometry and lighting edits and four additional trees in town.

### Validation

- Passed all 29 Core and Integration automated regressions via `Tools/TestPrototype.ps1` (plus `AshenRift.Balance.Ruins`, 30/30 passing with 0 failures) after the v0.47 map updates.

## 0.46 — 2026-12-01

### Added

- Placed purple staircase passages on the authored dungeon landings. They take players from Dungeon 1 to Dungeon 2, from Dungeon 2 to Dungeon 3, and from Dungeon 3 to the Warden arena.
- Floor travel carries the same expedition's loot, inventory, equipped items, health, mana, attack upgrades and cooldowns. Extraction remains the point where loot enters the stash.

### Changed

- Integrated the hand-edited door frames, furniture and lighting from the three authored dungeons, the shop and the Warden arena. Removed the placeholder cube that blocked the Dungeon 1 stair doorway.

### Validation

- The Windows Development build passed seven cooked expedition suites. The expedition suite follows all three staircase passages and checks navigation to each landing, carried resources, entry to the Warden arena and one-time banking at extraction.

## 0.45 — 2026-12-01

### Changed

- Moved the Dungeon 1 trade interaction to the long table with bottles and added a painted wooden 商店 sign above it.

### Validation

- Rendered the sign in Unreal's off-screen mode and verified its text orientation. The expedition integration test reached the relocated counter, opened the shop and returned through extraction.
- The Windows Development build passed all seven cooked expedition suites.

## 0.44 — 2026-11-30

### Changed

- Removed decorative wooden door leaves and their invisible blockers from Dungeons 1–3 and the Classic Frontier Dungeon. Replaced two combined door-and-frame meshes in the Dungeon 3 shop with open frames.
- The map setup scripts remove these leaves when processing imported levels. Authored and generated room connections use open frames.

### Validation

- Audited all 14 map assets and found no remaining decorative leaf placements or references to closed wooden door meshes. The Classic Frontier Dungeon navigation test passed.
- The Windows staged build passed all seven cooked expedition suites, including shop travel, extraction, line of sight and doorway dodging.

## 0.43 — 2026-11-30

### Fixed

- Moved Dungeon 1's angled wooden door leaf beside its arch and fitted collision to the wood while keeping the opening clear.
- Added collision to generated doorway beams so the shoulder camera retracts under the beam. Both player classes can dodge through the opening.
- The Warden follows a partial navigation route as far as it can safely walk toward the player when an obstruction cuts off the full route.

### Validation

- UE4.27.2 Editor and Windows Game builds passed. The Windows staged build passed seven cooked expedition suites, covering authored dungeons, random expeditions, line of sight, doorway dodging and Warden pursuit.

## 0.42 — 2026-11-30

### Fixed

- Enemy nameplates and the Warden HUD check camera framing and world occlusion before displaying health.
- Eight upright wooden leaves in Dungeons 2 and 3 sit beside their arches with fitted collision for characters, camera and projectiles.
- The Warden tracks the player after taking damage, including hits from beyond its usual detection range.

### Validation

- UE4.27.2 Editor, Game and Blueprint builds passed. The final Windows staged executable passed all six cooked expedition suites.
- Random Expedition seed 7869 at tier 3 verified Dungeon 2 door clearance, guard and Warden health bar occlusion, a shot stopped by cover, and a valid Mage hit followed by the Warden's pursuit. The three authored dungeons still passed the return and extraction checks.

## 0.41 — 2026-11-30

### Fixed

- The infirmary medicine table, beds, shelf and keg now block players and retract the camera on contact. Treatment remains available from the side of the table.
- Full-size furniture in generated rooms uses collision boxes aligned to the meshes and their rotations.
- The generated trader can be reached across its counter. The counter continues to block movement and the camera.

### Validation

- UE4.27.2 Editor, Game and Blueprint builds passed. Five editor integration tests and five tests against the staged Windows executable passed.
- The infirmary test verified that swept character movement stops at the medicine table, the live camera retracts at the table, nearby furniture blocks both collision channels, and both classes can purchase treatment. An off-screen frame verified the normal interaction view.

## 0.40 — 2026-11-30

### Fixed

- UE4 Launch On now cooks the three authored dungeons, Random Ruins, and the shop and boss sublevels when launched from the town. Camp departure works with a single explicit starting map.
- If a dungeon package is missing from the running build, the camp message identifies missing cooked content and the game log names the package.
- Dungeon 3 and Random Ruins retain their navigation bounds in Windows builds. The affected volumes store a box in their cooked collision data so runtime navigation can rebuild the paths after loading.

### Validation

- UE4.27.2 Development Editor and Game builds passed. A Windows cook requested only `Map_Hub` and produced all seven required map packages with zero errors or warnings.
- `Tools/TestCookedExpeditions.ps1` ran three end-to-end tests against the Windows staged executable. They exercised Dungeon 1, 2 and 3, Random Expedition and Random Ruins, including the streamed shop and boss rooms, extraction, and return to town.

## 0.39 — 2026-11-30

### Fixed

- The play interface waits for a possessed character and leaves viewport input alone during simulation. The title becomes interactive once the player has control.
- Selecting an existing or empty save slot from a viewport camera start now moves the character to camp and opens expedition preparation.

### Validation

- The UE4.27.2 Development Editor build, project Blueprint compilation and all 28 automated regressions passed. The tests covered simulation and possession transitions, title controls, and both existing and empty save slots. The installed editor module also passed the off-screen title and save-slot test from the main project directory.

## 0.38 — 2026-11-30

### Added

- A full-screen single-player title interface uses original Ashen Rift fortress art and links to the save picker, title settings, the expedition guide and quit. [Title screen](Docs/43_Title_Menu.md)
- Class selection is in camp preparation after loading a save. Title settings reuse the existing volume controls and local preferences.

### Validation

- The UE4.27.2 Development Editor build, Blueprint compilation and all 28 final automated regressions passed. A profile recovery assertion that failed in the initial parallel run passed on the isolated reruns.
- The title test exercised keyboard shortcuts, settings and guide navigation, both save picker entries, and gameplay input isolation. The title and guide were captured as full 1600 × 900 off-screen frames.

## 0.37 — 2026-11-30

### Added

- After the first saved extraction, a settlement action opens camp preparation. The guide shows the deposited loot, currently affordable supplies, planned carry and next expedition tier. [First return guide](Docs/42_First_Return_Guide.md)
- Each save slot retains its first extraction report until the player completes the camp guide. Pending save failures label loot as awaiting deposit and offer a save retry.

### Validation

- The UE4.27.2 Development Editor build, Blueprint compilation and all 28 automated regressions passed.
- The Random Ruins guide test blocked the first settlement write, retried it, crossed back into town, bought and prepared a potion, switched tiers and deployed the next run. The settlement and camp were captured as full 1600 × 900 off-screen frames.

## 0.36 — 2026-11-30

### Added

- The title screen offers three local profiles with play time, last save, banked currencies and unlocked difficulty. Profiles can be created, resumed or deleted with confirmation. [Save slots](Docs/41_Save_Slots.md)
- The original profile and backup remain in slot 1. Each slot keeps separate progression and a recovery backup. Returning to the title from camp checkpoints play time before switching profiles.

### Validation

- The UE4.27.2 Development Editor build, Blueprint compilation and all 28 automated regressions passed.
- The isolated save-slot test checked legacy progress, elapsed time, extraction and death, same-slot backup recovery, deletion and clean reuse. The save picker and confirmation were captured as full 1600 × 900 off-screen frames.

## 0.35 — 2026-11-30

### Added

- An original 24-second Ashen Warden battle theme fades in on engagement and fades out when the fight ends or the player breaks contact. [Boss score and warning mix](Docs/40_Warden_Battle_Audio.md)
- The Warden's slam, sweep and punch warnings play on a dedicated centred voice and temporarily lower the battle theme and dungeon ambience. The sweep's rising tone is more prominent when other effects overlap.

### Validation

- The UE4.27.2 Development Editor build, Blueprint compilation and all 27 automated regressions passed.
- At 25% effects and 65% ambience, the offline stereo mix matched all three warning waveforms in order with melee, casting and hit sounds present. The Warden test also verified disengagement, re-engagement, master mute and the return to dungeon ambience after victory.

## 0.34 — 2026-11-29

### Added

- Original stereo ambience for town and the dungeon, with a gentler ambience level during the extraction countdown. [Audio atmosphere](Docs/39_Soundscape_and_Audio_Settings.md)
- The main and pause menus expose a master toggle and separate sliders for ambience and combat/interface sounds. The two levels and master toggle are saved locally.

### Validation

- The UE4.27.2 Development Editor build, Blueprint compilation and all 26 automated regressions passed.
- The offline UE4 audio renderer recorded both stereo loops and verified the map transition, volume controls, master mute, extraction ducking and recovery after cancelling. The rendered settings screenshot is a full 1600 × 900 RGB frame.

## 0.33 — 2026-11-29

### Added

- The town preparation panel spends banked gold on healing potions, the current class's weapon and leather armor. The stash and carry columns show the purchase and preparation separately. [Town supply shop](Docs/38_Town_Supply_Shop.md)
- The save commits the gold debit and stash credit together. The panel locks purchases when funds, class or stash quantity make an item unavailable.

### Validation

- All 25 automated regressions passed. The town shop test verifies both classes, a blocked save and retry, and purchased equipment through a successful extraction and a death.
- The UE4.27.2 Development Editor build and Blueprint compilation passed. The shop also passed the rendered test with a complete 1600 × 900 off-screen screenshot.

## 0.32 — 2026-11-29

### Changed

- The Random Ruins map names the optional Warden's Runic Charm and updates the line after the boss falls. The gold portal continues to show its separate seal and rune bonus.
- Added `CompareRuins.ps1 -WardenComparison` to compare direct blue extraction with a Warden clear and gold extraction. Both routes collect loot by proximity. The comparison records the Warden leg, potion costs and the actual banked charm and bonus. [Route comparison](Docs/37_Ruins_Warden_Route_Comparison.md)

### Fixed

- The sampler follows drops from the defeated Warden across room boundaries and verifies that the additional Runic Charm reached the stash.

### Validation

- All 16 benchmark runs extracted across both classes, seeds 9 and 28, and tiers 1 and 3. Warden-to-gold runs took 31.07–46.04 seconds longer than their blue counterparts, and the Warden reward and portal bonus reached the stash in all eight gold runs.
- All 24 automated regressions passed, alongside the UE4.27.2 Development Editor build and Blueprint compilation. The rendered route-map test verified the Warden line and produced a complete 1600 × 900 screenshot.

## 0.31 — 2026-11-29

### Changed

- The Warden's boss panel counts down to impact and updates its instruction when the player steps beyond the ground marking.
- The ground slam now resolves on the Warden's attack update, which also clears its telegraph and HUD countdown. [Dual-class timing checks](Docs/36_Warden_Combat_Timing.md)

### Validation

- The Warden timing suite checks 28 cases across Warrior and Mage, covering the rim, the sides of both melee sectors, early and timed dodges, and damage and cleanup on the impact update.
- All 24 automated regressions passed, alongside the UE4.27.2 Development Editor build and Blueprint compilation. The rendered run shows all three warnings and the updated boss panel.

## 0.30 — 2026-11-29

### Changed

- The Ember Altar has a fixed red toothed rim at its damage boundary and a separate filling countdown ring. A final cue and expanding wave mark the release.
- The live HUD tells players whether they are inside or outside the rim, and keeps the countdown visible when nearby prompts compete for space. [Ember Altar feedback](Docs/35_Ember_Altar_Feedback.md)

### Validation

- All 23 automated regression cases passed. The Altar case verified locations 3 cm inside and outside the rim, overlapping warnings, visual cleanup, all three tiers, and extraction payout.
- The UE4.27.2 Development Editor build and Blueprint compilation passed. Two opaque 1600 × 900 screenshots show the simultaneous warnings and the release.

## 0.29 — 2026-11-29

### Changed

- Hexers show a staff charge and a lane of amber floor chevrons along their locked shot. The lane stops at cover and clears on release or death. Each caster's label shows when it is aiming.
- Hexer bolts have a pointed orange core, short trail and orange contact sparks. The original launch direction, damage and hit volume are preserved. [Hexer attack warning and gameplay screenshots](Docs/34_Hexer_Attack_Warning.md)

### Validation

- All 23 automated regression cases passed. Checks cover dodging a locked shot, clipping the warning at cover, and clearing it on defeat.
- The UE4.27.2 Development Editor build and Blueprint compilation passed. Two opaque 1600 × 900 gameplay screenshots show the warning and opposing spells with multiple enemies in view.

## 0.28 — 2026-11-29

### Changed

- Mage basic attacks now use cyan charge, projectile and contact effects. Arcane Burst has a violet sigil, orbiting energy, twin trails and a ground ring that expands after impact.
- Charge visuals follow animation progress and clear on interruption. Visual meshes have no collision. The spell still resolves through the existing projectile and cover checks. [Mage spell effects](Docs/33_Mage_Spell_Effects.md)

### Validation

- All 22 automated regression cases passed. The Mage-specific case verifies interrupted casts, the original hit volumes, single-target and area damage, and cleanup. The cover regression passed.
- The UE4.27.2 Development Editor build and Blueprint compilation passed. Rendered and inspected four opaque 1600 × 900 gameplay screenshots.

## 0.27 — 2026-11-29

### Changed

- The route map shows carried runes. The infirmary preview indicates full health, insufficient gold, or how much health the treatment would restore.
- The Ruins comparison tool can sample infirmary detours and use normal proximity pickups. It records treatment, health at settlement, spending and banked potions. [Tier 2 and tier 3 route comparison](Docs/32_Ruins_High_Tier_Routes.md)

### Validation

- All 24 tier-two and tier-three comparison runs extracted. The two-seed sample covers both classes, direct blue exits, infirmary detours with two potion policies and reliquary detours through the Ember Altar.
- All 21 automated regression cases passed. Compiled the UE4.27.2 Development Editor target and verified the route map in a rendered run. Added a complete opaque screenshot to the comparison notes.

## 0.26 — 2026-11-29

### Added

- The Random Ruins infirmary has an optional one-use treatment table alongside its free potion chest. Pay 12 run gold to restore up to 40 missing health. Full health and insufficient funds leave the offer available.
- The route map shows the price, healing limit and whether the station has been used. The HUD previews the useful healing, and settlement records the fee as run spending. [Infirmary treatment](Docs/31_Ruins_Infirmary_Treatment.md)

### Validation

- All 21 automated cases passed. The infirmary test covers both classes, full health, insufficient gold, floor separation, single-use payment, free potions and the saved extraction result.
- The UE4.27.2 Development Editor build and Blueprint compilation passed. Rendered checks included the treatment prompt and route map.

## 0.25 — 2026-11-29

### Added

- The Random Ruins reliquary has an optional Ember Altar after its guarded chest. The floor ring and HUD warn for two seconds. Surviving in the ring when it resolves grants 1, 2 or 3 extra runes at tiers 1, 2 or 3. Walking out gives up that attempt, and a timed dodge can avoid the hit.
- The route map previews the altar's damage and reward. The bonus is run currency and enters the permanent bank only on successful extraction. [Ember Altar notes](Docs/30_Ruins_Ember_Altar.md)

### Validation

- All 20 automated cases passed. The new integration test covers leaving the circle, a Warrior surviving the hit, a Mage dodging it, one-time payout, extraction and a fatal impact. Development Editor and Blueprint compilation passed.
- Four seed-2 tier-one runs completed. Both classes banked 22 more gold and 3 more runes on the detour, with about 18–19 additional seconds. Documented the comparison and rendered screenshots.

## 0.24 — 2026-11-29

### Added

- Random Ruins adds one optional room each run. The path from the shop leads to an abandoned infirmary with two potions, or the path from the storeroom leads to a reliquary where a Hexer guards two runes.
- The entrance combat hall uses one of three seeded arrangements with different cover and enemy starting positions. The entrance Hexer keeps its guaranteed rune.
- The route map names the combat hall and shows the side room's reward, guard and claim status. Click its node to track the chest on the HUD. [Side-room notes](Docs/29_Ruins_Side_Rooms.md)

### Validation

- All 19 automated regression cases passed. Checked structural reproducibility across 128 seeds and completed Random Ruins runs on seeds 2, 9 and 12, covering both side rooms and all three halls.
- The UE4.27.2 Development Editor build and Blueprint compilation passed. Inspected complete 1600 × 900 rendered route maps for both side rooms and included them in the development notes.

## 0.23 — 2026-11-29

### Fixed

- Staged and flushed permanent profile writes before replacing the main file. The game keeps the previous valid save and falls back to it if the main file is missing or invalid. Existing UE4.27 saves use the same profile format.
- Mage projectiles sweep from the caster so nearby cover blocks both bolts and Arcane Burst.
- The Ashen Warden's ground slam uses the same tier multiplier as its other attacks. In Random Ruins, the unmitigated slam deals 25 damage at tier 1 and 29 at tier 3.
- Both extraction portals use the player's foot height as well as horizontal distance when starting and continuing a channel.

### Validation

- All 19 automated cases passed. The new profile test covers legacy saves, a blocked replacement, retry, and recovery from a truncated or missing primary file. The new gameplay test covers both Mage spells at a wall, damage at tiers 1 and 3, and starting and continuing extraction across floors.
- The gameplay edge test also passed with rendering enabled. Windows Development Editor and Game builds and Blueprint compilation passed.

## 0.22 — 2026-11-29

### Added

- Added a first-expedition guide to Random Ruins. A completed dodge and a successful world pickup unlock the blue portal suggestion on the HUD. Both actions count in either order.
- Completing the three objectives and saving a real portal extraction records guide completion with the loot in the existing profile. Players can still choose either exit or extract before finishing the guide. Death preserves no partial guide progress.
- The camp labels the guided departure, and the results screen confirms completion. [First-expedition notes](Docs/28_First_Ruins_Guide.md)

### Validation

- Passed all 17 regression cases. Tested the full guide on Ruins seeds 9 and 28, including an interrupted portal, death and retry, a disk reload after successful extraction, and a subsequent run without the guide.
- Windows Development Editor and Game builds, Blueprint compilation, and the seven-map WindowsNoEditor cook passed. Added three full 1920 × 1080 UE4 captures to the guide.

## 0.21 — 2026-11-29

### Added

- Added three in-world warnings for the Ashen Warden. The ground slam locks a red circle to the target's position, the axe sweep marks a wide gold sector, and the close-range punch marks a narrow violet sector. Each move has its own sound and a Chinese Boss bar prompt.
- The moving inner edge reaches the end of the warning at impact. The Warden's contact poses are timed to each move, and each melee hit checks the marked angle and radius. See the [Warden combat notes](Docs/27_Warden_Telegraphs.md).

### Validation

- All 16 regressions passed. Rendered Random Ruins sessions covered the three attacks with both classes, including a reduced-exposure pass and mixer recordings containing all three warning cues.
- Windows Development Editor and Game builds, Blueprint compilation, and the seven-map WindowsNoEditor cook passed. The cook included the warning material and all three sound assets.
- Added three 1920 × 1080 in-game captures to the Warden combat notes.

## 0.20 — 2026-11-28

### Added

- Replaced the Raider, Hexer and Sentinel mannequins with KayKit Skeleton Minion, Mage and Warrior models, equipped with a bone axe, a staff and a sword with shield respectively.
- Built a distinct Ashen Warden from the KayKit Skeleton Rogue, with a dark hood and cape, three crown points, emissive eyes and an oversized axe.
- Imported a shared skeleton and 12 clips, covering idle, walking, role-specific attacks, hit reactions and separate enemy and Warden deaths. The Warden's close strike now uses a punch animation and matching HUD copy.
- Added the Blender export and UE4 import scripts and documented their [source and asset workflow](Docs/26_Enemy_Appearance.md).

### Documentation

- Added complete in-engine screenshots of the three-enemy lineup and the Warden to the bilingual README and appearance notes.
- Retook the Dungeon 1 screenshot at 1920 × 1080 with the current Warrior, the shop counter and the blue extraction portal in frame. Updated both README captions and the expedition notes.
- Removed two unreferenced prototype screenshots and the old Dungeon 2 placeholder Warden image. The expedition notes link to the current [Warden appearance](Docs/26_Enemy_Appearance.md).

### Validation

- Passed all 16 regression tests, including the four enemy models, moving shield, hit reactions, windup cancellation, fall animations, drops and extraction.
- Built the Windows Development Editor and Game targets, compiled the project Blueprints, and cooked seven maps for WindowsNoEditor with all 22 new enemy packages.

## 0.19 — 2026-11-28

### Changed

- Random Ruins now scales enemy health by +0% / +15% / +30% and damage by +0% / +8% / +16% across tiers one to three. The town preparation panel previews Ruins scaling and the gold portal reward separately.
- The entrance Hexer drops a rune that can be banked via either portal. Gold extraction adds another 2 / 3 / 4 runes by tier.

### Validation

- Ran 12 paired route cases before and after tuning on seed 9 and four additional tier-three cases on seed 28. All 28 runs extracted successfully. The [balance notes](Docs/25_Ruins_Balance.md) record time, health loss, potions, and banked gold, runes and gear.
- Passed all 16 regression tests, the rendered Random Ruins test, Development Editor and Game builds, Blueprint compilation and the seven-map WindowsNoEditor cook.

## 0.18 — 2026-11-28

### Added

- Added ground dodging for both classes on either Shift key, with camera-relative input, collision-aware travel, a 0.18-second immunity window and a 0.95-second cooldown.
- Dodging cancels attacks before contact and spells before release. The HUD shows dodge readiness and recovery. Leaving either extraction portal during a dodge cancels its channel.

### Fixed

- Stop dodge travel when the run enters settlement. The AshenRift module builds translation units independently to avoid UE4 unity-build symbol collisions on Windows.

### Validation

- Passed all 16 regression tests on the final build. Both classes dodged each of the Warden's three moves in the generated Ruins. Tested wall collision, paused timing, attack cancellation and both extraction portals. The rendered test, standard Editor and Game builds, Blueprint compilation and the seven-map WindowsNoEditor cook passed. See the [directional dodge notes](Docs/24_Directional_Dodge.md).

## 0.17 — 2026-11-28

### Added

- Integrated byimy's Knight and Mage models with class-specific movement, jump, attack, spell, hit and death clips. Player attacks resolve at the relevant point in the clip.
- Added distinct attacks for the Raider, Hexer, Sentinel and Ashen Warden, including the Warden's sweep, elbow strike and ground slam. Enemy death animations play after drops become available.

### Fixed

- Room clearance, the guarded chest, the route board and the Boss HUD now respond to death immediately while the fall animation plays.

### Documentation

- Replaced both combat screenshots with 1920 × 1080 UE4 gameplay captures that show the full Warrior and Mage, their weapons, and the hit or spell in frame.

### Validation

- Passed all 15 regression tests. The player and enemy combat suites also passed with real rendering. All 36 imported Unreal packages were verified in the WindowsNoEditor cook. Development Editor and Game builds, Blueprint compilation and the seven-map cook passed. See the [integration notes and screenshots](Docs/23_Character_Combat_Integration.md).

## 0.16 — 2026-11-27

### Added

- Added a ninth generated room in Random Ruins with a guarded gold extraction portal. Defeating the elite unseals it, and the Ashen Warden can be bypassed en route. The blue portal remains a three-second extraction choice.
- An uninterrupted five-second gold channel banks 2, 3 or 4 bonus runes at tiers 1, 2 or 3. The route map shows both exits, their conditions and the potential payout. The results screen shows the bonus separately.

### Validation

- Passed all 15 regression tests. Checked 128 seeded layouts and ran both extraction routes in UE4 with seeds 9 and 28, including channel interruptions, a fatal hit and saved rune totals. Development Editor and Game builds, Blueprint compilation and the seven-map WindowsNoEditor cook passed. See the [deep extraction notes](Docs/22_Deep_Extraction.md) for a gameplay screenshot.

## 0.15 — 2026-11-26

### Added

- Added Random Ruins as a standalone mode from the town preparation panel, with eight seeded rooms, a merchant, a guarded storeroom and timed extraction.
- Added an optional Ashen Warden encounter off the elite room. The Warden drops a guaranteed Runic Charm, and the route map shows the encounter and surviving enemies.
- Random Ruins shares the three difficulty tiers and settlement rules with Random Expedition. Extracting at the highest unlocked tier unlocks the next one.

### Validation

- Passed all 15 regression tests. Checked 128 seeded layouts and verified the complete Random Ruins loop in UE4 with seeds 9 and 28. Development Editor and Game builds, Blueprint compilation and the seven-map WindowsNoEditor cook passed. The [Random Ruins notes](Docs/21_Random_Ruins.md) include a screenshot captured in UE4.27.2.

## 0.14 — 2026-11-26

### Added

- Added a guarded storeroom to the modular branch. Its doorway connects the elite room to either supplies or extraction, giving a playable loop and four seeded connection patterns.
- Added a single-claim chest that awards two healing potions or two runes based on the seed. The map previews the reward and the chest waits for its guard to be defeated and for room in the potion stack.
- The route map now shows the current room, previously visited rooms, cleared encounters, remaining enemies and whether the chest has been claimed.

### Validation

- Passed all 14 regression tests. Checked 128 seed plans and ran five representative seeds that cover all four connection patterns and both chest rewards. Verified guarded access, the insufficient-capacity case, repeat-interaction protection, retreat and extraction. Development builds, Blueprint compilation and the WindowsNoEditor map cook passed.

## 0.13 — 2026-11-26

### Added

- Added a seeded, six-room modular branch accessible from the route board in Dungeon 3. The shop or exit can branch off the guard room or the junction, giving three connection patterns with rotated and mirrored layouts.
- Added a clickable map that draws real room connections, marks the current room, previews the elite reward and passes the selected destination to the HUD.
- Assembled floors, doors, walls and room props from the existing KayKit assets. The branch shares the main dungeon's run state, including the merchant wallet, elite loot, timed extraction and difficulty progression.

### Fixed

- Enabled instanced-mesh usage on the reused KayKit material and set up movable lights in each generated room. Rebuilt Dungeon 3's navigation from the current bounds, including the area reserved for the branch.

### Validation

- Passed all 14 regression tests. Validated deterministic layouts over 128 seeds and checked physical doors, navigation, shopping, elite loot, walking back and extraction with seeds 9, 15 and 28. Seed 9 was verified with real rendering. Development Editor and Game builds, Blueprint compilation and the WindowsNoEditor cook passed.

## 0.12 — 2026-11-26

### Added

- Added random departure from town. The run seed selects one of three authored dungeons, assigns combatants to authored encounter points and rolls equipment drops.
- Added three saved expedition tiers. A successful extraction at the highest unlocked tier opens the next one and selects it for the next departure. Higher tiers increase elite counts, enemy stats and rewards.
- Added a route board in Dungeon 3 with the live player status, carried equipment, walking distances and previews for supplies, an elite fight and extraction. The seed chooses the elite encounter site, named equipment reward and active extraction destination.

### Validation

- All 13 regression tests passed, including a rendered run of the new route and tier progression test. Three earlier test saves loaded with tier 1. Development Editor and Game builds, Blueprint compilation and the WindowsNoEditor map cook passed.

## 0.11 — 2026-11-26

### Added

- Integrated Kuangxin's larger `Map_Dungeon3` and its dedicated `Map_Shop` and `Map_Boss` rooms. Dungeon 3 is selectable from town preparation.
- Added paired passages to the merchant and Boss areas. The player keeps the same health, inventory, currency and purchased upgrades while moving between them. Extraction still uses the blue portal near the dungeon entrance.
- Added five encounters to Dungeon 3, placed the Ashen Warden in the dedicated arena, and added the three maps to the Windows cook list.

### Fixed

- Added continuous floor collision inside verified tile rows, made the connecting doorways traversable, and configured navigation for the main dungeon, shop and arena. The imported rooms use local dynamic lights.

### Validation

- All 12 regression tests passed, including the expanded merchant, Boss and extraction flow with an additional rendered run. Development Editor and Game builds, Blueprint compilation and the WindowsNoEditor cook for all six current maps passed.

## 0.10 — 2026-11-25

### Added

- Integrated Kuangxin's `Map_Hub`, `Map_Dungeon1` and `Map_Dungeon2` with their environment packages. Town is the new startup map. Both dungeons have selectable departures, encounters, a Boss, trading, loot and timed extraction.
- Preserve the selected class through travel and debit prepared equipment when the destination pawn is ready. The result screen returns the player to town after extraction or death.
- Added `Integration.Expeditions` for both departures and the cross-map run loop. `PlayPrototype.ps1 -Classic` starts the earlier shuffled route.

### Fixed

- Rebound the new maps to Ashen Rift gameplay and made authored doorway openings and floor seams traversable by player and navigation agents.
- Added fill lights for character and room readability, and kept enemy labels from overlapping the HUD and other enemy labels.
- Retook the town and dungeon screenshots at 1920 × 1080 with the HUD hidden. Updated the English and Chinese READMEs and the expedition notes to use the new views of the town, the Dungeon 1 trader and extraction portal, and the Ashen Warden in Dungeon 2.

### Validation

- Passed the 12-test default regression suite, the rendered expedition flow, Development Editor and Game builds, project Blueprint compilation, and a WindowsNoEditor cook of all three new maps.

See the [town and expedition integration notes](Docs/16_Town_Expeditions.md) for the contribution sources and validation.

## 0.9 — 2026-11-06

### Added

- Integrated Kuangxin's environment from source commit `e2dfc0b83847e912f477b9bc0ecd9c0046c2f729`: 215 KayKit asset packages, three editable combat-room Blueprints and a furnished camp Blueprint.
- Added `L_FrontierDungeon` through UE4 Save Map As and made it the default play map; preserved the existing greybox and historical levels.
- Connected authored room pools to seeded generation and reused the camp prefab across departures, extraction and death returns.
- Added an isolated `Integration.TeamMap` regression for prefab dependencies, spawn/door clearance, all six layout orders, route connectivity and settlement.
- Added source attribution, prefab preservation hashes, editing notes and current environment screenshots in both README languages.

### Fixed

- Replaced the camp exit's closed-door mesh with an open frame; provided arch clearance for existing navigation agents and rebuilt obsolete simple navigation collision.
- Disabled blocking collision on the already-open decorative wooden door.
- Removed editor-only Actor-label dependencies from runtime room display; empty or short layout pools retain three combat slots with legacy fallback geometry.
- Protected hand-edited room and camp assets from starter-generator overwrites.
- Moved the ranged-enemy test's dodge position away from new shop cover so it continues to exercise evasion rather than line-of-sight cancellation. Gameplay AI rules are unchanged.
- Moved the UI pause test's temporary caster and projectile away from the contributed counter and columns.

### Validation

- Development Editor and Development Game builds passed; project Blueprint compilation reported zero errors, zero warnings and zero load failures.
- The default regression configuration passed eleven tests; the preserved greybox configuration passed ten tests. The new map test also passed with real GPU rendering.
- README structure, commands and relative documentation/image links passed checks; original greybox and all four hand-authored prefab hashes were preserved.

Details are recorded in [map integration notes](Docs/15_Team_Map_Integration.md). Windows packaged-build acceptance remains pending.

## 0.8 — 2026-11-03

### Added

- Five basic skeletal overlay animations: Slash, Cast, Heavy, Hurt and Whirlwind.
- Hit flashes, sparks, actual damage numbers and light player camera feedback.
- Eleven originally synthesised sound effects for combat, healing, pickups, extraction, death and interface actions.
- Session-level sound toggles in the main and pause menus.

### Fixed

- Projectiles fired by the same caster no longer collide with one another when two spells are launched in the same frame.

### Recorded validation

- Development Editor and Development Game builds and project Blueprint compilation passed.
- Ten automated tests passed: three core tests and seven integration tests.
- GPU feedback checks passed, and recorded AudioMixer output was non-silent without clipping in the measured sample.

### Remaining work

- Refined animation and hit timing, final visual assets, sound mixing, background music, performance benchmarks and packaged Windows acceptance.

See [combat feedback notes](Docs/12_Combat_Feedback.md).

## 0.7 — 2026-11-03

### Added

- Clickable Chinese UMG screens for the main menu, camp, inventory, trader, pause and settlement.
- Chinese HUD, enemy labels, attack warnings and item names.
- Panel-aware mouse and gameplay input handling.
- World pause and resume, while inventory and trading continue to leave combat active.

### Recorded validation

- Nine automated tests passed, including real button actions and pause/resume integration coverage.
- GPU interface checks and a visible standalone-window interaction check were recorded.

See [Chinese UMG notes](Docs/11_Chinese_UMG.md).

## 0.6 — 2026-11-03

### Added

- Hexer ranged enemies with aiming warnings, dodgeable projectiles and wall blocking.
- Sentinel elites with delayed, forward-facing heavy attacks and gold/rune rewards.
- A mixed six-enemy dungeon population: two Raiders, three Hexers and one Sentinel, plus the existing Boss.
- Enemy projectile cleanup on caster death and run settlement.

### Recorded validation

- Eight automated tests passed, including enemy behaviour, counterplay, drops and settlement coverage.
- GPU enemy checks and Blueprint compilation passed.

See [enemy variant notes](Docs/10_Enemy_Variants.md).

## 0.5 — 2026-11-03

### Added

- Shared Vitality and Might permanent talents with three ranks and banked-rune costs.
- Camp stash preparation for class weapons, armour, charms and potions.
- Saved stash deductions before departure, automatic equipment on entry and carried-item loss on death.
- Validation for class restrictions, item ownership, inventory capacity and profile data.

### Recorded validation

- Seven automated tests passed, including camp purchases, departure, death and extraction accounting.
- Editor/Game builds, Blueprint compilation and GPU camp checks passed.
- Save-failure handling was reviewed; simulated disk-failure injection and packaged-build acceptance were not performed.

See [camp and stash notes](Docs/09_Camp_Talents_Stash.md).

## 0.4 — 2026-10-29

### Added

- Three predefined combat layouts shuffled without repetition along a fixed connected route.
- Repeatable room-order seeds and six connected greybox rooms.
- Dynamic navigation and enemy/Boss paths around obstacles.
- Weapon, armour and charm equipment slots with ownership and class checks.

### Recorded validation

- Six automated tests passed, including seed repeatability, connectivity, equipment effects, navigation and settlement.
- GPU dungeon checks and Editor/Game builds passed.

See [random dungeon and equipment notes](Docs/08_Random_Dungeon_Equipment.md).

## 0.3 — 2026-10-28

### Added

- Warrior and Mage class selection, mana, projectiles and active skills.
- Run-gold trading, limited potion stock and temporary damage upgrades.
- The Ashen Warden Boss, ground warnings, gold/rune drops and Boss outcome reporting.
- Separate accounting for earnings, spending, extracted gold and death losses.

### Recorded validation

- Four automated tests passed, covering core systems, the run loop and progression.
- Editor/Game builds, Blueprint compilation and GPU progression checks passed.

See [progression prototype notes](Docs/07_Progression_Prototype.md).

## 0.2 — 2026-10-28

### Added

- The first playable camp-to-dungeon loop with combat, pickups, potions and inventory display.
- Three-second extraction with damage and movement cancellation.
- Death loss, extraction saving, settlement summaries and return to camp.
- Save retry and duplicate-settlement protection.

### Recorded validation

- Editor/Game builds and run-loop automation passed.
- Visible editor play confirmed movement through the run flow, damage, death and returning to camp.

See [first playable notes](Docs/06_First_Playable.md).
