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

## Direct3D 11 rendering investigation

A separate route is to keep the original PNG files and render their triangles through Script Hook V's Direct3D 11 Present callback. The script thread would continue to discover peds, read game natives, build world-space ring meshes, and publish a frame queue. The Present callback would load the two PNGs as D3D11 shader resources, project the queued vertices with the final camera, and draw textured triangles.

This avoids pretending that Script Hook V's screen-space `drawTexture` API is a world-space renderer and avoids requiring a FiveM-only runtime texture native. It also introduces important engineering requirements: correct camera projection, depth-buffer testing so the ground ring is occluded by the world, Direct3D state restoration, thread-safe frame handoff, and correct alpha blending. These requirements must be implemented and validated before the renderer can be considered complete.

The pure camera-projection helper is covered by unit tests, but it is not yet connected to a Direct3D renderer or validated against the game's actual camera matrices.

## Implementation decision

Do not silently fall back to a 2D HUD sprite, a plain-colour marker, or a different texture. Keep the original `hpbg.png` and `hpfg.png` files unchanged. The runtime renderer must use a supported world-space path and preserve depth/occlusion before the mod is ready for an in-game test.
