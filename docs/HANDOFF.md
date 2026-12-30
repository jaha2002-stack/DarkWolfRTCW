# Передача разработки IceBridge

Руководящие требования — [handoff владельца v1.0](DarkWolf_IceBridge_Codex_HANDOFF.md). Этот файл хранит текущее состояние и точки входа в доказательства P00.

- [STATUS.md](STATUS.md) — текущий gate, история принятия и оценка P01–P03.
- [audit.md](audit.md) — Go/No-Go, происхождение, варианты baseline, реальные CI recipes и проверки.
- [ARCHITECTURE.md](ARCHITECTURE.md), [render-graph.md](render-graph.md), [effect-matrix.md](effect-matrix.md), [DECISIONS.md](DECISIONS.md) — архитектура, исходники, PSO, состояния и открытые решения.
- [KNOWN_ISSUES.md](KNOWN_ISSUES.md), [CVARS.md](CVARS.md) — дефекты и подтверждённые варианты профилей.
- [TEST_PROTOCOL.md](TEST_PROTOCOL.md), [REGRESSION_MATRIX.md](REGRESSION_MATRIX.md), [PERFORMANCE.md](PERFORMANCE.md) — пакет доказательств, проверка T01–T12 и baseline.

P00 принят владельцем 2026-12-04. Тег `p00-baseline` указывает на испытанный runtime `32278d7`. Артефакт и результат аппаратного A/B привязаны к этому SHA. DW-13 остаётся открытым для всей системы теней.

P01 принят владельцем 2026-12-04. Тег `p01-baseline` указывает на испытанный runtime `4a77838`. [Протокол P01](p01/BASELINE_RU.md) содержит архивы, маршрут и аппаратные замеры. Владелец отдельно подтвердил, что DW-13 остаётся открытым.

## Состав тестовых архивов

Каждый новый тестовый ZIP формируется по явному списку для конкретного теста и варианта сборки. В архив включаются исполняемый файл, требуемые игровые модули и библиотеки, лицензии, инструкции и манифест пакета. В `main` добавляются только профили текущего теста и конфиги, от которых они зависят. В корне остаются только BAT текущего теста и их вспомогательные скрипты. Перед публикацией CI проверяет наличие обязательных файлов и отклоняет любое лишнее содержимое. При добавлении следующего теста обновляется список его пакета.

## P05 от P04U Clean Run 52080745692

Защищённая база 145dc686278ae14b275eb47907b7a967a4e9b3cb.
[ULA.05, первый диагностический срез](ula/ULA05.md) в research/p05-ula05.
Статус IN_PROGRESS. До приёмки владельцем не переходить к ULA.06 и Promotion.

Прогон 52085562669 разобран в [ULA.05](ula/ULA05.md).
Ветка research/p05-ula05-lamps добавляет F3 для подтверждённых пар
cage_lightn и ET_LIGHT. Ожидается проверка на ПК, приёмки P05 нет.

Run 52227560306 разобран в [ULA.05](ula/ULA05.md). Следующий срез
research/p05-ula05-fire добавляет F4 для подтверждённых пар огня и ET_LIGHT.
Вход на Crypt2, F10 для поиска, F3 для сравнения. Аппаратная приёмка открыта.

Run 52232210947 и сценарий F4/F11 описаны в [ULA.05](ula/ULA05.md).
Ветка research/p05-ula05-directional проверяет плавный конус и видимость
в направлении q3map_sun. База P04U Run 52080745692 сохранена.

Результаты Run 52237066766 и протокол проверки открытого неба на Assault
и Forest записаны в [ULA.05](ula/ULA05.md). Ветка research/p05-ula05-sun
проверяет направленное освещение без изменения запечённой яркости.

Ветка research/p05-ula05-transient объединяет исправление подготовки TLAS
из ec1a5f2 с маршрутизацией вспышек и взрывов. Сценарий одного прогона
и расшифровка новых метрик приведены в [ULA.05](ula/ULA05.md).

Ветка research/p05-ula05-impact включает 6641c3c и отдельную проверку
света боевых гранат без локальной модели. Протокол и ограничения
описаны в [ULA.05](ula/ULA05.md). Run 52275045699 проверен владельцем.

