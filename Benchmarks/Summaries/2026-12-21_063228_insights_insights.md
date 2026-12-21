# Insights drill-down: 2026-12-21_063228_insights

Written by `Tools/insights_export.py`. Game thread only; per frame (a frame = one `FEngineLoop::Tick`), median over the traced runs; sorted by exclusive time. **Traced runs with named events on, averaged over the whole run (start-up, warm-up and capture): where the time goes, not a result** (08).

## B0 (4 traced runs, 2464 frames each)

| Timer | Exclusive ms per frame | Inclusive ms per frame | Calls per frame |
|---|---|---|---|
| `Game thread idle time` | 1.167 | 1.167 | 0.6 |
| `WaitForTasks` | 0.351 | 0.351 | 1.0 |
| `FEngineLoop::Exit` | 0.180 | 0.295 | 0.0 |
| `Phys SetBodyTransform` | 0.147 | 0.147 | 109.6 |
| `Component UpdateNavData` | 0.146 | 0.146 | 109.6 |
| `Component PostUpdateNavData` | 0.138 | 0.138 | 109.6 |
| `UpdateOverlaps` | 0.120 | 0.120 | 110.6 |
| `UpdateCoreCsvStats_BeginFrame` | 0.113 | 0.113 | 0.9 |
| `LoadDynamicRHIModule` | 0.097 | 0.098 | 0.0 |
| `STAT_IsCursorDirectlyOverSlateWindow` | 0.096 | 0.096 | 1.0 |
| `InterruptQueue_Process` | 0.067 | 0.067 | 86.2 |
| `ProcessUntilTasksComplete` | 0.062 | 1.393 | 7.0 |
| `Root` | 0.050 | 0.579 | 254.0 |
| `BeginRenderingViewFamily` | 0.046 | 0.116 | 1.0 |
| `SPGrunt` | 0.041 | 0.046 | 0.6 |
| `DrawStatsHUD` | 0.039 | 0.071 | 1.0 |
| `CreateExternalAccelerationStructure` | 0.039 | 0.039 | 1.0 |
| `MainThreadWaitingOnAsyncLoadingThread` | 0.038 | 0.038 | 0.0 |
| `FViewport_Draw` | 0.038 | 0.297 | 1.0 |
| `FMaterialShaderMapLayoutCache::FindOrCreateLayout` | 0.037 | 0.037 | 0.0 |
| `D3D12CreateDevice` | 0.036 | 0.036 | 0.0 |
| `SPDrone` | 0.034 | 0.770 | 111.1 |
| `FTickFunctionTask` | 0.032 | 0.904 | 137.6 |
| `UE::RHICore::Nvidia::Aftermath::InitializeBeforeDeviceCreation` | 0.031 | 0.031 | 0.0 |
| `QueryCursor` | 0.030 | 0.031 | 1.0 |

## B2 (4 traced runs, 2464 frames each)

