# DarkWolf IceBridge — DEF-005 BLAS Clean Production
Owner accepted Run 48969875859, SHA 430d00f73874b73ec307148b7b08ee10a330e4eb, Pooled mode. Previous protected production: Run 48968043395.
Normal launch: WolfSP.exe. Pooled BLAS allocation is active by default without BAT, environment variables, or manual CVAR settings. Engine sources, HLSL, graphics defaults, geometry selection and TLAS/refit policy are identical to the accepted test build. Existing saves and user display settings remain supported.
Owner acceptance: markedly faster map loading, retained graphics and effects, no noticeable micro-stutter, stable 75 FPS. No new rendering or P03 changes in this release.
Optional diagnostics only: RUN_P02_STABILITY.bat. F6 SFM, F7 Escape1, F8 Norway; F12 captures, F5 not rebound. For a deliberate diagnostic legacy comparison only, set DARKWOLF_DEF005_LEGACY=1 before the BAT; clear it to return to Pooled. Quit normally for evidence ZIP.
Production smoke test: launch WolfSP.exe directly, load Escape1/SFM/Norway, verify speed, visuals, FPS, saves and clean console. Keep original PK3 resources; do not restore sp_pak9(2).pk3.
After successful production smoke acceptance, continue under MASTER HANDOFF v2.1; P03 geometry coverage and dynamic object lifecycle remain separate work.
