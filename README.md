# Ashen Rift: The Lost Frontier

English | [简体中文](README.zh-CN.md)

A single-player action RPG prototype built with **Unreal Engine 4.27.2, C++ and Blueprints**. Explore dungeons, collect loot, buy supplies, and choose between extracting safely or pushing deeper for greater rewards and permanent progression.

**Version:** 0.47 · **Platform:** Windows · **Interface:** Chinese · **Status:** Playable prototype with branching Random Ruins, three difficulty tiers and two extraction routes

[Changelog](CHANGELOG.md) · [Development notes](#development-notes)

![The single-player title screen set against the ruined frontier fortress](Docs/Images/title-menu-038.png)

## The central decision

Every run asks how much you are willing to risk. Start a random expedition from town or choose a dungeon for practice. Spending run gold on potions and temporary damage upgrades can improve your chances against later enemies, but leaves less gold to extract. You can return to the extraction portal to save your loot or press on toward the elite and the Ashen Warden for more rewards.

Successful extraction stores remaining items and currency. Runes purchase permanent talents, and stored equipment can be taken into later runs. Bringing stronger gear helps you fight, but that gear is also lost if you die before extracting. Uncarried stash items, banked currency and purchased talents remain safe.

```text
Town preparation → Random Expedition, Random Ruins or practice dungeon → Explore and collect loot
                            ├─ Resupply or challenge an elite or Boss → Continue exploring
                            └─ Extract → Save loot → Return to town
```

## Features

- **Two classes:** a melee Warrior with Whirlwind and a ranged Mage with mana-based spells and Arcane Burst. Each class has its own KayKit character model and animations for movement, jumping, combat and death.
- **Three enemy types and one Boss:** Raiders, projectile-firing Hexers, heavy-attacking Sentinels and the Ashen Warden, with readable attack warnings and opportunities to dodge or use cover.
- **Town and three expeditions:** Choose one of Kuangxin's hand-authored dungeons from the preparation panel. Dungeon 3 has a larger layout with separate merchant and Boss areas. Both areas can be visited within the same run, with the player's health, inventory and run currency carried through each passage.
- **Random expeditions and difficulty tiers:** Random Expedition draws from the three authored dungeons. The run seed controls the draw, enemy arrangement and equipment drops. In Random Expedition and Random Ruins, extraction at the highest unlocked tier opens the next of three tiers, with stronger enemies and better rewards.
- **First-expedition guide:** choose Random Ruins from camp to practise a ground dodge, collect a pickup, and extract. The HUD suggests the blue portal after the first two actions. The guide is recorded once extraction saves successfully.
- **First return to camp:** after the first saved extraction, the settlement can open camp preparation directly. The guide shows what went into storage, which supplies the current class can buy, what is prepared to carry, and the selected tier for the next expedition.
- **Random Ruins:** Explore ten connected rooms. The seed determines which side room appears, how rooms connect and what cover is in the entrance combat hall. The route map shows the shop, two chests, the optional Ashen Warden and two extraction portals. The hall's Hexer drops a rune, and the Warden drops a guaranteed Runic Charm.
- **Dungeon 3 route board:** Preview the merchant, a seeded elite encounter with a listed equipment drop, or a seeded extraction destination. The board displays health, potions, gold and carried gear. Selecting a route tracks it on the HUD.
- **Modular branch:** Preview seven interconnected rooms in Dungeon 3. The seed chooses how the rooms connect, and the dungeon assembles their doors and walkable floors on entry. The route map marks visited rooms and cleared threats and previews the elite drop and guarded storeroom reward.
- **Classic shuffled layouts:** the previous `L_FrontierDungeon` remains playable in Classic mode. Its three editable combat-room Blueprints, Pillars, Barricade and Cross, still change order according to the seed.
- **Equipment and economy:** weapon, armour and charm slots, drops, potions, limited shop stock and temporary damage upgrades.
- **Persistent progression:** shared Vitality and Might talents, item storage and camp loadout preparation. The game keeps the previous valid profile and loads it if the main file is missing or unreadable.
- **Three local save slots:** each slot shows elapsed play time, its latest save and unlocked tier. New games have their own stash, currencies and talents. The original single save appears in slot 1.
- **Town supplies:** spend banked gold on healing potions, the current class's basic weapon or leather armor. Purchases go into the stash. Use **+** to prepare supplies for the next expedition.
- **Single-player title screen:** original fortress artwork, save management, an expedition guide and a separate settings page. Camp, inventory, trader, pause and settlement use the Chinese interface and retain keyboard shortcuts.
- **Enemy appearances:** the KayKit Raider carries a bone axe, the Hexer carries a staff, and the Sentinel carries a sword and shield. The Ashen Warden has a dark hood, a crown, glowing eyes and a larger axe.
- **Combat feedback:** player attacks and spells resolve at set points in their animations. Raiders, Hexers, Sentinels and the Warden have distinct attacks and fall animations, supported by hit flashes, damage numbers, camera feedback and fourteen synthesised sounds.
- **Audio atmosphere:** the town and dungeon use distinct original stereo loops. Ambience drops during extraction. Title settings and the pause menu save separate volume levels for ambience and for combat and interface sounds.
- **Ashen Warden score:** an original 24-second battle theme fades in while the Warden engages the player. The theme and room ambience dip beneath his three attack warnings. The theme follows the ambience slider.
- **Mage spell effects:** Cyan basic bolts use a short trail and contact flash. Arcane Burst uses a violet charging sigil, twin projectile trails and an expanding ring on impact.
- **Hexer attack warning:** Amber floor chevrons mark the locked direction and stop at cover. An orange, pointed bolt with a short trail distinguishes the Hexer's shot from the Mage's spells.
- **Ember Altar warning:** A red toothed rim marks the full danger area, a separate inner ring fills during the countdown, and the HUD shows which side of the rim the player is on.
- **Warden attack warnings:** a red circle for the ground slam, a wide gold sector for the sweep, and a narrow violet sector for the punch. The boss bar shows time to impact and tells you when you have moved outside the ground marking.
- **Directional dodge:** either class can evade on the ground, briefly avoid damage and cancel an attack before it hits. The HUD shows dodge availability and cooldown.

![The castle, market and streets of Kuangxin's town](Docs/Images/town-castle-and-market.png)

![A wooden sign reading 商店 above the potion table in Dungeon 1](Docs/Images/dungeon-1-shop-045.png)

*The Dungeon 1 shop was captured in version 0.45 at 1600 × 900 with the HUD hidden. The town screenshot is from version 0.10.*

![Raider with axe, Hexer with staff, and Sentinel with sword and shield, from left to right](Docs/Images/kaykit-enemies-020.png)

![Ashen Warden in a dark hood with a crown and a large bone axe](Docs/Images/ashen-warden-020.png)

*Version 0.20 enemy lineup and Ashen Warden. Captured in the Random Ruins in UE4.27.2 at 1920 × 1080 with the HUD hidden.*

## Requirements

The project has been built and verified with the following Windows toolchain (the build target files do not pin a machine-specific Visual Studio or SDK version):

| Component | Version |
|---|---|
| Unreal Engine | 4.27.2 |
| Visual Studio Build Tools | 2019, with C++ build tools |
| MSVC | v142 |
| Windows SDK | 10.0.19041.0 |
| .NET Framework | 4.8 SDK and Targeting Pack |

Python Script Plugin and Editor Scripting Utilities are enabled for editor asset-generation tools. Gameplay does not require a separate Python installation.

## Build and play

> **Prebuilt Editor Module (Submission Archive):** If `Binaries/Win64/UE4Editor-AshenRift.dll` is already included (as in the course submission `.zip`), double-click `AshenRift.uproject` and press **Play** in `Map_Hub`, or run `.\Tools\PlayPrototype.ps1` directly without installing Visual Studio. Only run `.\Tools\BuildProject.ps1` when cloning from GitHub or rebuilding C++ from source.

Clone the project and open PowerShell in its root directory, which contains `AshenRift.uproject`:

```powershell
git clone https://github.com/Aprine/Ashen-Rift-The-Lost-Frontier.git
cd Ashen-Rift-The-Lost-Frontier
```

The helper scripts (`BuildProject.ps1`, `PlayPrototype.ps1`, `TestPrototype.ps1` and `CompareRuins.ps1`) auto-detect Unreal Engine 4.27.2 from the registry and common install folders. Pass `-EngineRoot "<path_to_UE_4.27>"` only if your engine is in a custom directory.

```powershell
# Build the editor module.
.\Tools\BuildProject.ps1

# Launch a standalone play window using the installed engine.
.\Tools\PlayPrototype.ps1
```

The default map is `/Game/AshenRift/Maps/Map_Hub`. Open the project in UE 4.27.2 to edit it, or use the standalone script above for cross-map gameplay. Pass `-Classic` to the play script to start `/Game/AshenRift/Maps/L_FrontierDungeon`. The earlier greybox remains available at `/Game/AshenRift/Maps/L_RandomDungeon`.

UE4 **Launch On** from `Map_Hub` cooks every map required by the camp departure buttons. If an earlier staged build reports that a dungeon map is missing, run **Launch On** again from the updated project to refresh its cooked content.

From the title, choose **单人游戏** (Single Player) and select a save slot. Choose a class in the camp preparation panel. Press **B** near the spawn to reopen the panel. Select an unlocked difficulty tier and click **随机遗迹** (Random Ruins) to start a generated run. Press **M** to see the full layout and select a room to track on the HUD. Choose **随机出征** (Random Expedition) or press **E** to draw an authored dungeon. The three named dungeon buttons launch practice runs.

Switch between the Warrior and Mage in town to see each model. In a dungeon, use the left mouse button or **F** to start an attack. Taking a hit can interrupt the player before their strike or spell lands.

Hold a movement direction and press **Shift** to dodge. With no movement input, the dodge follows the character's facing. Dodging out of either extraction portal interrupts the channel.

In Random Ruins, take the blue portal to extract in three seconds. For a higher payout, defeat the elite to unseal the gold portal, cross the Warden's room and hold the gold portal for five seconds. The route map shows the seal and the gold portal's rune bonus, plus the optional Warden's defeat status and guaranteed Runic Charm.

Check **M** before taking a detour. The map shows your current runes and whether treatment can help at your current health and gold. The abandoned infirmary off the shop has two unguarded potions and a separate treatment station. Pay 12 run gold to restore up to 40 missing health once per run. The reliquary off the storeroom has two runes guarded by a Hexer. Press **E** at the chest. The map shows the reward and whether it is guarded, available or claimed. After collecting the reliquary chest, the optional Ember Altar warns for two seconds before releasing a pulse. Survive the pulse while inside the marked circle to earn one to three extra runes. A well-timed dodge can avoid the damage.

The town preparation panel shows separate difficulty previews for Random Expedition and Random Ruins. Check the Ruins preview for enemy health, damage, gold and the gold portal bonus at the selected tier.

In the infirmary, stand beside the medicine table and press **E** when its treatment prompt appears. The table, beds, shelf and keg block movement and the camera.

In Dungeon 3, find the **route board**, press **E**, then press **4** to preview the modular branch. Select a room, follow the HUD to the green passage and press **E** to enter. Press **M** inside to reopen the map. Press **R** at settlement to return to town.

In Dungeon 1, approach the long table under the wooden **商店** sign and press **E** to trade with the gold earned on the current run.

Approach a purple circle at a descending staircase and press **E** to continue from Dungeon 1 to Dungeon 2, from Dungeon 2 to Dungeon 3, or from Dungeon 3 to the Warden arena. Carried gear, health and run loot travel with you. Use a blue extraction portal to bank the loot.

Invisible barriers block selected exposed stairway edges in Dungeons 1–3 and the Warden arena to prevent falls into the void.

Enemy and Warden health bars appear when the enemy is visible from the camera. Dungeon passages use open arches. In generated ruins, door beams block the camera while the opening stays clear for dodging. A hit through a clear opening alerts the Warden, which pursues the attacker as far as the terrain allows.

The storeroom connects the elite room to either the merchant room or the exit. Defeat its guard and press **E** at the chest to claim two potions or two runes, as shown on the map.

To compile the Development game target:

```powershell
.\Tools\BuildProject.ps1 -Game
```

The play script uses your local Unreal installation. The Development game executable is an uncooked build; a distributable Windows package has not yet been validated.

## Controls

| Action | Control |
|---|---|
| Move / look | WASD / mouse |
| Jump | Space |
| Directional dodge | Left or right Shift with a movement direction |
| Basic attack / Mage projectile | Left mouse button |
| Class skill | F |
| Use a potion | Q |
| Interact, trade, view routes, start a random expedition or extract | E |
| Select a tier, launch Random Ruins or enter a practice dungeon | Buttons in town preparation |
| Track supplies / elite / extraction | 1 / 2 / 3 or click the route board |
| Preview and track generated rooms | M in Random Ruins or near or inside the modular branch, or 4 on the route board |
| Claim the guarded storeroom reward | E near the chest after defeating its guard |
| Open inventory | Tab |
| Equip or unequip weapon / armour / charm | Z / X / C |
| Open camp preparation | B, while near camp |
| Buy supplies with banked gold | Click a price in the stash section of camp preparation |
| Select Warrior / Mage | 1 / 2, in camp |
| Upgrade Vitality / Might | T / Y, in camp preparation |
| Select stash item / change carried quantity | Up and Down / Left and Right |
| Buy a potion / damage upgrade | 1 / 2, while trading |
| Return to camp or retry a pending save | R, on the result screen |
| Close a panel, or pause / resume | Esc |
| Adjust audio or mute all sound | Sliders and master toggle in title settings or the pause menu |

Combat continues while the inventory, trader, route board or branch map is open. Opening a panel displays the cursor and blocks movement, camera and attack input. The dedicated pause menu freezes the game world, cooldowns and extraction progress.

In UE4, choose **Selected Viewport** from the Play dropdown to open the title. If you started in **Simulate**, click **Possess** or press **F8** to enter play. Selecting a save moves you to camp even when Play starts at the current camera location.

Esc can stop a Play-in-Editor session. Test the in-game pause menu in Standalone Game. Shift + F1 releases the editor mouse cursor.

## Run and progression rules

- **Save slots:** return to the title from the camp preparation panel to switch slots. Each slot saves banked progress and resumes in camp. Deleting a slot requires confirmation and removes its progress and backup.
- **Extraction:** taking damage or leaving either portal cancels the attempt. Completing the gold portal channel banks 2, 3 or 4 additional runes at tiers 1, 2 or 3.
- **Expedition tiers:** Extracting from Random Expedition or Random Ruins at your highest unlocked tier opens the next tier. A newly unlocked tier is automatically selected for the next departure. Death leaves unlocked tiers available.
- **Death:** carried items, new loot and unextracted currency are lost. Uncarried stash stock, banked currency and permanent talents remain.
- **Loadouts:** bring at most one of each equipment type and five potions, with a weapon matching your class. Stock is deducted and saved at departure, not while preparing. Selected equipment is automatically equipped on entry.
- **Talents:** Vitality adds maximum health and Might adds damage. Both have three ranks, are shared by the classes and cost banked runes.
- **Currencies:** dungeon shops spend run gold. The town supply shop spends banked gold. Permanent upgrades use banked runes.
- **Settlement:** successful extraction stores remaining carried items and new loot together. Consumed potions are not returned, and repeated settlement requests cannot duplicate rewards.

## Validation

The suite covers health, inventory, room seeds, progression, navigation, camp, UI, class models, animation-timed attacks, enemy moves, directional dodging, authored expeditions, the modular branch and both Random Ruins exits. Regression tests also cover profile recovery, cover at the point of casting, the Warden's tier-scaled slam and multi-floor portal checks. The Random Ruins regression checks side-room rewards, cover variants and navigation. The Ember Altar test checks leaving the circle, surviving, dodging, repeat claims and a lethal hit. The infirmary test covers payment, both classes, one-use limits and saving the remaining loot. The [0.19 balance notes](Docs/25_Ruins_Balance.md) record the controlled route comparison.

Run the existing suite after building the editor module:

```powershell
.\Tools\TestPrototype.ps1
```

The script checks fresh reports and assertion results. Integration tests use isolated save profiles. Logs and reports are generated under `Saved/`, which is excluded from version control.

Use `-Only Integration.Expeditions` for the town and cross-map run regression. The historical map suite can be run with `-DungeonMap /Game/AshenRift/Maps/L_RandomDungeon`.

Rendered checks and engine audio-output analysis are documented in the development notes. Player balance studies, performance benchmarks and packaged-build acceptance are still pending.

## Project structure

```text
AshenRift.uproject    Unreal project descriptor
Source/              C++ gameplay, UI, feedback and tests
Content/             Maps, Blueprints, animations, audio and materials
Config/              Project, input and navigation settings
Data/AudioSource/    Synthesised sound-effect source WAV files
Scripts/             Editor setup and asset-generation utilities
Tools/               PowerShell build, play and test scripts
Docs/                Development specifications and version notes
Docs/Images/         Screenshots used by this README
```

`Binaries/`, `Intermediate/`, `DerivedDataCache/` and `Saved/` are generated locally and excluded by `.gitignore`.

Edit or rename Unreal assets through the editor's Content Browser and fix redirectors there. Existing maps and assets are already included. Initialization scripts are development utilities, not required startup steps; avoid regenerating existing levels during normal setup.

## Development notes

Every version update must keep the [English README](README.md), [Chinese README](README.zh-CN.md) and [changelog](CHANGELOG.md) in sync.

Detailed notes are currently written in Chinese. Older entries describe historical versions; use the newest applicable entry for current behaviour.

| Topic | Documentation |
|---|---|
| Version 0.38 single-player title screen | [Title, settings and expedition guide](Docs/43_Title_Menu.md) |
| Version 0.37 first return to camp | [From settlement to the next expedition](Docs/42_First_Return_Guide.md) |
| Version 0.36 local save slots | [Save selection and compatibility](Docs/41_Save_Slots.md) |
| Version 0.35 Ashen Warden battle theme | [Boss score and warning mix](Docs/40_Warden_Battle_Audio.md) |
| Version 0.34 town and dungeon soundscapes | [Audio atmosphere and settings](Docs/39_Soundscape_and_Audio_Settings.md) |
| Version 0.33 town supply shop | [Banked gold and preparation](Docs/38_Town_Supply_Shop.md) |
| Version 0.32 direct blue extraction and Warden-to-gold route | [Warden route comparison](Docs/37_Ruins_Warden_Route_Comparison.md) |
| Version 0.31 Warden hit timing and dodge checks | [Warden combat validation](Docs/36_Warden_Combat_Timing.md) |
| Version 0.30 Ember Altar warning and pulse | [Ember Altar feedback](Docs/35_Ember_Altar_Feedback.md) |
| Version 0.29 Hexer attack warning | [Hexer attack warning](Docs/34_Hexer_Attack_Warning.md) |
| Version 0.28 Mage spell effects | [Mage spell effects](Docs/33_Mage_Spell_Effects.md) |
| Version 0.27 tier-two and tier-three route comparison | [High-tier routes](Docs/32_Ruins_High_Tier_Routes.md) |
| Version 0.26 one-use infirmary treatment | [Infirmary treatment](Docs/31_Ruins_Infirmary_Treatment.md) |
| Version 0.25 optional Ember Altar and route comparison | [Ember Altar](Docs/30_Ruins_Ember_Altar.md) |
| Version 0.24 Random Ruins side rooms and combat halls | [Ruins side rooms](Docs/29_Ruins_Side_Rooms.md) |
| Version 0.22 first-expedition guide | [First expedition](Docs/28_First_Ruins_Guide.md) |
| Version 0.21 Warden attack warnings | [Warden combat](Docs/27_Warden_Telegraphs.md) |
| Version 0.20 enemy models, equipment and animation | [Enemy appearances](Docs/26_Enemy_Appearance.md) |
| Version 0.19 Random Ruins difficulty and route comparison | [Random Ruins balance](Docs/25_Ruins_Balance.md) |
| Version 0.18 directional dodge, immunity window and cooldown | [Directional dodge](Docs/24_Directional_Dodge.md) |
| Version 0.17 character models and combat animations | [Character and combat integration](Docs/23_Character_Combat_Integration.md) |
| Version 0.16 two extraction routes and tiered rune rewards | [Deep extraction](Docs/22_Deep_Extraction.md) |
| Version 0.15 generated standalone expedition and optional Boss | [Random Ruins](Docs/21_Random_Ruins.md) |
| Version 0.14 guarded storeroom and live route status | [Storeroom routes](Docs/20_Storeroom_Routes.md) |
| Version 0.13 generated routes and modular rooms | [Modular branch](Docs/19_Modular_Branch.md) |
| Version 0.12 random expeditions, tiers and route board | [Random expeditions and routes](Docs/18_Random_Expeditions.md) |
| Version 0.11 Dungeon 3, merchant and Boss areas | [Dungeon 3 integration](Docs/17_Dungeon_Three.md) |
| Version 0.10 town, two expeditions and new screenshots | [Town and expeditions](Docs/16_Town_Expeditions.md) |
| Version 0.9 teammate environment integration | [Map integration](Docs/15_Team_Map_Integration.md) |
| Editing room and camp Blueprints | [Room layouts](Docs/13_Editable_Room_Layouts.md) / [Camp layout](Docs/14_Camp_Room_Blueprint.md) |
| Environment asset provenance and license | [Third-party assets](Docs/ThirdPartyAssets.md) |
| Version 0.8 animations, effects and audio | [Combat feedback](Docs/12_Combat_Feedback.md) |
| Version 0.7 UMG and input behaviour | [Chinese interface](Docs/11_Chinese_UMG.md) |
| Version 0.6 ranged and elite enemies | [Enemy variants](Docs/10_Enemy_Variants.md) |
| Version 0.5 talents, stash and departure transactions | [Camp and progression](Docs/09_Camp_Talents_Stash.md) |
| Version 0.4 layouts, navigation and equipment | [Random dungeon and equipment](Docs/08_Random_Dungeon_Equipment.md) |
| Classes, trader and Boss | [Progression prototype](Docs/07_Progression_Prototype.md) |
| Manual acceptance scenarios | [Acceptance checklist](Docs/03_Acceptance.md) |
| Sound-effect sources | [Audio sources](Data/AudioSource/README.md) |

## Current limitations and next steps

- The integrated environment uses KayKit assets and retains some greybox support geometry. The four enemy appearances are shared across the three difficulty tiers. Some scene signs remain in English.
- Random Ruins assembles nine core rooms and one side room from designed modules. The deep exit always connects to the Boss room. Dungeon 3 has a seven-room generated wing. The Classic dungeon shuffles combat-room layouts along its fixed route.
- Player contact uses clip progress and the existing range and line-of-sight checks. Enemy windups use gameplay timers aligned to their attack clips.
- The stash has a fixed item list without item instances, random affixes, crafting or insurance.
- The audio beds cover the town, dungeon and Warden fight. Local environmental emitters and final listening-based mix adjustments remain future work.
- Navigation can briefly pause while updating, and enemies can obstruct one another.
- The UI has been checked at 1280 × 720. Broad resolution coverage, controller navigation, performance benchmarks and final Windows packaging remain to be completed.

The next stage focuses on playtesting preparation–spending–extraction decisions, balancing rewards and difficulty, refining combat presentation, and validating a packaged build.

## Credits

Developed as a **COMP 4900SEF Group 23** course project.

- The starting character, movement animations and template dependencies come from Epic Games' Unreal Engine Third Person template.
- Kuangxin contributed the town, three expedition layouts, the dedicated merchant and Boss areas and the Classic room and camp layouts. [Asset provenance and source commits](Docs/ThirdPartyAssets.md) credit the KayKit packs by Kay Lousberg and record the delivered materials.
- byimy integrated the KayKit Warrior and Mage and contributed enemy and Boss combat animations. [Contribution and asset credits](Docs/23_Character_Combat_Integration.md)
- The five basic combat overlay animations, fourteen synthesised sound effects, two stereo ambience loops and the Warden theme were created for this project. The repository includes the audio sources and generation scripts.
- Diablo, Path of Exile and Hades provided design inspiration.

No project-wide open-source license is currently specified.
