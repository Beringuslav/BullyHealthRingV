# BullyHealthRingV

A work-in-progress x64 port of [BullyHealthRing](https://github.com/Beringuslav/BullyHealthRing) for **GTA V Legacy**.

The goal is to preserve the original mod's 3D ground health ring and its configuration while adapting the implementation to GTA V and Script Hook V. This is not a 2D HUD replacement.

## Current development status

- Original source and configuration reviewed.
- Original paired textures are stored unchanged in `assets/hpbg.png` and `assets/hpfg.png`.
- CI now builds an x64 `.asi` runtime target as well as the eight automated test executables.
- The runtime connects to Script Hook V, reads `BullyHealthRingV.ini` from the game root, enumerates peds, reads their health and armour, and prepares one ring per eligible ped.
- The runtime loads the original PNG textures from `radardisc/hpbg.png` and `radardisc/hpfg.png` using Windows Imaging Component.
- A Direct3D 11 Present-callback renderer submits the textured ring triangles. The camera projection preserves perspective-correct texture interpolation and uses the game's current depth buffer when it is available.
- The initial runtime build has **not yet been validated in GTA V Legacy**. Camera alignment, depth-buffer behaviour, texture appearance, and in-game performance still require the first game test.
- The ring layout is outer health and inner armour. Peds without remaining armour show only the outer health ring.
- The animated two-sine fill-edge wave from GTa4StyleRadar is implemented in the ring-geometry layer and connected to the runtime. It is controlled by `EnableWaveEffect=1` (default); `0` selects a static fill.
- The original texture sequence is preserved: full `hpbg.png` base first, then the value-dependent `hpfg.png` foreground sweep. The renderer retains the source RGBA data and alpha blending. Vertex-colour modulation tints white foreground pixels while preserving black distress marks.
- The health palette uses four evenly spaced stops: 100% `#62AF02`, 66.7% `#CC6305`, 33.3% `#A61C2E`, and 0% `#000000`. Armour uses fixed grey `#787A7B`.

## Requirements

- Grand Theft Auto V Legacy.
- Script Hook V.
- An ASI loader such as the Script Hook V ASI loader.

Script Hook V and the ASI loader are dependencies and are not included in this repository.

## NPC selection modes

The three INI switches are independent and can be combined:

- `ShowTargetedPed`: the NPC currently targeted by the player.
- `ShowNearbyPeds`: eligible NPCs in the player's nearby area.
- `ShowAttackingPeds`: NPCs actively fighting the player, not merely fighting another NPC.

A ped matching more than one enabled mode receives one ring only. Peds in vehicles can be skipped using `SkipPedsInVehicles`.

## Ring layout and textures

- Outer ring = health.
- Inner ring = armour.
- The inner armour ring is built into the mod and appears automatically only when a ped has armour; it disappears when armour reaches zero. There is no INI switch to disable or rebuild this behaviour.
- The armour ring is slightly enlarged so its outer edge subtly overlaps the inner part of the HP ring. The two bands should read as one connected construction, with no visible gap; the outer HP ring keeps its existing size.
- Both indicators reuse the original `hpbg.png` and `hpfg.png` assets. No replacement artwork is generated.
- The full `hpbg.png` base is drawn before the value-dependent `hpfg.png` sweep for each meter.

The example configuration is [BullyHealthRingV.ini.example](BullyHealthRingV.ini.example). The test-package installation steps are in [INSTALL.txt](INSTALL.txt).

## Build status

GitHub Actions builds the x64 ASI, runs eight unit-test suites, and validates the original PNG signatures. A successful CI build does not prove that the renderer works in-game; the first GTA V Legacy test is still required.