Ветка research/p05-ula05-lightstyle проверяет переключаемые dlight
в Escape1. В [ULA.05](ula/ULA05.md) приведены результаты impact,
сценарий с сигнализацией и ограничения. ULA.06 и Promotion ожидают
завершения проверок.

Run 52280815243 прошёл проверку Escape1. Ветка research/p05-ula05-moving
добавляет привязку ET_LIGHT и Panzerfaust. Протокол проверки и ограничения
описаны в [ULA.05](ula/ULA05.md). ULA.06 пока не активирована.

ULA.06A в research/p05-ula06-visibility использует диагностический F11
и F12 для проверки видимости до источника. Совместимый запуск через
RUN_ULA05.bat. Методика описана в конце [ULA.05](ula/ULA05.md).
Шейдинг кадра сохранён. Приёмка и Promotion ожидаются.

Run 52314995079 проверен на Assault. Ветка research/p05-ula06-occluders
добавляет отдельные целевые пересечения с внеэкранной геометрией.
Ограничения и критерии в [ULA.05](ula/ULA05.md). Приёмка ULA.06A открыта.

### P05 ULA.06A · research/p05-ula06-pairs

Parent 83a597d. Protected P04U Run 52080745692 unchanged.
See docs/ula/ULA05.md for first-hit attribution and automatic NPC pairing.
RUN_ULA05.bat starts Assault in F11. F12 at closed/open door and twice
facing away from live NPCs, 3s apart. Wait 5s, F9 Escape1, turn away near
a lit guard, F12 twice 3s apart, wait 5s and exit normally.
No visible shadow change. ULA.06B pending evidence and user acceptance.

### P05 ULA.06B · research/p05-ula06b-hard

Opt-in hard DXR for tagged direct points. Home Pairs / End Hard at the
same camera, F12 for each. Assault lit door closed/open, then turn away.
F9 Escape1 lit guard and equipment, repeat pair and walk 15s. Leave 3s
between captures, wait 5s before map changes and exit. See docs/ula/ULA05.md.
Pending hardware measurements and visual acceptance. No promotion.

### P05 ULA.06B AUTO · research/p05-ula06b-auto

Parent Hard Run 52461494115. No visible shadow confirmed by the tester.
Do not promote. Run RUN_ULA05.bat, play normally on Assault around doors,
lights and NPCs, then exit normally and send the new ZIP in ula05-results.
No F12 or Home/End needed. Check frame-matched ab_* and ULA06B_GRID,
auto capture save status and frame pacing as described in docs/ula/ULA05.md.
Automatic evidence does not constitute visual acceptance.

### P05 ULA.06B · research/p05-ula06b-reach

Parent AUTO Run 52467670158. Correct missing TLAS readiness on compact
native-only frames. Same shader, same exposure and emitter parameters.
Run RUN_ULA05.bat and play on Assault, including lit areas, moving NPCs
and combat. Exit normally and collect the ZIP. No F12 or mode switching.
Keep ULA.06B open pending hardware and visual confirmation. No promotion.

### P05 ULA.06B · research/p05-ula06b-sunlight

Includes SCREEN ba90533 after REACH 52489277848. Run RUN_ULA05.bat.
Play near moving characters in open sunlight on Assault. Fire near
cover. F9 opens Escape1 for the confirmed cage lamps. Exit normally.
AUTO takes up to four thumbnails per process. No manual capture required.
See docs/ula/ULA05.md for assumptions, source masks and telemetry.
Hardware timing and visible moving silhouettes are still required.
Keep ULA.06C blocked. No promotion.

### P05 ULA.06B · research/p05-ula06b-receivers

One combined candidate after SUNLIGHT Run 52497432669. Includes sparse
lamp and fire controls, RGB solar visibility and skeletal receiver checks.
Launch RUN_ULA05.bat. Play near NPCs in sunlight on Assault and shoot near
cover. F9 opens Escape1 for grilles, fire and doors. Insert opens Crypt2
for torches. F8 retains Factory. Exit normally and send the ZIP from
ula05-results. No manual captures or separate diagnostic run. Check
docs/ula/ULA05.md before acceptance. Keep P04U Run 52080745692 protected.
ULA.06B remains open. No ULA.06C, merge or Promotion.

## Согласованная методика тестирования DarkWolf IceBridge

