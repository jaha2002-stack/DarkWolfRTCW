# P00 — карта рендеринга DarkWolfRTCW

Область — `53237ee1cad2186365bf61f381cee130de905f41`, исходники до применения kits. Это порядок по коду; GPU capture потребуется для подтверждения фактического кадра.

```mermaid
flowchart TD
    View["RTCW refdef и sorted draw surfaces"] --> Opaque["RB_DrawSurfs → RB_RenderDrawSurfList → opaque IceBridge MRT"]
    Map["RE_LoadWorldMap: BSP faces, grids, triangle soups"] --> AS["Dirty BLAS → TLAS"]
    View --> Dyn["RB_UpdateDXRMesh / RB_UpdateDXRInstance"]
    Dyn --> AS
    Lights["BSP rect lights + RE_AddLightToScene point lights"] --> RT
    Opaque --> Inputs["Scene color, normal/flag, position, depth"]
    Inputs --> RT["glLightScene → glRaytracingLightingExecute → DispatchRays"]
    AS --> RT
    RT --> Lit["Lighting UAV, UAV barrier, SRV + отдельная ветка CopyResource"]
    Lit --> Composite["PSCopy или lighting напрямую в DLSS RR"]
    Composite --> Native["Resolve / upscale / blit + native depth"]
    Native --> UI["Остальные blend passes и UI"]
    UI --> Present["RB_SwapBuffers → QD3D12_EndFrame / Present"]
```

