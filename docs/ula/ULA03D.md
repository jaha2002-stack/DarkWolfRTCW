# ULA.03D F2 candidate

Parent 51027853313. Protected 50742711305. No promotion.

C found 80499 Escape1 support intersections without a submitted centre and
8120 receiver differences over 1.5 display levels in the additive experiment.
Its blocked counter observed final visibility after the shadow floor.
20277 EXP candidates failed the display test despite passing base validation.

In F2 intersect all stationary pages with a per-view exclusion mask (submitted
centres within 0.25 units, including dynamic coincidences, excluding fill).
Select one strongest missing point by luminance, surface response and radius.
Never sum its diffuse into a baked baseline. Adjust existing HDR energy by
a bounded relative visibility correction using the existing shadow policy.
One additional point shadow evaluation at most per eligible pixel. The normal
shadow sampling settings still apply. No change on untrusted, unlit or weapon
receivers. A missing submitted centre does not prove the emitter is absent
from a lightmap. Coincident centres remain conservative exclusions.

For EXP rejects, retry the original cavity and indirect composition order with
a 75 percent raster correction to the validated fogged base. Retain base
2/255, resolved 1.5/255 and finite FP16 checks. Tag 3 uses compatible transfer.
Count reconstructed samples independently. Never infer new HDR from an invalid bake.

Pass 3 is clustered F2. Pass 4 evaluates the full submitted loop plus F2
correction. Pass 5 retains the baseline without exchange and enumerates missing
lights independently, recording raw visibility before artistic shadow floors.
The legacy first-visible slot now identifies the highest scoring candidate.
ula03c_visible and blocked now count fully clear and fully blocked raw queries.
ula03d_partial counts partial queries. Untested lights count toward neither.
ula03d_selected includes ineligible surfaces. bypass includes tiny or unsupported
candidates. traced and occluded refer only to the chosen point.
Require zero pick_errors, stale, drift, changed above 1.5 levels, missing pairs,
HDR comparison errors and page misses. Check selected, applied and adjusted
on Escape1, control receivers on Factory and Dig, and reconstructed vs guard.
Compare frame pacing and GPU dispatch with C. Hardware confirmation required.
