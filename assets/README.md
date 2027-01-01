# Assets

This directory contains the original paired source textures used by BullyHealthRingV:

- `hpbg.png`: the semi-transparent base texture, including its distressed marks.
- `hpfg.png`: the white foreground texture with matching black distressed marks.

They are a paired texture set, not interchangeable mask files. The original BullyHealthRing source renders them in this order:

1. Draw the complete `hpbg` base layer.
2. Draw the value-dependent `hpfg` foreground sweep over it.
3. Modulate the foreground texture with the selected HUD colour using vertex colour. White pixels receive the tint; black distressed marks stay black.
4. Use alpha blending and preserve the source alpha of both PNGs. In particular, do not flatten the semi-transparent `hpbg`, turn black pixels into transparency, or regenerate either image.

The same two unchanged source textures are reused for both indicators:
- outer ring: NPC health;
- inner ring: NPC armour, shown only while armour is present by default.

The runtime texture files are packaged at `game-root/radardisc/hpfg.png` and `game-root/radardisc/hpbg.png`. Do not create a nested `radardisc/radardisc` directory.
