# Assets

This directory contains the original paired source textures used by BullyHealthRingV:

- `hpbg.png`: the semi-transparent base ring, including its distressed marks.
- `hpfg.png`: the white foreground ring with matching black distressed marks.

They are not interchangeable mask files. The original BullyHealthRing rendering sequence is:

1. Draw the complete `hpbg` ring as the base layer.
2. Draw `hpfg` over it as a value-dependent arc (the foreground sweep represents the current meter value).
3. Apply the meter tint to the foreground through vertex colour modulation while preserving the source texture's black marks and alpha channel.
4. Use alpha blending; do not turn black pixels into transparency, flatten either image, or regenerate either texture.

The same two unchanged source textures are reused for both indicators:
- outer ring: NPC health;
- inner ring: NPC armour, shown only while armour is present by default.

The runtime texture files are packaged at `game-root/radardisc/hpfg.png` and `game-root/radardisc/hpbg.png`. Do not create a nested `radardisc/radardisc` directory.
