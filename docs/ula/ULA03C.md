# ULA.03C diagnostic contract

Parent Run 51016767056. No promotion. Keep 50742711305 protected.

The previous Escape1 trace had 119018 receiver intersections without a submitted
centre match among 305222 intersections. Radius alone cannot establish energy.
The 36828 EXP guard rejects were downstream of base reconstruction.

F2 samples the same 576 positions every 45 eligible frames. Pass 3 checks all
stationary spheres independently and evaluates submitted clusters. Pass 4
evaluates the full submitted list. Pass 5 retains that list including dynamic
lights and fill, then walks the XYZ intersection bits across eight pages and
evaluates missing stationary points with the same shadow and BRDF code.
Only the probe receives extra energy. No change to the visible light budget.
Within 0.25 world units a submitted centre suppresses supplementation, so
coincident lights remain ambiguous. A positive delta is a collective effect
including visibility and occlusion, not attribution to an individual lamp.

Expect zero ula03c_stale, errors, drift, page misses, HDR errors and missing
pairs. Compare evaluated vs controls, routed/visible/blocked light counts,
changed (>1.5 LSB) and major (>5 LSB) receiver counts. A receiver can have
zero contribution despite multiple overlaps. Require dense and control data.
Check gpu_ula03a_probe_ms (now three passes), frame times, hitches and visual
stability on target hardware at 75 FPS. Sample cost does not predict full-screen cost.

Raw FP16 tag 3 retains calibrated EXP radiance with the original output transfer
when highlight compression fails the bound. Count separately as ula03c_compat.
Keep the 2/255 base and 1.5/255 resolved bounds. No change to raster material ABI.
Check compatibility gains, residual rejects, Dig original HDR pairs and F2 visuals.
