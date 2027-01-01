# BullyHealthRingV

A work-in-progress x64 port of [BullyHealthRing](https://github.com/Beringuslav/BullyHealthRing) for **GTA V Legacy**.

The goal is to preserve the original mod's 3D ground health ring and its configuration while adapting the implementation to GTA V and Script Hook V. This is not a 2D HUD replacement.

## Current development status

- Original source and configuration reviewed.
- Original paired textures are stored unchanged in `assets/hpbg.png` and `assets/hpfg.png`.
- Initial x64 CMake/CI setup, health/armour colour policy tests, ped-selection tests, dual-ring visual-policy tests, texture-modulation tests, INI parsing tests, world-space ring geometry tests, and textured-triangle submission tests are in place.
- The ring layout is outer health and inner armour. Peds without remaining armour show only the outer health ring by default.
- The animated two-sine fill-edge wave from GTa4StyleRadar is implemented in the pure ring-geometry layer and adapted to the full circular NPC meters. It is controlled by `EnableWaveEffect=1` (default); `0` selects a static fill. Runtime animation/render integration remains pending.
- The geometry helper recreates the original camera-oriented 48-segment ground fan, then expands it into individual textured triangles while preserving world positions, UVs, vertex colours, and winding.
- The original texture sequence is modelled: full `hpbg.png` base first, then the value-dependent `hpfg.png` foreground sweep. The optional wave changes only the foreground fill edge, never the source textures or alpha. Vertex-colour modulation tints white foreground pixels while preserving black distress marks; alpha blending preserves source transparency.
- The runtime ASI, INI file I/O, native ped discovery, live HUD palette integration, custom PNG texture binding for world-space textured polygons, actual native draw submission, and in-game validation are **not implemented yet**.
- Release-security groundwork is in place: a documented build policy and a PE/x64, Authenticode, and SHA-256 audit script.

## Requirements

- Grand Theft Auto V Legacy.
- Script Hook V.
- An ASI loader such as the Script Hook V ASI loader.

Script Hook V and the ASI loader are dependencies and are not included in this repository.

## Planned behaviour

- Keep the original 3D ring on the ground under peds.
- Reuse only the original paired `hpfg.png` and `hpbg.png` textures for both meters, preserving their RGBA data and distressed pattern.
- For each meter, draw the complete semi-transparent `hpbg.png` base first, then draw the value-dependent `hpfg.png` arc over it. Tint the foreground through vertex colours: white pixels receive the HUD tint and black marks remain black. Preserve source alpha through alpha blending.
- Outer ring = health; inner ring = armour.
- `HideArmorRingWhenEmpty=1` hides the inner ring when armour reaches zero; setting it to `0` keeps the empty background ring visible. The option is available in the example INI.
- Match GTa4StyleRadar's health warning rule: switch to the low-health palette at 25% health or below.
- Resolve colours from GTA V's HUD palette rather than fixed RGB values.
- Provide three independent NPC selection switches in the INI:
  - `ShowTargetedPed`: the NPC currently targeted by the player.
  - `ShowNearbyPeds`: eligible NPCs in the player's nearby area.
  - `ShowAttackingPeds`: NPCs actively attacking the player.
- Allow any combination of the three selection modes. A ped matching multiple modes must receive only one ring.
- Preserve distance, height, vehicle, and positioning controls.

The example configuration is [BullyHealthRingV.ini.example](BullyHealthRingV.ini.example).

## Antivirus and release integrity

The project will not use packers, binary obfuscation, anti-debug tricks, or process-injection techniques to conceal its behaviour. Any exceptional low-level technique needed by the mod must be justified and documented. Release binaries must be built from the published source, audited as Windows x64 PE files, and accompanied by SHA-256 hashes. Suspected false positives must be submitted to the detecting vendor for review; a clean CI build alone is not proof that antivirus engines consider a binary safe.

See [SECURITY.md](SECURITY.md) for the release-security policy and audit procedure.

## Build status

The current CI validates the x64 build configuration, health/armour colour and ring-policy tests, ped-selection policy tests, texture compositing, INI parsing, world-space ring geometry, textured-triangle submission, and source PNG assets. It does not yet produce a playable ASI. Consequently, no GTA V mod binary has been submitted to VirusTotal or verified as detection-free.
