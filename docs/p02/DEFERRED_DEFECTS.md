# DarkWolf IceBridge — Deferred Defects Register

Updated 2026-12-07. Preserve accepted visual effects, original textures and approximately 75 FPS. No protected build modifications; no production promotion before owner acceptance.

| ID | Observation | Target stage | Status |
|---|---|---|---|
| DEF-001 | Stray textures at briefing side margins | Final polish | Deferred |
| DEF-002 | Limited poster readability | V2.5 Resolution, Formats & Compression | Open |
| DEF-003 | Stair-step geometry boundaries, especially snow/wall | V2.8 Native Edge Anti-Aliasing | Open |
| DEF-004 | Slight white glow in starting interior of first map | Later lighting refinement | Deferred |
| DEF-005 | Long BLAS build operations (~9–10 seconds observed) | P02B Performance & Lifetime Stability | Open |
| DEF-006 | Excessive brightness of snow and selected stone textures on towers of first map (escape1) | Later lighting refinement; material audit V2.7 may identify affected shaders | Deferred |

## DEF-006 — Excessive brightness of snow and tower stone
Reported by owner 2026-12-07. Evidence: image(20261207-115648).webp (tower platform, crenellations), image(20261207-115701).webp (snow-covered ground and stairs). Screenshots show 76 FPS; exact active lighting/UV mode not established by images. Bright areas appear unnaturally white relative to surrounding darker stone, with reduced visible detail. Cause unconfirmed; investigate original albedo/lightmap, independent ambient fill, scene-light gain, material classification and final output clipping separately. Do not assume a texture resolution issue. Acceptance: recover natural nighttime brightness and visible texture details without darkening accepted interiors, altering torch brightness stability or metallic specular, reintroducing shimmer, or degrading performance; verify other maps, not just escape1. No renderer change requested in this update.
