# Assets

This directory contains the original source textures used by BullyHealthRingV:

- `hpfg.png`: the light/white foreground ring with dark distressed marks.
- `hpbg.png`: the matching semi-transparent background layer with the same distressed pattern.

Keep both PNG files unchanged, including their original alpha channels. They are a paired texture set, not interchangeable mask files. The renderer must preserve their transparency and distressed detail; it must not turn black pixels into transparency or regenerate either image.

The same two source textures are reused for both indicators:
- outer ring: NPC health;
- inner ring: NPC armour, shown only while armour is present by default.

The runtime texture files are packaged at `game-root/radardisc/hpfg.png` and `game-root/radardisc/hpbg.png`.
