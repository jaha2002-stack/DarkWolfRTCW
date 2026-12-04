# Базовые измерения

P00 подтвердил короткий запуск на Windows 11 с RTX 3060 Ti и вывод при 1280×720. Базовые CPU/GPU frame times и бюджеты ожидают аппаратного прогона P01. [Протокол P01](p01/BASELINE_RU.md)

| Вход DXC lib_6_3 | SHA-256 извлечённого UTF-8 HLSL |
|---|---|
| Raw DarkWolfRTCW `53237ee`, raw Reference `229cd5d` | `beb7fd618a43587ba2adb73079153c721f50e200b3b1778f2c8228bc2be8566c` |
| Lab — пять chunks, 28 687 байт | `dc9e65264c195ef8535b111390df84d5d2749c3ea87f56c743b03c36128c9c4f` |
| TrueRT, временный index после 00–14 | `668df84ffcac6b2d5e279125cb8cb6b4f35213cda107d3ad75046a118e70c6a2` |

Linux DXC — релиз `v1.8.2505.1`, build `4950-b106a961`; `lib_6_3 -Zi -Qembed_debug -O3 -all_resources_bound`. Хеш HLSL отражает текст. DXIL с debug info может зависеть от пути файла и версии инструмента. В Windows manifest записать точные MSVC, SDK, DXC, compiler flags, hashes HLSL/DXIL и артефакта.

Собирать raw frame times, median/P95/P99, 1% low, CPU/GPU, VRAM peak, GPU timestamps и длительности stalls/compilation/AS build+update/dispatch/denoise/composite/present. Сначала native render одинакового разрешения, потом отдельная серия upscaling. Frame Generation исключён из native сравнения. Подробные параметры прогона — [TEST_PROTOCOL.md](TEST_PROTOCOL.md).

Предварительные пороги ждут утверждения после замера. При новом эффекте OFF median не хуже 2%, P99 не хуже 5% и без новых заметных фризов. При ON отдельный утверждённый бюджет, ориентир 16,67 мс для 60 FPS при достижимости. Сравнивать с последней принятой сборкой и исходным baseline, чтобы учесть накопленные регрессии. Учитывать шум и дисперсию, повторять замеры при неоднозначном результате.

В P01 timedemo воспроизводит клиентские снимки одного маршрута. Его замеры покрывают рендеринг и вывод кадра. Стоимость работы серверного AI и полного прохождения кампании измеряется отдельно в игровых прогонах.
