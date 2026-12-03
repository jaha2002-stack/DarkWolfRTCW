# P00 — проект протокола проверки на Windows/DXR

## До запуска

1. Взять Windows x64 Release CleanVisual RT Effects Lab из [прогона 47058579240](https://github.com/jaha2002-stack/DarkWolfRTCW/actions/runs/47058579240). Исходники Lab, workflow, скрипты, патчи и игровые профили совпадают с утверждённым кандидатом `b169834def63b056e4f06beaf63d997ce1bd43dc`. CI собрал их с `main` на `53237ee1cad2186365bf61f381cee130de905f41`; состояние и manifest см. в [статусе](STATUS.md). Записать идентификатор CI и SHA-256 ZIP, `WolfSP.exe`, DLL, DXC, HLSL и CFG. Использовать оригинальные PK3 владельца. Отдельно повторить с Debug/validation для GPU-журнала; замеры вести на Release без GPU validation.
2. Положить runtime в отдельную папку с `main`, нужным CFG и ресурсами. Скопировать [p00-raster.cfg](../test-cfgs/p00-raster.cfg) и [p00-dxr.cfg](../test-cfgs/p00-dxr.cfg) в `main` распакованной сборки рядом с `dxr_lab_common.cfg`. Файлы отличаются только значением `r_dxr`, используют native resolution и запускают `escape1`. Включать остальные эффекты осознанно, фиксировать `r_dxrNativeResolution 1` для native прогона. Проверить чтение каждого CVAR. Профиль со FreezeScene, одним светом или ограниченной геометрией использовать только для диагностики.
3. Сохранить одинаковые сейвы и маршрут камеры. Начать со статичного кадра в `escape1`, повторить после открытия двери или при движении солдата. На следующих прогонах зафиксировать точки T02–T10 и Rend2-сцены с владельцем. Записать SHA ресурсов, FPS cap/VSync, разрешение, FOV, экспозицию, текстуры, power plan, seed, драйвер, Windows build и VRAM. Если маршрут требует save, передать тот же файл как `-SavePath` и загрузить `p00start` из меню. Для первого smoke test достаточно пройти одинаковый маршрут от точки появления.

## Первый аппаратный прогон

Из корня checkout, PowerShell 7. Перед каждым запуском закрыть предыдущий экземпляр игры. Скрипт завершит сбор архива после выхода из игры.

```powershell
./scripts/collect-p00-windows.ps1 -GameRoot 'D:\DarkWolfLab' -Profile p00-raster.cfg -Label T01-off
./scripts/collect-p00-windows.ps1 -GameRoot 'D:\DarkWolfLab' -Profile p00-dxr.cfg -Label T01-on
```

Коллектор запускает игру с одним `+exec` и отдельным `fs_homepath`, хеширует используемые файлы и сохраняет CFG, метаданные оборудования, exit code и свежие engine logs в ZIP. С `-SavePath` он копирует заданный save в изолированный профиль и сохраняет только его SHA-256 в ZIP. Значение `AdapterRAM` из CIM справочно; фактическую VRAM записать из инструмента GPU. Пустой engine log и ошибочный exit code считаются неполным результатом. ZIP не включает PK3, DLL, сейвы и произвольные дампы.

Для Reference EXP22.9 дополнительно есть [штатный коллектор](https://github.com/jaha2002-stack/DarkWolf-Clean-Visible-Reference/tree/241f92f8a4f4a68dda94f57568ac4ee3cb1af933/ci/exp22_9/runtime_tools). Использовать только с соответствующим runtime. По коду он перемещает прежние engine logs в backup и собирает доступные crash dumps; запускать на отдельной копии. Проверить содержание архива перед передачей.

Получить PIX/Nsight capture кадра ON и OFF и сохранить активный адаптер/LUID и `D3D12_FEATURE_D3D12_OPTIONS5.RaytracingTier` для устройства процесса. Лист адаптеров в ZIP не подтверждает устройство процесса и tier. В ON найти BLAS/TLAS, `DispatchRays`, размеры запуска, факт записи UAV и последующий composite/Present. На OFF проверить отсутствие целевого dispatch при сохранении raster path. Повторить на двери/персонаже; проверить изменение тени и instance state. При device removed приложить first HRESULT, DRED breadcrumbs/page fault и последнюю стабильную сцену. Просмотреть логи и capture перед передачей владельцу.

## Приёмка и полный прогон

1. Пройти [T01–T12](REGRESSION_MATRIX.md). Для T09 и T10 проверить явные причины fallback, сохранение всех источников и рост VRAM. Успешный exit сам по себе не заменяет проверку кадров и DRED.
2. Для сравнения OFF/ON и комбинации всех принятых эффектов делать одинаковый прогрев и минимум три прогона. При большом шуме увеличить число повторов. Сохранить сырые frametimes и GPU timestamps для AS/dispatch/resolve/Present, сравнить с [порогами](PERFORMANCE.md) и рассчитать накопленную дельту.
3. В отчёте связать точные SHA и конфиги с результатами PASS/FAIL/NOT RUN, сценами, capture и manifest. Записать качество, стабильность и производительность отдельно. Эталон и accepted SHA фиксируются после явного принятия владельцем.

На P00 проверены синтаксис PowerShell и сценарий упаковки с тестовым процессом в Linux. Запуск на Windows и сбор оборудования предстоит проверить. Коллектор включает developer/logfile для диагностики. Для сравнения frametimes снять отдельный прогон Release с согласованным уровнем логирования.