| Timer | Exclusive ms per frame | Inclusive ms per frame | Calls per frame |
|---|---|---|---|
| `Game thread idle time` | 1.153 | 1.153 | 0.6 |
| `WaitForTasks` | 0.361 | 0.361 | 1.0 |
| `FEngineLoop::Exit` | 0.180 | 0.295 | 0.0 |
| `Phys SetBodyTransform` | 0.148 | 0.148 | 102.8 |
| `Component UpdateNavData` | 0.143 | 0.143 | 102.8 |
| `Component PostUpdateNavData` | 0.133 | 0.133 | 102.8 |
| `UpdateCoreCsvStats_BeginFrame` | 0.116 | 0.116 | 0.9 |
| `UpdateOverlaps` | 0.113 | 0.113 | 103.8 |
| `LoadDynamicRHIModule` | 0.100 | 0.101 | 0.0 |
| `STAT_IsCursorDirectlyOverSlateWindow` | 0.096 | 0.096 | 1.0 |
| `InterruptQueue_Process` | 0.068 | 0.068 | 90.5 |
| `ProcessUntilTasksComplete` | 0.059 | 1.373 | 7.0 |
| `Root` | 0.048 | 0.571 | 241.0 |
| `SPGrunt` | 0.046 | 0.053 | 0.6 |
| `BeginRenderingViewFamily` | 0.045 | 0.115 | 1.0 |
| `DrawStatsHUD` | 0.039 | 0.070 | 1.0 |
| `CreateExternalAccelerationStructure` | 0.038 | 0.038 | 1.0 |
| `FViewport_Draw` | 0.037 | 0.295 | 1.0 |
| `MainThreadWaitingOnAsyncLoadingThread` | 0.037 | 0.037 | 0.0 |
| `FMaterialShaderMapLayoutCache::FindOrCreateLayout` | 0.037 | 0.037 | 0.0 |
| `SPDrone` | 0.035 | 0.749 | 104.3 |
| `D3D12CreateDevice` | 0.035 | 0.035 | 0.0 |
| `FTickFunctionTask` | 0.033 | 0.878 | 130.8 |
| `UE::RHICore::Nvidia::Aftermath::InitializeBeforeDeviceCreation` | 0.030 | 0.031 | 0.0 |
| `QueryCursor` | 0.029 | 0.031 | 1.0 |

## SPS (4 traced runs, 2464 frames each)

| Timer | Exclusive ms per frame | Inclusive ms per frame | Calls per frame |
|---|---|---|---|
| `Game thread idle time` | 1.162 | 1.162 | 0.6 |
| `WaitForTasks` | 0.358 | 0.358 | 1.0 |
| `FEngineLoop::Exit` | 0.195 | 0.306 | 0.0 |
| `Phys SetBodyTransform` | 0.143 | 0.143 | 100.5 |
| `Component UpdateNavData` | 0.137 | 0.137 | 100.5 |
| `Component PostUpdateNavData` | 0.129 | 0.129 | 100.5 |
| `UpdateCoreCsvStats_BeginFrame` | 0.118 | 0.118 | 0.9 |
| `UpdateOverlaps` | 0.111 | 0.111 | 101.5 |
| `STAT_IsCursorDirectlyOverSlateWindow` | 0.095 | 0.095 | 1.0 |
| `LoadDynamicRHIModule` | 0.094 | 0.095 | 0.0 |
| `InterruptQueue_Process` | 0.068 | 0.068 | 90.4 |
| `ProcessUntilTasksComplete` | 0.057 | 1.341 | 7.0 |
| `Root` | 0.047 | 0.556 | 236.5 |
| `SPGrunt` | 0.047 | 0.054 | 0.6 |
| `BeginRenderingViewFamily` | 0.045 | 0.114 | 1.0 |
| `MainThreadWaitingOnAsyncLoadingThread` | 0.042 | 0.042 | 0.0 |
| `DrawStatsHUD` | 0.039 | 0.070 | 1.0 |
| `FViewport_Draw` | 0.038 | 0.295 | 1.0 |
| `FMaterialShaderMapLayoutCache::FindOrCreateLayout` | 0.037 | 0.037 | 0.0 |
| `CreateExternalAccelerationStructure` | 0.036 | 0.036 | 1.0 |
| `D3D12CreateDevice` | 0.036 | 0.036 | 0.0 |
| `SPDrone` | 0.034 | 0.726 | 102.1 |
| `FTickFunctionTask` | 0.032 | 0.852 | 128.5 |
| `UE::RHICore::Nvidia::Aftermath::InitializeBeforeDeviceCreation` | 0.031 | 0.031 | 0.0 |
| `QueryCursor` | 0.029 | 0.030 | 1.0 |

## SPP (4 traced runs, 2464 frames each)

