# Передача разработки IceBridge

Руководящие требования — [handoff владельца v1.0](DarkWolf_IceBridge_Codex_HANDOFF.md). Этот файл хранит текущее состояние и точки входа в доказательства P00.

- [STATUS.md](STATUS.md) — текущий gate, история принятия и оценка P01–P03.
- [audit.md](audit.md) — Go/No-Go, происхождение, варианты baseline, реальные CI recipes и проверки.
- [ARCHITECTURE.md](ARCHITECTURE.md), [render-graph.md](render-graph.md), [effect-matrix.md](effect-matrix.md), [DECISIONS.md](DECISIONS.md) — архитектура, исходники, PSO, состояния и открытые решения.
- [KNOWN_ISSUES.md](KNOWN_ISSUES.md), [CVARS.md](CVARS.md) — дефекты и подтверждённые варианты профилей.
- [TEST_PROTOCOL.md](TEST_PROTOCOL.md), [REGRESSION_MATRIX.md](REGRESSION_MATRIX.md), [PERFORMANCE.md](PERFORMANCE.md) — пакет доказательств, проверка T01–T12 и baseline.

Рабочая ветка P00 `research/icebridge-recovery`, base `53237ee1cad2186365bf61f381cee130de905f41`. На ветке P00 исправлены упаковка и две ошибки срока жизни ресурсов Lab. Параметры графики, HLSL и правила принятия этапов сохранены. Владелец выбрал первым кандидатом CleanVisual RT Effects Lab на `b169834`. Следующий gate — подтверждение в Windows/DXR и принятие владельцем по [протоколу](TEST_PROTOCOL.md). До принятия P00 не интегрировать P01. После принятия каждого этапа новая ветка начинается от последнего принятого и протестированного SHA. Production и main остаются под отдельным явным решением владельца.
