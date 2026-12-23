# ULA.04A Adaptive budget and resource stability

Parent 51054350004. No promotion. P06 retains pixel history and reprojection.
The previous run had nine frames over 20 ms after the first 75 frames per load.
The cause remains open. Compare the same warm-up window on the new build.

Two fixed CPU caches serve the visibility preflight and the actual selected set.
An exact geometry and epoch match permits membership reuse. Under pressure,
validate previous positive indices against current coordinates before searching.
A miss always searches immediately. Compare all words independently on checks
and use the reference if they differ. Colour, shadow and transient shading remain live.

The initial light buffer reserves 3169 rows. No new GPU allocations or waits.
One CPU mirror covers every write. On pressure, compare even the dynamic rows
byte for byte, retaining only identical suffixes. A new resource or failed map
invalidates residency. Compare uploaded and retained bytes by extended flag.
The audit checks CPU state only. Inspect device generation, cold starts and VRAM.
Reject pre_error, selected_error, resource_mismatch, upload_failed, unexpected
visibility differences, missing reference samples or visual regressions.

For each long frame compare gap, render span and present_cpu_ms to frame_ms.
post_present_ms is included in the next gap. cpu_lights_ms is nested in render
span. GPU queue time overlaps CPU work. Never add it to the CPU intervals.
Telemetry buffers flush on the existing one-second cadence and normal shutdown.
Run F2 Escape1, Factory combat, Dig and Escape1 reload. Report p99 and outliers.
