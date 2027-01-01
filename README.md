# BullyHealthRingV

A work-in-progress x64 port of [BullyHealthRing](https://github.com/Beringuslav/BullyHealthRing) for **GTA V Legacy (PC)**.

The goal is to preserve the original mod's 3D ground health ring and its configuration while adapting the implementation to GTA V and Script Hook V. This is not a 2D HUD replacement.

## Current development status

- Original source and configuration reviewed.
- Source textures are stored in `assets/hpbg.png` and `assets/hpfg.png`.
- Initial x64 CMake/CI setup and isolated health-meter colour policy tests are in place.
- The runtime ASI, world-space rendering, ped selection, live HUD palette integration, and in-game validation are **not implemented yet**.
- Release-security groundwork is in place: a documented build policy and a PE/x64, Authenticode, and SHA-256 audit script.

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

## Antivirus and release integrity

The project will not use packers, binary obfuscation, anti-debug tricks, or process-injection techniques to conceal its behaviour. Any exceptional low-level technique needed by the mod must be justified and documented. Release binaries must be built from the published source, audited as Windows x64 PE files, and accompanied by SHA-256 hashes. Suspected false positives must be submitted to the detecting vendor for review; a clean CI build alone is not proof that antivirus engines consider a binary safe.

See [SECURITY.md](SECURITY.md) for the release-security policy and audit procedure.

## Build status

The current CI validates the x64 build configuration, health colour policy tests, and source PNG assets. It does not yet produce a playable ASI. Consequently, no GTA V mod binary has been submitted to VirusTotal or verified as detection-free.