| Узел | Код и контракт |
|---|---|
| Вход игры | [tr_main.cpp](../src/renderer/tr_main.cpp#L1585) `R_AddDrawSurf` несёт shader, light/fog, surface ID, DXR mesh и geometry flag; [tr_cmds.cpp](../src/renderer/tr_cmds.cpp#L227) ставит команды в очередь. [tr_world.cpp](../src/renderer/tr_world.cpp#L419) использует raster PVS/frustum. |
| WGL → D3D12 | [gl_d3d12wgl.cpp](../src/opengl/gl_d3d12wgl.cpp#L66) инициализирует shim и DXR. [gl_d3d12shim.cpp](../src/opengl/gl_d3d12shim.cpp#L3384) вызывает `D3D12CreateDevice(nullptr, D3D_FEATURE_LEVEL_11_0,...)` и создаёт direct queue. `glRaytracingInitCmdContext` запрашивает DXR interface и использует ту же очередь. Проверки `OPTIONS5.RaytracingTier` и явной записи адаптера в raw тракте не найдено. |
| Raster G-buffer | [gl_d3d12shim.cpp](../src/opengl/gl_d3d12shim.cpp#L1242) `kQuakeWrapperHLSL`, D3DCompile shader model 5. `VSMain` → `PSMain`, `PSMainAlphaTest`, `PSMainUntextured` через variant PSO. Scene color R8G8B8A8_UNORM, normal+geometry flag и world position RGBA16F, velocity MRT, depth DSV/SRV. Цвет уже содержит raster stages, его семантика требует проверки перед PBR. Alpha test raster существует отдельно. Прозрачные PSO маскируют запись normal/position/velocity. |
| Статическая геометрия | [tr_bsp.cpp](../src/renderer/tr_bsp.cpp#L2428) `R_CreateRaytracingWorldMeshes` при загрузке карты проходит world surface array отдельно от текущего raster PVS, создаёт меши SF_FACE/SF_TRIANGLES/SF_GRID, identity instances. Исключает NODRAW, ALPHASHADOW, sky и fog. Проверка границ world/brush submodels и дублей нужна на движущейся двери. |
| Динамическая геометрия | [tr_backend.cpp](../src/renderer/tr_backend.cpp#L993) передаёт позиции и индексы tess surfaces, использует `mesh->cachedFrame` до выбора surface, собирает 3×4 transforms в `RB_CopyModelMatrixToDXRTransform`. Это зависит от draw list. Нужны проверки движения дверей, multiple surfaces и off-screen animated casters; `instanceID=0` на вызовах backend не даёт полноценного material mapping. |
| Свет | [tr_bsp.cpp](../src/renderer/tr_bsp.cpp#L416) строит persistent rect из BSP material light с эвристическими цветом/геометрией. [tr_scene.cpp](../src/renderer/tr_scene.cpp#L319) `RE_AddLightToScene` добавляет DXR point light после `r_dynamiclight`/force checks; оригинальная запись raster light находится в `#if 0` в этой функции. `glRaytracingLightingClearLights(false)` чистит временные. Лимит 256 в [opengl.h](../src/opengl/opengl.h#L1622), устойчивых ID и production clustering нет. |
| BLAS/TLAS | [gl_d3d12raylight.cpp](../src/opengl/gl_d3d12raylight.cpp#L873) группирует dirty BLAS, выбирает BUILD/UPDATE, ведёт scratch/result buffers и UAV barriers. `glRaytracingBuildSceneInternal` переиспользует TLAS при допустимых условиях, собирает instance desc и обновляет TLAS. DXR списки BLAS, TLAS и lighting имеют отдельные allocators на общей direct queue. Очерёдность GPU не охраняет CPU reuse allocator/upload/descriptor. |
| Точка RT | [tr_backend.cpp](../src/renderer/tr_backend.cpp#L1222) первый подходящий sort > SS_OPAQUE, отдельная команда `RB_Raytrace` в очереди для неисполненного hook. [cg_draw.cpp](../src/cgame/cg_draw.cpp#L3606) вызывает `RenderRaytracing` через клиентский мост после `R_RenderScene` и до 2D HUD; при fallback команда следует после уже выданных 3D draw surfaces. Оба пути делают `glFinish`. [glLightScene](../src/opengl/gl_d3d12shim.cpp#L9483) build scene, flush batches, SRV-переходы входов и `QD3D12_ExecuteMainCommandListAndWait` перед внешним DXR list. |
| DXR PSO/SBT | [gl_d3d12raylight.cpp](../src/opengl/gl_d3d12raylight.cpp#L2359) DXC `lib_6_3`, global/local root signatures, SBT `RayGen`, `ShadowMiss`, `ShadowHitGroup` с `ShadowClosestHit`. [LightingExecute](../src/opengl/gl_d3d12raylight.cpp#L2732) SRV TLAS/G-buffer/lights, CBV, UAV output, `SetPipelineState1`, `DispatchRays(renderWidth,renderHeight,1)`. `RayGen` читает G-buffer, вызывает `TraceRay` для visibility; inline `RayQuery` и any-hit отсутствуют. |
| Composite / native phase | DXR после UAV barrier может делать `CopyResource` прямо в swap-chain, затем переводит output в PS SRV. Shim затем помечает output как UAV и запрашивает переход в SRV; расхождение важнее художественных настроек. [Shim](../src/opengl/gl_d3d12shim.cpp#L9601) вызывает пустой standalone denoise hook, затем `postCopyPSO` или ветку RR, `QD3D12_ResolveSceneToOutputAndEnterNativePhase`, копирует depth для native phase. Verify T06/T08 при выключенном и включённом upscaler; порядок UI зависит от ветки resolve. |
| Present | [tr_backend.cpp](../src/renderer/tr_backend.cpp#L1793) `RB_SwapBuffers` → GLimp WGL → [shim](../src/opengl/gl_d3d12shim.cpp#L4501) `QD3D12_EndFrame` и `QD3D12_Present`. Отдельно проверить pbuffer/resize и device removed. |

Lab output меняет ABI, fences, выбирает per-surface cache, добавляет второй resolve-dispatch и переназначает shadow flags. TrueRT 13/14 меняет material/instance ABI, SBT и историю; его радиационный hit group отсутствует в raw. Reference EXP22.x имеет отдельные контракты SBT и dynamic budget. Смешивание этих ABI без проверки offsets, descriptor lifetime и output states недопустимо.