1. Перед каждым кандидатом сверять SHA и Run родительской сборки, изучать затронутый код, логи и телеметрию предыдущего прогона. Определять, какие вопросы уже закрыты и какие требуют новых измерений.
2. Самостоятельно выполнять все доступные проверки офлайн и в облаке. Проверять математику освещения и теней, геометрию, шейдеры, переходы состояний, отключение функций и регрессии. Воспроизводить дефекты автотестами и проверять исправления. Использовать Windows CI и WARP, сверять собранный ZIP, манифест и контрольные суммы. Указывать, что проверено программно и что требует аппаратного DXR.
3. Объединять совместимые улучшения и диагностику в один кандидат, если результат каждого изменения можно оценить отдельно. Соблюдать порядок и условия приёмки расширенного HANDOFF. Не назначать отдельный игровой прогон для диагностики, которую можно выполнить самостоятельно или совместить со следующим улучшением.
4. Автоматически собирать логи, телеметрию и ограниченное число информативных снимков во время обычной игры. По умолчанию обходиться без ручных переключений режимов и снимков. Передавать владельцу Run, SHA, проверенный архив и краткий сценарий с указанием того, что ещё нужно увидеть или измерить.
5. Оставлять владельцу визуальную оценку, проверку плавности на целевом ПК и окончательную приёмку. Проверять стабильность 75 FPS по времени кадров и редким задержкам, учитывать микрофризы, мерцание, вылеты и визуальные регрессии. Успех CI или WARP сам по себе не подтверждает эти критерии.
6. После прогона самостоятельно сопоставлять данные с предыдущей сборкой. Кратко сообщать выводы, ограничения и следующий шаг. Не повторять уже подтверждённые проверки без конкретной причины. Promotion только после явной приёмки владельцем.

## Обязательный стандарт разработки DarkWolf IceBridge

Применять ко всем последующим этапам и подэтапам MASTER HANDOFF, включая этапы после P05. Приоритет — максимальное качество при минимальном числе тестовых релизов. Сохранять принятые графические эффекты, стабильные 75 FPS и плавность без микрофризов, мерцания и регрессий.

1. Перед каждым тестовым релизом проводить причинно-следственный анализ исходников и всех связанных подсистем. Проследить путь от входных данных до наблюдаемого результата, включая исключения и нагрузку.
2. Объединять технически связанные исправления в одну сборку. Для каждого изменения сохранять возможность независимой проверки.
3. Если анализ обосновывает несколько гипотез, включать в один релиз независимые режимы диагностики. Для каждого определить ожидаемый сигнал и результат, опровергающий гипотезу. Автоматизировать их запуск, где это возможно.
4. Исключить экспериментальные сборки без технической гипотезы, обоснованной анализом кода.
5. Подбирать логи и телеметрию так, чтобы различать первопричины за минимум итераций. Связывать наблюдения с версией, сценой, кадром, режимом и участниками события. Отдельно учитывать стоимость диагностики.
6. Перед выдачей тестового релиза удостовериться, что он исправляет выявленный дефект либо собирает достаточно данных для его целенаправленного устранения.

### P05 ULA.06B · research/p05-ula06b-contrast

Combined candidate based on Receivers 25bb13a, Run 52541420796.
Launch RUN_ULA05.bat. Play near NPCs outdoors on Assault, use F9 for
Escape1 cage lamps and moving doors, then Insert for Crypt2 torches.
No manual captures. Exit normally and collect the ZIP in ula05-results.
Review the controls and limitations in docs/ula/ULA05.md. Keep P04U
Run 52080745692 protected. ULA.06C waits for explicit ULA.06B acceptance.

ULA.06B Overhead follows Contrast be7ba8c (52673905483) on
research/p05-ula06b-overhead. See docs/ula/ULA05.md for the Assault depot
and Crypt2 zombie fire checks. Pending hardware timing and visual acceptance.
P04U 52080745692 remains protected. No promotion or ULA.06C transition.

ULA.06B Universal follows Overhead Run 52678990561 on research/p05-ula06b-universal.
Campaign-wide lamp and flame visibility, opaque props and active Tesla effects
are pending hardware validation. See docs/ula/ULA05.md. P04U is unchanged.

ULA.06B Density on research/p05-ula06b-density follows Universal Run 52713986876
(12ee8c9e1a3df21376d3608b4caf3f88534e3685). Test the high fixtures and Tesla
controls together. See docs/ula/ULA05.md for controls, evidence and limits.
Hardware acceptance is pending. P04U Run 52080745692 remains protected.
No promotion or ULA.06C transition.

