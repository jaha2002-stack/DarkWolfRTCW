# P02B Preliminary Clean Production — 2026-12-10
Status: preliminary checkpoint authorized by owner; P02B not complete.
Accepted test run: https://github.com/jaha2002-stack/DarkWolfRTCW/actions/runs/48554374643
Tested SHA: 87790ea8405b7d14c64f45c565404d12604c9b1f; original B3 rollback: Run 48305270173 / c4dfc0ebc0676438f191139f1342939b18089533.
Owner archive: 20261210T132307083Z-P02B-6D2-AtmosphericComposition.zip.
Escape1: 37 captures (12 active HDR), fog and floor mist restored in HDR, comparable corridor mean luma differences about 0.8–1.4%, sampled floor ROI about 0.3–1.3%; 9472 GPU color samples, 148 filter tests, 652 real mip checks, all pass; 0 invalid HDR pixels, 93.59% linear coverage over HDR captures, peak 7.47266; 9795 frame timing samples, median 75.22 FPS at 1920x1080 with VSync; P95 17.55 ms, P99 20.43 ms; peak local VRAM 899.18 MiB; exit 0.
Profile: F2 HDR default; F1/F3 reference fallback; F12 capture retained. No C++/HLSL changes. CI rebuild required; new package not hardware-tested yet. Original B3 retained unchanged. Other maps/fog, uncapped performance comparison, residual AA and full material/HDR audit not yet accepted; next P02B.6E, then P02B.7, P02B.8 and final promotion. Diagnostic controls retained for subsequent work. No merge to main.
