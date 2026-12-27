# ULA.03A — HDR Reference & Dense Scene Coverage

Parent 50966571082 (4624ce57648814b0dc2e0d5d37f50aebd82eed13). Protected 50742711305. No Promotion.

Run RUN_ULA03A.bat in a separate copy. Stay in F2. Walk and turn on Escape1 for 30 s, then F8 Factory for 30 s with combat. Exit normally and return ula03a-results ZIP. No manual F4 matching or screenshots required. F12 only for anomalies.

## Scope and decision

Every 45 eligible F2 calls, two sparse DXR dispatches sample 32 by 18 shifted pixels on the same inputs. Pass 3 uses the submitted mask and pass 4 scans every submitted light. Both store float RGB after P02CalibratedRadiance before clamp, FP16 and display transform. Background, full fog and non-HDR pixels carry an even ticket. No writes to the output from either probe. The existing fence protects a 27,648-byte readback in the P04 buffer, mutually exclusive with mode 6. No new CPU wait. The gpu_ula03a_probe_ms query covers both diagnostic dispatches and copy. GPU dispatch timing excludes probes, so also check total frame time and spikes on probe frames.

On each map require issued and returned batches, nonzero HDR pairs, no stale/missing tickets, invalid values, map errors or RGB mismatches. Per-channel tolerance 1e-5 + 1e-5 * abs(reference). Peak is in millionths. Empty coverage is inconclusive. Check time after warm-up against Run 50966571082 and require visual acceptance.

Simultaneously the GPU checks up to eight pages of 256 stationary records at these HDR positions against direct sphere tests. Require world >256 and after256 >0 on Escape1, zero page_miss. no_position_match counts overlaps lacking a submitted center within 0.25 units. Inspect positives separately for PVS, occlusion and routing. Coincident centers do not establish identity. This does not shade the full registry or change the submitted 256-light budget. It cannot establish full-world energy parity. Dynamic lights stay on the accepted path and are included in submitted HDR comparisons.

## ULA.02 evidence

scripts/ula03a_review.py campaign.txt console.log regenerates ULA03A.csv from Run 50966571082. Across maps with review groups, 912 static anchors have 176 zero, 177 single and 559 multiple authored radius overlaps. Both tested maps together have 92 overlaps with runtime-matched entities. The 12 sky cases and two owner-relative groups require other evidence. Preserve existing baked response for all 926 groups. Radius evidence alone never activates emitters or establishes ownership.