### P05 ULA.06B Interim Production

Use the tagged production/p05-ula06b-interim source as the working parent for
subsequent P05 work. The parent test was Density 81c665c, Run 52722581982.
Keep P04U Run 52080745692 as the immutable accepted rollback. This checkpoint
does not close ULA.06B or promote P05. Launch WolfSP.exe directly in a clean
copy with the original data. See docs/ula/ULA05.md for outstanding findings.

ULA.06B Overlap AUTO follows Interim Production 52740699818 on
research/p05-ula06b-overlap. See docs/ula/ULA05.md for Crypt2, Escape1,
Xlabs and controls 16–19. Hardware timing and visual acceptance pending.
Keep both production baselines unchanged. ULA.06C stays gated.

## Обязательное покрытие источников, объектов и поверхностей

Условие владельца действует с ULA.06B на всех последующих этапах MASTER HANDOFF. Codex самостоятельно выявляет пропуски во всей кампании, включая новые карты и изменённые ассеты. Владелец оценивает результат и плавность. Его замечания дополняют ревизию, перечислять вручную источники и предметы ему не требуется.

1. **Инвентаризация.** Автоматически обходить все карты (сейчас 32), активные VFS-ресурсы и переопределения, BSP, модели, материалы, шейдеры, сущности, скрипты и эффекты времени исполнения. Для каждого ассета и его экземпляров независимо определять роли emitter, caster и receiver. Один светильник может излучать свет, а его корпус — отбрасывать и принимать тени. Проверять создание, движение, включение, выключение, разрушение и выгрузку.
2. **Источники.** Каждая физически светящаяся лампа, включая декоративную без штатной light-сущности, должна давать динамический прямой свет и тени. Аналогично проверять солнце, огонь, факелы, разряды, вспышки и прочие источники. Сопоставлять визуальное представление с реальным владельцем энергии. Для отсутствующего владельца восстанавливать источник по подтверждённым данным. Учитывать направление, мощность, состояние, зону действия и запечённый вклад. Не дублировать энергию по числу поверхностей, частиц или связанных сущностей. Не считать каждую яркую текстуру лампой.
3. **Геометрия.** Все физически подходящие объекты и поверхности должны принимать свет и тени, перекрывать свет и давать самозатенение по материалу и геометрии. Проверять мир, мебель, мелкие детали, корпуса и кронштейны, двери, прутья, решётки, гробницы, персонажей, экипировку и внеэкранные препятствия. Проверять объект между источником и приёмником независимо от направления камеры. За пределами светового потока тень от данного источника не добавлять. Отдельно учитывать отверстия, прозрачность и двусторонние материалы.
4. **Доказательство.** До каждого кандидата сравнивать с базой автоматический отчёт по картам, классам и экземплярам. Отдельно учитывать обнаружение, привязку, активацию, попадание в GPU-списки, BLAS/TLAS для геометрии, перекрытие луча и изменение прямого вклада на приёмнике. Фиксировать стабильные ID, карту, кадр, материал, обоснование исключения, пропуски из-за бюджета и неподтверждённые случаи. Для неподвижных и динамических объектов проверять контрольные пары с препятствием и без него. Проверять также чистый запуск без телеметрии. Не считать запись в реестре, ненулевое число лучей или успешный CI доказательством визуального покрытия.
5. **Приёмка.** Исправлять причины на уровне общих правил и добавлять регрессионные тесты по всему классу. Запрещены молчаливое исключение по лимиту, маскировка пропуска глобальным затемнением и объявление непроверенных случаев успешными. Не закрывать ULA.06B с необъяснёнными пропусками прямого света или непрозрачной геометрии. Геометрия излучателей уточняется в ULA.06C, мягкие и контактные тени в ULA.06D, альфа-покрытие в ULA.06E. Проверять бюджет нескольких источников и время кадров с текущего этапа. До ULA.06H и перехода к P06 требуется итоговая сверка полного покрытия, явное согласование исключений владельцем и его приёмка. Сохранять ранее принятые эффекты, 75 FPS и плавность без мерцания и регрессий.

Это обязательный критерий разработки. Полный охват ещё не подтверждён.
