# P03D.2 — Off-snapshot animated geometry and NPCs, test candidate

Protected Run 49543693886. Parent P03D.1.1 Run 49721095015. No promotion.
Install the whole matching executable + DLL set in a test copy (CGAME_IMPORT_API_VERSION 4).
Use RUN_P03_GEOMETRY.bat. F2 default adds supplemental actors and models. F6 keeps P03D.1.1 only.
F1 protected P03C. F3 diagnostic blocker mask (orange remains brushes), F4 normal. F5 unchanged.

Compare F6 and F2 on the same route through rooms with NPCs, e.g. Escape1, Factory and XLabs.
Turn away, walk behind opaque walls, return, reopen doors. Check normal image and frame pacing at 75 FPS.
Use F3 briefly in F2, restore F4. Exit normally. Send the ZIP under p03-results.

Local SP only, no snapshot mutation. Bounds: nearest 16 players and 24 general/game/mover models
within 4096 units, up to 112 supplemental parts plus existing late geometry caps.
Poses are reconstructed from server sequence IDs and local animation data, independently timed
outside the snapshot. Exact phase, face/idle gestures, special scripted props and individual armor
variants are not guaranteed. Only registered assets with eligible materials are submitted.
No claim of complete coverage until telemetry and visual acceptance.
p03d2_npc counts submitted bodies. p03d2_bodies_surfaces and p03d2_objects_surfaces measure
successful RT capture. Check p03d2_dropped, unresolved, rejected, partlimit, failed_surfaces,
p03b3_offscreen_dropped, p03c_conflicts and p03c_capacity_fallback. No material or shader changes.
