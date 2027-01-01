# GTA V world-space ring rendering research

## Geometry submission

GTA V exposes the `DRAW_TEXTURED_POLY` graphics native, which accepts three world-space positions, UV coordinates, a texture-dictionary name, and a texture name. The related `DRAW_TEXTURED_POLY_WITH_THREE_COLOURS` variant accepts a separate colour for each triangle vertex. This matches the ring mesh model: a 48-segment triangle fan can be expanded into individual triangles without changing its UVs or tint data.

References:
- [GTA V NativeDB — graphics natives](https://nativedb.scheenen.dev/docs)
- [DRAW_TEXTURED_POLY reference](https://appi-rp.com/natives/0x29280002282f1928)

## PNG texture binding limitation

The Script Hook V SDK's `createTexture` / `drawTexture` interface loads PNG files, but its documented draw operation uses normalized screen-space coordinates. It is not a world-space texture-dictionary registration API and therefore cannot be substituted for the ground-ring renderer.

The FiveM `CREATE_RUNTIME_TXD` and `CREATE_RUNTIME_TEXTURE_FROM_IMAGE` functions are CFX-specific additions, not standard Script Hook V natives. BullyHealthRingV must not assume they exist in a normal Script Hook V ASI.

References:
- [Script Hook V official page and SDK](https://www.dev-c.com/gtav/scripthookv/)
- [Script Hook V SDK texture declarations](https://github.com/DevBlocky/ScriptHookV_Template/blob/master/inc/main.h)
- [FiveM runtime texture declaration](https://github.com/citizenfx/fivem/blob/master/ext/native-decls/CreateRuntimeTextureFromImage.md)

## Implementation decision

Use GTA V's world-space textured-polygon native for geometry submission only after a supported way to bind the original PNG assets to a GTA texture dictionary is established. Do not silently fall back to a 2D HUD sprite, a plain-colour marker, or a different texture. Keep the original `hpbg.png` and `hpfg.png` files unchanged.
