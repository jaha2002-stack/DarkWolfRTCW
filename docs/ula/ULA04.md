# ULA.04 Temporal Stability, Resource Persistence and Adaptive Budget

Parent is intermediate Clean Production Run 51053108084. The tested renderer
is ULA.03E (51050371494). The intermediate package has not been manually
accepted. No promotion. No change to HLSL, material ABI or game bindings.

This first P04U implementation reuses immutable upload rows after the existing
lighting fence. Dynamic scene and mask rows always refresh. Rebuild the suffix
on buffer creation, growth or any byte change. A CPU mirror compares the
suffix on audit frames. It does not read back VRAM. Use byte counters to
check actual savings. No new GPU allocations, command lists or waits.

F2 records scheduling history keyed by map, owner/lane, generation and
transform/physical revisions. Dynamic and stationary namespaces are disjoint.
Priority is an estimate using RGB, projected size, distance to influence,
orientation and transient class. It selects an extra spatial validation query.
Tier thresholds are provisional scheduling parameters. No tier attenuates a
light. A generation change, gap, event or revision bypasses the hold. Reset
metadata on epoch, teleport flag, time reversal/gap, mode, projection, size
or device changes. ULA04 does not reuse pixel radiance or shadow hits.
P06 must validate depth, normals, material, exposure, motion, dynamic blockers,
media and disocclusion before reprojection. Transient shading stays current.

Run 51050371494 queue span p95 after warm-up was 11.50/13.43/13.40 ms on
Escape1/Factory/Dig. It includes scheduling and possible idle time. Treat it
as a pressure signal. Do not sum queue, CPU and DXR timers. A 16-sample EMA,
12/45 consecutive pressure/relief samples and 60-sample minimum hold change
optional GPU checks from every 45 to 75 or 120 frames. Keep mandatory lighting
and visibility every frame. No measurement means no tier transition.

Check zero bad_key, balance errors, resource_mismatch and all previous HDR
and visibility gates. Review urgent events, resets, swaps, transitions, sample
age, probe counts, frame/GPU p99, VRAM, fences and visual popping. Test entry
and exit across a doorway, rapid turns, combat and map reload. Save/load,
long sessions and device recovery need independent evidence if not exercised.
