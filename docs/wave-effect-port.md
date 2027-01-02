# GTa4StyleRadar wave-effect port

## INI contract

The setting is carried over unchanged:

```ini
[Radar]
EnableWaveEffect=1
```

BullyHealthRingV uses its own `[BullyHealthRingV]` section. `EnableWaveEffect=1` enables the animated fill-edge wave and is the default; `0` keeps the fill edge static. This setting does not affect the original PNG textures, their alpha channels, or the background ring.

## Source behaviour preserved

The port retains the GTa4StyleRadar two-sine travelling wave parameters:

- Primary frequency: 2.2 cycles across the local coordinate.
- Secondary frequency: 3.7 cycles.
- Primary angular speed: 2.4 radians/second.
- Secondary angular speed: 1.65 radians/second.
- Secondary wave contribution: 0.28.
- Maximum displacement: the smaller of 1.2% of the full meter diameter and 18% of the currently filled extent.
- 48 subdivisions per meter.
- Empty meters produce no foreground geometry; full meters remain fully filled without an animated edge.

GTa4StyleRadar's source edge varies across a planar 120-degree sector. BullyHealthRingV maps the travelling two-sine profile onto both visible ends of the circular foreground sector, varying each end across the ring's radial coordinate. The two ends use opposing phase offsets so both receive a distinct animated contour. Their displacement is tapered independently toward the middle of the filled sector; the original circular UV mapping and the bulk of the textured fill therefore remain stable.

## Rendering representation

A static fill remains a center-based triangle fan. A waved fill is emitted as a 48-step triangle list because both boundary angles change with radius. UV coordinates continue to map to the original circular texture, and each generated vertex retains the requested tint. The renderer must submit the correct topology; the geometry helper alone does not mean the runtime renderer is implemented.
