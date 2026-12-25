# ULA.08A.1 raster provenance and final composition validation

Parent Run 51741747382. Protected P04G 50742711305. Diagnostic only.
The 999 zero-tag samples in 166706 receivers include 669 class 5. There is
no writer ID in that run. Do not infer a specific asset from a material class.

## Raster and DXR

Renderer role validation rejects non-base, transformed, blended and complex
stages. The shim also rejects mipmapped alpha imagery with no cutout ownership.
Both formerly arrived as alpha zero. Write negative FP16 codes only on invalid
fixed-function samples, never on the original colour target. ARB and unmarked
sources remain unassigned. Read the reason in pass 3 on route 5 only. The
existing display word retains its previous interpretation. baseDelta carries
slot*32+cause only for this route. Slot zero means no P04B slot was published.
A zero cause is unresolved, not evidence of a named asset. Compare sum of
raster reasons with bad_source and check invalid, balance and decode errors.

A third, isolated SRGB companion permits opaque roles 1,2,8 with unused
alpha and RGB modulation, validated UV/role, depth and full write mask.
No blending, alpha test, offset, compressed or transformed input. Original
legacy mip and alpha remain authoritative. The existing POT, memory, descriptor
and fence checks apply. The new path writes a pre-look legacy modulation product
with a negative tag only, so the ordinary HDR route cannot take it. It must
pass the existing EXP base (2/255) and output (1.5/255) tests or stay legacy.
Fixed final fog does not qualify. Measure straight_draws as draw opportunities,
not successful pixel promotions. Compare coverage per map and view.

## Hardware evidence

On launch stand still in Escape1 for 8 seconds. The two real modes use the
same registry/cluster profiles as F1 and F2. A successful save unlocks the next
leg. Compare only matching pN-F1 and pN-F2 filenames. Reject differing poses,
dimensions or FOV, cap attempts at three and resume F2. A capture is not a
simulation freeze. Mask HUD and animated pixels. Exclude captures from timing.
F12 is still available. Keep F2 for metal doors, torches, movement, Factory
combat, Dig and Escape1 reload. Check slot counts, visibility, bad keys,
capacity, clocks, lighting, fog, colour, frame p99 and outliers.

## ALDR and ULML

Prior inventory across 32 maps contained 484 blocked fire groups, 430 blocked
cages and 18 blocked entity rows. Missing runtime proof must never create a
lamp. Compare campaign and reload records by map, fingerprint and group ID.
Check that all blocked records stay inactive and all runtime joins are unique.
Sky evidence stays baked-only. No new additive emission, relighting, shadow
replacement or pixel history. Save/load, changed VFS, untested maps and P05
light toggles require their own evidence. No automatic P05 approval.
