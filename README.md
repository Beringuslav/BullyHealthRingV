# BullyHealthRingV

A work-in-progress x64 port of [BullyHealthRing](https://github.com/Beringuslav/BullyHealthRing) for **GTA V Legacy (PC)**.

The goal is to preserve the original mod's 3D ground health ring and its configuration while adapting the implementation to GTA V and Script Hook V. This is not a 2D HUD replacement.

## Current development status

- Original source and configuration reviewed.
- Source textures are stored in `assets/hpbg.png` and `assets/hpfg.png`.
- Initial x64 CMake/CI setup and isolated health-meter colour policy tests are being established.
- The runtime ASI, world-space rendering, ped selection, live HUD palette integration, and in-game validation are **not implemented yet**.

## Requirements

- Grand Theft Auto V Legacy (64-bit), Story Mode.
- Script Hook V.
- An ASI loader such as the Script Hook V ASI loader.

Script Hook V and the ASI loader are dependencies and are not included in this repository.

## Planned behaviour

- Keep the original 3D ring on the ground under peds.
- Use the supplied `hpbg.png` and `hpfg.png` textures.
- Scale the fill to the ped's current health.
- Match GTa4StyleRadar's health meter warning rule: switch to the low-health palette at 25% health or below.
- Resolve colours from GTA V's HUD palette rather than fixed RGB values.
- Preserve the original targeting, distance, height, vehicle, and positioning settings.
- Add an independent option for peds actively attacking the player.

## Build status

The first CI stage validates the x64 build configuration, health colour policy tests, and source PNG assets. It does not yet produce a playable ASI.
