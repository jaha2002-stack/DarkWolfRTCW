# Передача разработки IceBridge

Руководящие требования — [handoff владельца v1.0](DarkWolf_IceBridge_Codex_HANDOFF.md). Этот файл хранит текущее состояние и точки входа в доказательства P00.

- [STATUS.md](STATUS.md) — текущий gate, история принятия и оценка P01–P03.
- [audit.md](audit.md) — Go/No-Go, происхождение, варианты baseline, реальные CI recipes и проверки.
- [ARCHITECTURE.md](ARCHITECTURE.md), [render-graph.md](render-graph.md), [effect-matrix.md](effect-matrix.md), [DECISIONS.md](DECISIONS.md) — архитектура, исходники, PSO, состояния и открытые решения.
- [KNOWN_ISSUES.md](KNOWN_ISSUES.md), [CVARS.md](CVARS.md) — дефекты и подтверждённые варианты профилей.
- [TEST_PROTOCOL.md](TEST_PROTOCOL.md), [REGRESSION_MATRIX.md](REGRESSION_MATRIX.md), [PERFORMANCE.md](PERFORMANCE.md) — пакет доказательств, проверка T01–T12 и baseline.

Рабочая ветка P00 `research/icebridge-recovery`, base `53237ee1cad2186365bf61f381cee130de905f41`. На P00 runtime и графику не меняли. Следующий шаг — согласовать кандидат, подтвердить его на Windows/DXR и зафиксировать результат владельца. До принятия P00 не интегрировать P01. После принятия каждого этапа новая ветка начинается от последнего принятого и протестированного SHA. Production и main остаются под отдельным явным решением владельца.