| Timer | Exclusive ms per frame | Inclusive ms per frame | Calls per frame |
|---|---|---|---|
| `Game thread idle time` | 1.132 | 1.132 | 0.6 |
| `WaitForTasks` | 0.338 | 0.338 | 1.0 |
| `FEngineLoop::Exit` | 0.276 | 0.396 | 0.0 |
| `Component UpdateNavData` | 0.146 | 0.146 | 108.9 |
| `Phys SetBodyTransform` | 0.143 | 0.143 | 110.8 |
| `Component PostUpdateNavData` | 0.136 | 0.136 | 110.1 |
| `UpdateOverlaps` | 0.119 | 0.119 | 110.2 |
| `UpdateCoreCsvStats_BeginFrame` | 0.114 | 0.114 | 0.9 |
| `STAT_IsCursorDirectlyOverSlateWindow` | 0.097 | 0.097 | 1.0 |
| `LoadDynamicRHIModule` | 0.096 | 0.097 | 0.0 |
| `InterruptQueue_Process` | 0.068 | 0.068 | 96.2 |
| `ProcessUntilTasksComplete` | 0.059 | 1.332 | 7.0 |
| `Root` | 0.048 | 0.558 | 252.6 |
| `BeginRenderingViewFamily` | 0.046 | 0.119 | 1.0 |
| `MainThreadWaitingOnAsyncLoadingThread` | 0.042 | 0.042 | 0.0 |
| `DrawStatsHUD` | 0.040 | 0.071 | 1.0 |
| `FViewport_Draw` | 0.037 | 0.300 | 1.0 |
| `FMaterialShaderMapLayoutCache::FindOrCreateLayout` | 0.037 | 0.037 | 0.0 |
| `D3D12CreateDevice` | 0.036 | 0.036 | 0.0 |
| `CreateExternalAccelerationStructure` | 0.033 | 0.033 | 1.0 |
| `UE::RHICore::Nvidia::Aftermath::InitializeBeforeDeviceCreation` | 0.031 | 0.032 | 0.0 |
| `QueryCursor` | 0.030 | 0.032 | 1.0 |
| `BodyInstanceOverlapMulti` | 0.029 | 0.165 | 110.2 |
| `FTickFunctionTask` | 0.029 | 0.868 | 136.9 |
| `SPDrone` | 0.028 | 0.740 | 109.3 |

## The engine's spawn, destroy and purge timers, per whole run

Total inclusive ms of one run (median over the traced runs) and, in brackets, calls per run. Inclusive, so a timer contains the ones nested in it (`SpawnActor` contains construction and registration, and for a spawn that isn't deferred also `PostActorConstruction`; that one contains `Actor BeginPlay`): compare a row across configurations, don't add rows up. A run is start-up, warm-up (the pool fill for SPP) and 3 waves.

| Timer | B0 | B2 | SPS | SPP |
|---|---|---|---|---|
| `SpawnActor` | 230.1 (1522) | 301.4 (1522) | 186.8 (1522) | 60.1 (522) |
| `ConstructObject` | 58.9 (8964) | 78.6 (8964) | 79.9 (8963) | 48.7 (4183) |
| `STAT_AActor_RegisterAllComponents` | 86.0 (1522) | 116.6 (1522) | 117.0 (1522) | 35.4 (522) |
| `RegisterComponent` | 81.0 (5708) | 108.5 (5708) | 112.1 (5708) | 34.2 (1928) |
| `UActorComponent::CreatePhysicsState` | 40.7 (5708) | 58.4 (5708) | 60.1 (5708) | 19.4 (1928) |
| `AddPrimitive (GT)` | 31.5 (4182) | 37.9 (4182) | 39.4 (4182) | 14.7 (1822) |
| `PostActorConstruction` | 109.4 (1522) | 126.6 (1522) | 129.6 (1522) | 44.6 (522) |
| `Actor BeginPlay` | 108.6 (1527) | 125.5 (1527) | 128.4 (1527) | 44.1 (527) |
| `Destroy Actor` | 27.2 (1505) | 29.1 (1505) | 31.0 (1505) | 0.2 (5) |
| `UnregisterComponent` | 20.2 (5708) | 21.3 (5708) | 22.9 (5708) | 3.2 (1928) |
| `IncrementalPurgeGarbage` | 52.4 (12) | 52.8 (12) | 50.3 (12) | 60.7 (12) |
