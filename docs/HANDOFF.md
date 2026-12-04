# Передача разработки IceBridge

Руководящие требования — [handoff владельца v1.0](DarkWolf_IceBridge_Codex_HANDOFF.md). Этот файл хранит текущее состояние и точки входа в доказательства P00.

- [STATUS.md](STATUS.md) — текущий gate, история принятия и оценка P01–P03.
- [audit.md](audit.md) — Go/No-Go, происхождение, варианты baseline, реальные CI recipes и проверки.
- [ARCHITECTURE.md](ARCHITECTURE.md), [render-graph.md](render-graph.md), [effect-matrix.md](effect-matrix.md), [DECISIONS.md](DECISIONS.md) — архитектура, исходники, PSO, состояния и открытые решения.
- [KNOWN_ISSUES.md](KNOWN_ISSUES.md), [CVARS.md](CVARS.md) — дефекты и подтверждённые варианты профилей.
- [TEST_PROTOCOL.md](TEST_PROTOCOL.md), [REGRESSION_MATRIX.md](REGRESSION_MATRIX.md), [PERFORMANCE.md](PERFORMANCE.md) — пакет доказательств, проверка T01–T12 и baseline.

P00 принят владельцем 2026-12-04. Тег `p00-baseline` указывает на испытанный runtime `32278d7`. Артефакт и результат аппаратного A/B привязаны к этому SHA. DW-13 остаётся открытым для всей системы теней.

Рабочая ветка P01 — `research/p01-observability`. [Протокол P01](p01/BASELINE_RU.md) описывает Windows-сборки, фиксированный маршрут и собираемую телеметрию. После приёмки P01 следующий этап начинается от принятого SHA.
