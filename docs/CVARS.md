# P00 — настройки рендеринга

Проверять значение в консоли и его чтение C++/HLSL на конкретном SHA. RTCW может сохранить произвольное значение через `set`, даже если сборка его не читает.

| Вариант | Подтверждённые примеры и область |
|---|---|
| Raw HEAD | `r_dynamiclight` по умолчанию 1, фильтрует обычные point lights в [tr_scene.cpp](../src/renderer/tr_scene.cpp#L319); в `src/` отсутствуют регистрации семейства `r_dxr*`. `r_mode`, `r_picmip` и другие raster-настройки замораживаются для benchmark. |
| Lab | Источник имён — [override tr_init.cpp](../source-overrides/src/renderer/tr_init.cpp) и [Lab docs](../README_DXR_CLEANVISUAL_RT_EFFECTS_LAB_RU.md). В серии `r_dxr*` отдельные shadow, sun, AO, GI, reflections, denoise, temporal, post, debug. Сверять `main/dxr_lab_*.cfg` именно с Lab output. Native profile использует `r_dxrNativeResolution 1`. |
| TDRSafe | [smooth CFG](../test-cfgs/dxr_play_tdrsafe_smooth.cfg): режим 4, `r_dxrFreezeScene 1`, `r_dxrBuildInterval 9999`, 128×72, `r_dxrMaxWorldMeshes 128`, `r_dxrMaxLights 1`, один shadow sample, `r_dxrAOSamples 0`, `r_dxrSkySamples 0`. Fast — 96×54 и 96 meshes. Оба только для диагностической изоляции, исключены из штатного сравнения качества и FPS. |
| TrueRT | Патчи 13/14 и [M2/M3 README](../README_DXR_TRUERT_M2M3_FINAL_RU.md): `r_dxrRTStrength`, `r_dxrSpecularStrength`, `r_dxrReflectionStrength`, `r_dxrShadowStrength`, `r_dxrDenoiseStrength`, `r_dxrTemporalStrength`, `r_dxrGIStrength`. History и material-lite действуют лишь после применения соответствующего стека. |
| Reference Exp19.1 / EXP22.9 | Использовать CFG из соответствующего проверенного runtime и manifest. `EXP22_9_PERF` описывает counters; число 24 в source contract — dynamic BLAS budget, не ограничение числа lights. Задержка апдейта поверхностей под нагрузкой требует T04/T09. |

Каждый принятый эффект должен получить запись OFF/ON, зависимостей, fallback и режима диагностики. При падении бюджета не менять FOV, текстуры, экспозицию, свет или разрешение без согласования.

Windows-профили P01 компилируют [канонические CVAR](../src/renderer/tr_init.cpp). `p01-raster.cfg` и `p01-dxr.cfg` используют один `p01-common.cfg` и один timedemo. Профиль фиксирует окно 1280×720, native render, один render thread и выключенный лимит FPS. Настройки рендеринга для диагностики теней описаны в [P01](p01/BASELINE_RU.md).

В тестовом профиле P02 `r_dxrFallbackLight 1` включает свет, привязанный к камере. Его слот выделяется отдельно от `r_dxrMaxLights`, который ограничивает источники карты. Профиль сохраняет радиус 900 и интенсивность 8. Настройки выключения динамического света продолжают действовать. [Проверка P02](p02/CAMERA_LIGHT_RU.md)
