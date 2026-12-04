# P02. Управление ресурсами D3D12 и стабильность DXR

P01 принят владельцем 2026-12-04. Исходный runtime P02 совпадает с `p01-baseline` на `4a778383c8faeb51b1f0959e4629fc5499dc136d`. Работа ведётся в `research/p02-dxr-lifetime`. DW-13 остаётся открытым для решёток, дверей, факелов и других источников и объектов.

## Владение ресурсами

| Ресурс | Порядок записи, reuse и освобождения |
|---|---|
| Direct Queue, кадр окна | Raster, BLAS, TLAS, lighting и композит используют одну Direct Queue. Fence кадра сигнализируется после фактической отправки списка кадра, в том числе при отвязке окна. Frame allocator и upload storage привязаны к слоту backbuffer. CPU ждёт fence этого слота перед reset. |
| Промежуточная отправка Raster | Загрузка большого объёма данных, readback и подготовка G-buffer для DXR используют существующие синхронные участки. Их ожидания проходят через общий проверяемый helper. Профилирование использует существующие fences и не добавляет ожиданий. |
| Текстуры и shader-visible SRV | Пока идут запись или отложенные draw batches, снятые ресурсы и индекс SRV остаются в очереди освобождения. Следующий сигнал после отправки присваивает им fence. Смена формата, размера или component mapping получает отдельный слот. Старый слот возвращается после завершения fence. |
| BLAS, TLAS и scratch | Результат BLAS становится готовым после его fence. TLAS instance upload и scratch переиспользуются после fence предыдущей сборки. При росте обновляется ёмкость неактивного TLAS. Активный TLAS остаётся доступным предыдущему dispatch и refit. Заменённые BLAS живут до успешной публикации следующего TLAS. Scratch учитывает размеры build и update из prebuild. |
| Lighting, G-buffer и resolve | Raster отправляет переходы G-buffer в `NON_PIXEL_SHADER_RESOURCE` до DXR. DXR ставит UAV barrier после dispatch и возвращает итог в `PIXEL_SHADER_RESOURCE`. Композит читает итог на той же очереди. Единственный набор DXR descriptors и constants переписывается после lighting fence. Замена raw/history textures также проверяет этот fence. |
| SBT и root signature | Три таблицы по одной записи с размером `D3D12_RAYTRACING_SHADER_RECORD_BYTE_ALIGNMENT`. Их committed buffers дают выравнивание адресов начала таблиц по `D3D12_RAYTRACING_SHADER_TABLE_BYTE_ALIGNMENT`. SBT строится один раз на устройство и живёт вместе с RT state object, lighting root signature и heap. Constant buffers используют адреса committed buffers. Runtime layout, register binding и HLSL сохранены. |
| Смена карты | Очистка AS ждёт последний сигнал DXR на общей очереди. После успешного завершения очищаются AS и instance upload, сбрасывается история и валидность прежнего lighting output. Ошибка fence сохраняет ресурсы до teardown и логируется. |
| Resize и `vid_restart` | Resize освобождает буферы размера окна после drain, сбрасывает историю. Итог освещения принадлежит окну. Последний WGL-контекст освобождает DXR, PSO, SRV и связанные D3D12 объекты, даже после явной отвязки. Новый контекст проходит создание устройства и DXR заново. |

Проверяемые ожидания отличают `UINT64_MAX` от завершившегося fence. Ошибки `Signal`, `SetEventOnCompletion` и Windows wait фиксируются со стадией и HRESULT. Raster имеет предел 30 секунд для одного ожидания и прекращает работу после ошибки очереди. DXR safe mode сохраняет настроенный timeout. Ошибка DXR запрещает дальнейшее переиспользование его GPU work до перезапуска рендерера. Это аварийная ветка. Если она сработала в тесте, gate провален.

## Телеметрия и приёмка

- `frame_id` соответствует кадру, в котором timestamp был записан. `wall_ms` у GPU-замера означает момент чтения. `gpu_blas_ms`, `gpu_tlas_ms`, `gpu_dispatch_ms`, при активном resolve — `gpu_resolve_ms`. `cpu_blas_path_ms`, `cpu_tlas_path_ms`, `cpu_main_list_wait_ms`, `cpu_frame_slot_wait_ms`, `present_cpu_ms` и `frame_ms` помогают локализовать CPU cost. CPU path включает собственные fence waits, поэтому складывать эти времена некорректно.
- Лог содержит lifecycle, отправку первого dispatch на каждом устройстве и DXR/D3D12 HRESULT. Завершённый GPU timestamp `gpu_dispatch_ms` подтверждает исполнение на оборудовании. В текущем профиле soak после первых 3000 кадров записывается каждый 31-й кадр, выборки VRAM пишутся с прежней частотой. Полный CSV для повторения timedemo по умолчанию сохраняется.
- В P01 на кадрах маршрута 284 и 552 повторялись задержки 32–38 мс. Причина остаётся неподтверждённой. Для сопоставимых данных нужно воспроизвести ту же запись и привязать BLAS/TLAS, main wait, dispatch и Present по `frame_id`. Изменение P99 требует сравнения на том же ПК и маршруте.
- Условия P02 берутся из handoff. Требуются T01/T07/T08/T10 на Windows с аппаратным DXR, без TDR, device removal/timeout, необъяснённой потери изображения или роста VRAM. Режимы и шаги описаны в [сценарии Windows](STABILITY_RU.md). Пройденный CI подтверждает сборку и состав пакета. Native/scaled barriers, режимы сторонних upscalers и длительный профиль VRAM требуют Windows с GPU.


## Сборка для проверки

Исходники `307913740cbe61bed2df954bb7cab6d87f0cd8a2` собраны в Windows x64 Release и Debug. CI подтвердил статические проверки Lab, совпадение SHA-256 HLSL, компиляцию DXC и точный список файлов обоих пакетов. Локальная проверка helper с подставным fence покрыла завершение, device removal, timeout, ошибку регистрации события и ложное пробуждение. [Windows CI](https://github.com/jaha2002-stack/DarkWolfRTCW/actions/runs/47301651247) · [PR #2](https://github.com/jaha2002-stack/DarkWolfRTCW/pull/2)

- Release, 13 280 302 байта, SHA-256 по метаданным GitHub `241c713e5a27d65e680c70ac52c28891e979711e76d6814091de34cd7470fa60`. [Скачать Release](https://github.com/jaha2002-stack/DarkWolfRTCW/actions/runs/47301651247/artifacts/15823872912)
- Debug, 19 059 593 байта, SHA-256 по метаданным GitHub `6e0423ad6e14638745423995142707903d8e6de284630826712e12715824e157`. Нужен для отдельной проверки с GPU-based validation. [Скачать Debug](https://github.com/jaha2002-stack/DarkWolfRTCW/actions/runs/47301651247/artifacts/15823269688)

Облачная среда получила метаданные, а сервер хранения ответил HTTP 403 на скачивание Release. Проверка ZIP внутри CI прошла. Windows DXR и оригинальные игровые PK3 в облачной среде недоступны. Аппаратный результат P02 ожидается.

[Результаты первого аппаратного сеанса, 2026-12-04](HARDWARE_2026-12-04_RU.md)
