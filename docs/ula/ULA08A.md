# ULA.08A Early HDR and legacy composition

Source Run 51241155831, protected 50742711305. Diagnostic, no promotion.
Of 130909 receiver samples in 230 readbacks, 451 + 227 rejected independent
albedo on Escape1, 24 on Factory and 2 on Dig. These are samples, not unique
textures. Their previous route code cannot recover a material name or cause.

## Ownership and units

BuildTexturedColor uses a linearly filtered source companion under an sRGB
assumption. Alpha-tested premultiplied samples require coverage >= 1/255.
The diffuse companion is reflectance. The separate baked target is the
legacy modulation product in code units, not an independent irradiance map.
Its signed tags distinguish direct (1/2), EXP recovery (-1/-2) and uncertain
paths. Vertex/lightgrid and lightmaps stay in their authored convention.
P02CalibratedRadiance applies calibrated exposure to the combined response
and decodes once into FP16. P02HDRToSDR applies the existing shoulder and
output transfer. Preserve accepted legacy compatibility when required.
Source-alpha overlays, fixed fog and EXP fog retain their original order.
Never use scene colour to invent missing reflectance. Keep legacy on failure.

- World and opaque models keep existing native lighting. Registry ownership
  wins over BSP hints. The visibility adapter excludes submitted positions,
  requires a ready AS, then tests the receiver and current visibility.
  Its bounded +/-0.8 percent modulation is not a second additive source.
- First-person weapons do not receive supplemental world modulation. Native
  events use the existing path once. No new emitters from presentation records.
- Particles, smoke, glass, water and blended overlays retain legacy blending.
  Decorative emissive materials remain visual. Unverified records are blocked.
- Sky and baked data remain preserved. Reconstruction never authorizes additive
  flux here. Lightmaps include inseparable contributions. Switching a lamp off
  or casting a dynamic shadow cannot remove its baked component. Replacement
  is disabled until independent decomposition is demonstrated.

## Evidence

Use F1 legacy and F2 clustered captures from the same viewpoint before P05.
Treat screenshot readbacks separately from frame pacing. Keep pre-existing
HDR, visibility, dense and resource checks. Pass 3 only reuses displayDelta
on route 5. No buffer growth or new dispatch. For each rejected lane read
the frame, ticket and source_word. Bit 12 marks validity, low 3 bits encode
zero tag, fractional, other, nonfinite, negative, above 1.001 or unknown (1..7).
Bits 3..6 are material class, 7..8 geometry, 9 weapon, 10 fixed fog, 11 a
recognized bake tag (not proof of RGB validity). Check totals against bad_source.
Require zero stale, decode errors, unaccounted, unexpected deltas and duplicate
contributions. No correction based on unsupported tags. Check campaign policies
and map exceptions separately before signing off ULT-21 through ULT-29.

For P05 preserve epoch, owner, generation and physical/transform revisions.
Before shadow or volumetric history reuse require previous/current object and
camera transforms, material, depth, normals, medium and blocker validity.
Invalidate on disocclusion, discontinuity and transient changes. P06 owns
full motion reprojection. This build does not reuse shaded pixels.
