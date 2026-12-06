# Статус DarkWolfRTCW

| Этап | Статус | Доказательства |
|---|---|---|
| P00 | `ACCEPTED` | Владелец принял аудит 2026-12-04. База P01 — испытанный на ПК Windows Release `32278d7`. Видимость теней остаётся открытым дефектом DW-13. [Отчёт](p00/SHADOW_COMPOSITE_RU.md#аппаратный-ab-2026-12-04) |
| P01 | `ACCEPTED` | 2026-12-04 владелец принял аппаратный baseline на `4a77838`. Три Raster и три DXR на одном timedemo завершились с кодом 0. [Аппаратный отчёт](p01/BASELINE_RU.md#завершённый-аппаратный-baseline) |
| P02 | `PENDING_HARDWARE` | Владелец подтвердил исправление декалей и отсутствие ряби в проверенных сценах на `58dedf6`. На `0537ad5` досветка присутствовала во всех сводках, появились потери видимости теней решётки и клетки и прямоугольная тень у факела. Ожидаются проверка нового положения света, теней и пламени, save/load, полный T10 и приёмка. [Проверка регрессии теней](p02/SHADOW_REGRESSION_RU.md) |
| P03–P13 | `PLANNED` | Gates в handoff v1.0. |

Исходный SHA исследования `53237ee1cad2186365bf61f381cee130de905f41`; поддерживаемая ветка аудита `research/icebridge-recovery`. История принятия: P00 — Go, 2026-12-04, тестовый runtime `32278d71a69de5b4f232b1edc545d2634a3a4e5d`. P01 — Go, 2026-12-04, тестовый runtime `4a778383c8faeb51b1f0959e4629fc5499dc136d`. Windows CI history и SHA кандидатов — [audit.md](audit.md).

## Windows Lab для проверки P00

- [Release ZIP](https://github.com/jaha2002-stack/DarkWolfRTCW/actions/runs/47058579240/artifacts/15697005579), 14 529 504 байта. GitHub сообщает SHA-256 `b69a536c0e837773c76b93e03a62306a53050690dcb76883a638406cee9459d9`. [Прогон 47058579240](https://github.com/jaha2002-stack/DarkWolfRTCW/actions/runs/47058579240) подтвердил наложение патчей, проверку исходников, компиляцию DXC, сборку MSBuild и загрузку артефакта. Облачная среда получила метаданные, но хранилище артефактов вернуло HTTP 403 на скачивание. Хеш и содержимое ZIP независимо не проверены.
- [Debug 47058647762](https://github.com/jaha2002-stack/DarkWolfRTCW/actions/runs/47058647762) подтвердил проверку исходников и компиляцию DXC. На шаге сборки runtime получен exit code 1. Диагностический ZIP не создан; аннотация GitHub не содержит первичного сообщения MSBuild, журнал недоступен из облачной среды.
- Оба запуска использовали `main` на `53237ee1cad2186365bf61f381cee130de905f41`. Изменения от выбранного `b169834` относятся к handoff и отдельному AppVeyor. Входы Lab и GitHub workflow совпадают. [Как проверить Release на ПК](TEST_PROTOCOL.md).

### Первый запуск на ПК владельца

DXR OFF завершился с `-1073741515` (`0xC0000135 / STATUS_DLL_NOT_FOUND`) до engine log. В Release packaging подтверждён пропуск `sl.interposer.dll`, хотя IceBridge линкуется с Streamline. Исправленный набор и рецепт сборки включают `sl.interposer.dll` и `sl.common.dll` с лицензиями. SHA-256 обеих DLL совпал побайтно с production-файлами из официального [NVIDIA Streamline SDK 2.10.3](https://github.com/NVIDIA-RTX/Streamline/releases/tag/v2.10.3), сам архив SDK проверен по опубликованному SHA-256. Лаунчер проверяет файлы и Microsoft Visual C++ x64 и прерывает парный прогон при сбое DXR OFF. Повторный запуск на ПК ожидается. [Windows CI 47067636731](https://github.com/jaha2002-stack/DarkWolfRTCW/actions/runs/47067636731) на `85160da` прошёл и загрузил [исправленный Release ZIP](https://github.com/jaha2002-stack/DarkWolfRTCW/actions/runs/47067636731/artifacts/15699973438). GitHub сообщает SHA-256 `29dabc6121ee0bf2914940dd4a46671f3b2d6db1fc2ac357f8c3fa9f760f1b80`. Для уже распакованного пакета достаточно обновить [набор P00](p00/DarkWolf-P00-Test-Tools.zip).

### Парный аппаратный прогон, 2026-12-03

- Три ранних OFF запустились с `0xC0000135` и без engine log. В последующей паре файл `WolfSP.exe` тот же (SHA-256 `56f1b01a28c21ab62e76c52549d19be9a4d0031440ec73e365ac5bead7cd425d`), Streamline DLL присутствуют в обоих inventory.
- OFF: `084437676Z-T01-off`, Windows 11 build 26300, RTX 3060 Ti в системном inventory. `escape1` загрузилась, четыре F12 снимка, штатный выход. Подтверждён smoke test OFF.
- ON: `084657120Z-T01-on`. После загрузки `escape1` лог сообщает `Fence wait timeout` в Lab raylight. `0x887A0006` передаёт сама ветка таймаута, а `GetDeviceRemovedReason()` в тот момент вернул `S_OK`. На последующем `CreateGraphicsPipelineState` в shim, строка 4081 материализованного Lab, диалог показал `0x887A0005 / DXGI_ERROR_DEVICE_REMOVED`. Первопричина и конкретная очередь работы на первом таймауте пока не установлены. T01 ON — FAIL, P00 ожидает аппаратного подтверждения.
- Диагностический Release с одним запуском ON включает DRED при запуске `RUN_P00_DXR_DIAGNOSTICS.bat`, логирует tier/LUID, ожидание fence с именем этапа и первые незавершённые DXR/raster команды при device removal. [Windows CI 47070278511](https://github.com/jaha2002-stack/DarkWolfRTCW/actions/runs/47070278511) прошёл; [диагностический ZIP](https://github.com/jaha2002-stack/DarkWolfRTCW/actions/runs/47070278511/artifacts/15701142464) собран из `60ceb4c`. GitHub SHA-256 `0c0c72950240bf41f543bee24da71268c0a75713f300c03885cd9a00789c5dd9`. Настройки эффектов, таймауты, правила ожидания и HLSL оставлены прежними. Снимки и локальные JSON владельца в Git не загружены.

### Диагностика DRED и исправление Lab

- Прогон `091047189Z-T01-on-dred` подтвердил создание DXR device (`RaytracingTier=12`) и отправку первого `DispatchRays` 1280×720. При ожидании BLAS fence 4 был завершён только fence 2; lighting fence 3 оставался незавершённым. DRED показал следующий opcode 34 (`DISPATCHRAYS`) и несколько командных списков, ещё не начавших исполнение (opcode 46). `GetDeviceRemovedReason=0x887A0006` (DEVICE_HUNG), DRED не указал ненулевой адрес page fault.
- Исправлены два нарушения срока жизни ресурсов в Lab. `2cb10bf` переносит запись lighting constants/resolve/light upload исключительно в `LightingExecute` после существующего ожидания предыдущего dispatch fence. `9d7f98f` сохраняет заменённые BLAS, пока не завершится TLAS, который на той же очереди идёт после предыдущих dispatch. Старый TLAS может читать прежний BLAS также в промежуточном кадре без перестроения.
- Профиль, рабочее разрешение, число лучей, таймауты и HLSL сохранены. Linux verifier проходит на материализованном Lab и отклоняет отдельно подставленные early upload и early BLAS release. DXC подтвердил HLSL с прежним SHA-256 `dc9e65264c195ef8535b111390df84d5d2749c3ea87f56c743b03c36128c9c4f`. Windows CI [47074055728](https://github.com/jaha2002-stack/DarkWolfRTCW/actions/runs/47074055728) прошёл на `9d7f98f`. [ZIP для проверки](https://github.com/jaha2002-stack/DarkWolfRTCW/actions/runs/47074055728/artifacts/15703745659), SHA-256 по метаданным GitHub `1108184c12b0e4b52b05ae21de798ab20d1ed6e3ec14077dc9f910eecf5299c6`. Повтор аппаратного ON прогона необходим для подтверждения устойчивости.

### Визуальная проверка на `9d7f98f`

- По отчёту владельца, DXR ON загрузил `escape1`, отправил первый `DispatchRays` при 1280×720 и завершился с `exitCode: 0`. У движущихся дверей не было заметных теней, у факелов при движении появилась тёмная рябь. Результат запуска подтверждён владельцем, визуальная проверка не пройдена.
- В Lab загрузчик BSP регистрирует все подходящие поверхности с единичной трансформацией, в том числе поверхности подмоделей. Видимый brush model отдельно отправляет поверхности с трансформацией сущности. Наличие обеих копий в исходниках подтверждено, попадания в каждую копию на `escape1` предстоит измерить.
- В штатном профиле `r_dxrBuildInterval 2` позволяет переиспользовать TLAS между обновлениями. HLSL смешивает освещённый результат с 65% растрового цвета, затем shim копирует результат в scene color и отрисовывает последующие прозрачные слои. Отдельные виды показывают, на каком этапе теряется тень. [Протокол проверки](TEST_PROTOCOL.md#диагностика-теней-в-одном-сеансе)
- Диагностический Release на `75c00b9`: материализация Lab, проверка исходников, DXC, MSBuild и загрузка артефакта прошли в [CI 47081903702](https://github.com/jaha2002-stack/DarkWolfRTCW/actions/runs/47081903702). GitHub сообщает SHA-256 `be60f976bfcee618758cba57e254316dbb06e619a95bddb31b3a99385d2641f0`. Скачивание из облака вернуло HTTP 403, побайтовая проверка ZIP не выполнена. Нужен один визуальный прогон с `RUN_P00_SHADOW_DIAGNOSTICS.bat`. [Диагностический ZIP](https://github.com/jaha2002-stack/DarkWolfRTCW/actions/runs/47081903702/artifacts/15705903214)

## Предложение по первым трём этапам

| Этап | Объём и зависимости | Gate |
|---|---|---|
| P01 | Средний: воспроизвести выбранный runtime, один pipeline manifest, два Windows x64 профиля, log/counters/HRESULT и фиксированные сцены. Ориентир 2–4 рабочих дня после доступного Windows runner и артефакта владельца. | Воспроизводимые Release/Debug, boot, карта, адаптер/tier, OFF/ON, baseline и логирование. |
| P02 | Высокий: собрать timeline allocators/uploads/descriptors/SBT/AS, проверить единого владельца transitions, устранить подтверждённые причины TDR; ориентир 4–8 рабочих дней после принятия P01 и доступа к capture. | Фактический hardware dispatch и корректный кадр. T01/T07/T08/T10 без TDR/removed. |
| P03 | Высокий: статические/динамические BLAS, устойчивые IDs, brush/animated/off-screen, transforms и обновление ресурсов при смене карты. Ориентир 4–8 рабочих дней после принятого P02. | T03/T04, отсутствие пропусков поверхностей и измеренный AS cost. |

Это предварительная оценка инженерного объёма без ожидания ПК, CI или повторной приёмки. Порядок и scope менять после диагностики с явной записью решения.
