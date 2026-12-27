# ULA.03B — HDR Pipeline Recovery and Independent Coverage

Parent Run 50975531152, protected Run 50742711305. Research only.

The prior probe returned 210 batches without HDR pairs. Earlier P04F.2 recorded 2652 and 63347 pre-fog responses on Escape1 and Factory respectively. Both maps use EXP. The raster shader accepted a final fog pass or transmittance >=0.999. Otherwise only the P04 audit retained pre-fog data. DXR required +1/+2. The dense test was inside the HDR-only return.

F2 opt-in preserves the validated modulation product before the accepted look and EXP/EXP2 fog. MRT4 stays independent linear reflectance. MRT5 carries the existing pre-fog roles -1/-2. MRT6 carries fog color times opacity and transmittance, followed by recognized source-alpha overlays. Apply once before calibrated lighting. No new surface identity, texture, activation or exposure. Unverified overlays, terrain stacks and audit draws are excluded. If reconstructed base error exceeds two 8-bit steps or predicted final error exceeds 1.5 steps after FP16 storage, use the accepted path. F4 retains full iteration and the prior raster policy. The code-space bound covers the lighting resolve, not later presentation.

Use RUN_ULA03B.bat in an isolated copy. F2 Escape1 walk and turn 30 s. F8 Factory with combat 30 s. F9 Dig 15 s for linear fog control. Exit normally and send ula03b-results ZIP. F12 only if a defect is visible.

Check issue/return counts, 576 routes per batch, receivers, original/recovered/guard counts, peak errors, zero stale or invalid pairs, positive paired HDR on both EXP maps and original on Dig. Empty samples are inconclusive. Require positive after256 on Escape1 and zero page misses. Check no_position_match separately. It is a center match heuristic, not a measure of missing energy. The full registry test checks geometric coverage, while shading still uses the submitted list. Check GPU probe cost, overall frame times and user acceptance at 75 FPS.

Windows CI exercises sampled colors and real fog and calibration shader functions on D3D11 WARP with mocked taps and modulation. It does not run DXR or game content. Runtime on a DXR GPU is required.
