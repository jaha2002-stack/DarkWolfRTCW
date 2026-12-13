# Архитектура IceBridge

Текущий анализ основан на DarkWolfRTCW `53237ee`. [Карта вызовов и GPU-ресурсов](render-graph.md) фиксирует границы оригинального движка, OpenGL shim, AS, DXR shaders и вывода кадра. [Матрица эффектов](effect-matrix.md) связывает объявления с реальным кодом, PSO и уровнем проверки.

Архитектура восстановления для обсуждения по итогам P00:

- Оставить выборку BSP, renderer queues, игровые модули и SDK-контракты RTCW. Установить эталон оригинального поведения при отключённом новом эффекте. Изменения botlib/AAS считать игровыми рисками и проверять отдельно.
- Зафиксировать ownership по кадрам для state tracker, allocator, upload, descriptor heap, scratch/result и SBT. Сначала восстановить корректность повторного использования, затем измерять overlap.
- Определить общий GPU contract: origin и winding 3×4 transforms, instance/surface IDs, masks, winding/cull, scene color, geometric/shading normal, world position, depth, motion, exposure. Согласовать форматы, layout offsets и resets только после захвата существующего пути.
- Статические world и динамические entity instances должны иметь измеряемое покрытие независимо от camera-visible list. Зафиксировать правила для thin geometry, transparent, first-person view weapon и alpha-tested materials.
- Выход DXR хранить в собственном ресурсе с известным состоянием. Явно согласовать очередность lighting, post/upscale, transparent, native depth, UI, Present. Точный план изменения требует gate P02 и совместимости OFF/ON.

Утверждённых изменений runtime ABI после P00 пока нет. Решения и основания — [DECISIONS.md](DECISIONS.md).

## База и телеметрия P01

P01 фиксирует в `src/` эффективные исходники, которые рецепт Lab компилировал для принятого P00. Исторические патчи и snapshots хранят происхождение изменений. Проверка HLSL сравнивает shader source с испытанным `32278d7`. Манифест пакета связывает Git SHA, активные файлы, версии toolchain и бинарники.

Для диагностики D3D12 timestamp query slots принадлежат своему списку DXR или слоту backbuffer и защищаются существующим fence. После его завершения профиль читает результат из readback. CPU измеряет интервалы Present, ожидания DXR и компиляции. Телеметрия включается лаунчером. GPU validation и DRED запускаются отдельно, чтобы их накладные расходы не попадали в базовые замеры.
