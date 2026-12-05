# PointSnap (Unreal Engine 5.8)

**PointSnap** — система модульной стыковки деталей для VR и Desktop. Превращает отдельные физические акторы в единую конструкцию с плавным притягиванием, призраком-подсказкой (Ghost Preview), разборкой натяжением двумя руками (в стиле *Half-Life: Alyx*), живым деревом сборки и передачей сигналов между деталями.

---

## Быстрый старт (за 4 шага)

1. **Профиль сокета (`USnapSocketProfile`)**  
   Создайте Data Asset (`Miscellaneous → Data Asset → PointSnap Socket Profile`) или используйте дефолтный `/PointSnap/DA_DefaultSocketProfile`. В профиле задаются радиус захвата, углы, вращение, вид призрака и звуки/вибрация.
2. **Компоненты на акторе**  
   - Добавьте `USnapControllerComponent` (отвечает за захват, призраки, физику и дерево).
   - Добавьте один или несколько `USnapSocketComponent` в нужные точки. Ось **+X** сокета должна смотреть **наружу**, навстречу ответному сокету.
   - Выберите `SocketProfile` и роль (`Plug` / `Receiver` для направленных профилей).
3. **Совместимость сокетов**  
   - Одинаковые профили (`ProfileA == ProfileB`) стыкуются автоматически.
   - Для разных профилей откройте **Project Settings → Plugins → PointSnap** (или ассет `USnapInteractionMatrix`) и включите нужную ячейку в 2D-таблице.
4. **Стационарные базы (верстак, стенд, стена)**  
   Акторы с `Mobility != Movable` (`Static` / `Stationary`) определяются как неподвижная база автоматически. Для подвижного актора, который всегда должен быть корнем, включите `bIsAssemblyBase = true`.

---

## Основные элементы плагина

### 1. `USnapSocketProfile` — тип и физика сокета
Единый источник настроек для всех сокетов одного типа (изменения в Data Asset сразу обновляют сокеты в открытом редакторе):
- **Identification**: `bIsDirectional` — направленный (`Plug` ↔ `Receiver`) или двусторонний (`Bidirectional`).
- **Geometry & Magnetics**: `SnapRadius` (по умолчанию `10 см`), `SearchRadius` (`20 см`), `AngleToleranceDegrees` (`45°`), `RollMode`:
  - `Fixed` — жёсткая ориентация (крылья, прицелы, рельсы).
  - `Stepped` — дискретный поворот вокруг оси с шагом `360° / RollSnapSteps` (например, `4` = шаг 90° для балок).
  - `Free360` — свободное вращение вокруг оси (трубы, шланги, стержни).
- **Ghost**: `GhostMode`, размеры цилиндра, `GhostScale`, материалы призрака:
  - `Cylinder` — процедурный цилиндр-подсказка в точке сокета.
  - `MeshGhost` — силуэт меша стыкуемой детали.
  - `None` — призрак отключён (удобно, если делаете свой визуал через события `OnSnapCandidateChanged` / `OnSnapProximityChanged`).
- **Default Feedback**: дефолтные `DefaultSnapSound`, `DefaultDetachSound`, `DefaultSnapHaptic`, `DefaultDetachHaptic`.

### 2. `UPointSnapSettings` и `USnapInteractionMatrix`
Путь: **Project Settings → Plugins → PointSnap**.
- **Defaults**: глобальные дефолты для всех контроллеров (`DefaultSnapDuration`, `DefaultDetachTensionDistance`, `bDefaultGrabAttachedPartPicksUpAssembly`, `bDefaultEnableTensionDisassembly`, `bDefaultPreserveInitialPhysicsState`, `DefaultSocketProfile`).
- **Ghost Preview**: `bDefaultShowGhostPreview`, `bShowAllAvailableGhosts`, `MaxVisibleGhosts`, `GhostPreviewMaxDistance`.
- **2D-матрица**: таблица `[Профиль А × Профиль Б]`, где можно разрешить/запретить стык и задать свои `DetachTensionDistance`, звуки и виброотклик для конкретной пары.

### 3. `USnapSocketComponent` — порт на детали
- **Socket**: `SocketProfile`, `SocketRole` (скрыт, если профиль двусторонний).
- **Debug**: `bShowGhost` (доступно при `GhostMode == Cylinder`), параметры 3D-стрелочки в редакторе (`bDrawArrow`, `ArrowSize`, `ArrowColor`), сферы радиусов и конус углов.
- **Events**:
  - `OnSnapSocketConnected(USnapSocketComponent* ConnectedSocket)`
  - `OnSnapSocketDisconnected()`

### 4. `USnapControllerComponent` — контроллер детали
- **Controller**: `bIsAssemblyBase` — явно помечает деталь как неподвижную базу (статичные объекты определяются сами).
- **Controller|Overrides**: локальные переопределения глобальных настроек (`bOverride_*` галочками) для `SnapDuration`, `bShowGhostPreview`, `bGrabAttachedPartPicksUpAssembly`, `bEnableTensionDisassembly`, `bPreserveInitialPhysicsState`.
- **Assembly**: `bEnableAssemblyTracking`, `ValidationMode` (`AllSocketsOccupied` / `RequiredSocketsOccupied`), `RequiredSocketNames` (с выпадающим списком имён сокетов).

---

## События и данные для разработки (Blueprint / C++)

### События на `USnapControllerComponent`
| Событие | Параметры | Зачем нужно |
|---|---|---|
| `OnSnapCandidateChanged` | `bHasCandidate`, `CandidateTransform`, `HeldSocket`, `TargetSocket` | Появился/пропал подходящий сокет рядом. Через сокеты можно сразу узнать их профили (`GetEffectiveProfile()`). |
| `OnSnapProximityChanged` | `ProximityAlpha` (`0..1`), `bCanSnap`, `HeldSocket`, `TargetSocket` | Степень близости к центру целевого сокета внутри `SnapRadius` (`0.0` на границе и дальше, `1.0` в центре). |
| `OnSnapCompleted` | `HeldSocket`, `TargetSocket` | Деталь зафиксировалась в целевом сокете (`TargetSocket` — сокет принимающего актора). |
| `OnSnapDetached` | *(без параметров)* | Деталь отсоединилась от сокета. |
| `OnSnapTensionChanged` | `TensionAlpha` (`0..1`) | Прогресс натяжения при разборке двумя руками или отрыве от базы. |
| `OnSubAssemblyCompleted` | `SubAssemblyActor`, `ConnectedParts` | Собраны все обязательные сокеты локального узла. |
| `OnFullAssemblyCompleted` | `RootAssemblyActor`, `AllConnectedParts` | Собрана вся конструкция целиком (на корне с `bEnableAssemblyTracking = true`). |
| `OnAssemblyBroken` | `RootActor`, `DetachedPart` | Из собранной конструкции вытащили деталь. |

### Полезные `BlueprintReadOnly` свойства и функции
- **Состояние на `USnapControllerComponent`**: `bIsHeld`, `bHasCandidate`, `bCanSnap`, `SnapProximityAlpha`, `bIsInterpolating`, `bIsSnapped`, `bIsTwoHandedTensionActive`, `bIsFullyAssembled`, `CandidateHeldSocket`, `CandidateTargetSocket`, `DesiredSnapTransform`, `HoldingHandSource`, `AssemblyTree`.
- **Геттеры на контроллере**: `IsEffectivelyBase()`, `GetEffective*()`, `GetAllConnectedAssemblyParts()`, `GetAssemblyRoot()`, `GetGhostActor()`, `GetSmoothedMovementSpeed()`.
- **Навигация по графу и шина сигналов (`UPointSnapFunctionLibrary`)**:
  - `GetAssemblyTree` / `GetMyAssemblyPosition` — дерево конструкции и позиция детали (`BranchIndex`, `Depth`, `ParentPart`, `ChildParts`, `bIsLeaf`, `bIsRoot`).
  - `GetConnectedPartAtPort(Actor, PortName)` — соседний актор на конкретном сокете.
  - `GetConnectionDegree(Actor)` — число занятых сокетов (`1` = тупик/лист, `2` = сегмент, `>2` = развилка/хаб).
  - `GetLinearChainFromBranch` / `FindPathBetween` — упорядоченная цепочка деталей (для рельсов, труб, сплайнов) и кратчайший путь между двумя деталями.
  - `PropagateAssemblySignal(StartActor, SignalName, SignalStrength, Payload)` — рассылает сигнал по всей сборке в акторы с интерфейсом `ISnapAssemblyPartInterface` (`OnReceiveAssemblySignal`). Защита от циклов встроена.

### Как выбирается корень и обрабатываются кольца (`FSnapAssemblyTree`)
Корень конструкции (`ResolveLogicalAssemblyRoot` / `GetAssemblyRoot`) выбирается детерминированно по приоритету:
1. Стационарная база (`IsEffectivelyBase()` — `Mobility != Movable` или `bIsAssemblyBase = true`).
2. Деталь с `bEnableAssemblyTracking = true` (главный каркас/шасси).
3. Хаб с максимальным числом подключённых сокетов.
4. Детерминированный fallback для цепочек одинаковых деталей (например, рельсов или труб).

Замкнутые контуры (кольца рельсов, циклические трубопроводы) автоматически распознаются: замыкающие связи сохраняются в `AssemblyTree.LoopClosingConnections`, поэтому обход дерева и рассылка сигналов никогда не зацикливаются.

---

## Практические сценарии

- **Модульный дрон / техника**: на шасси включите `bEnableAssemblyTracking = true`, `ValidationMode = RequiredSocketsOccupied` и перечислите сокеты в `RequiredSocketNames`. По событию `OnFullAssemblyCompleted` разрешите взлёт, а газ/команды рассылайте через `PropagateAssemblySignal(Chassis, "Flight.Throttle", Throttle)`.
- **Рельсы и сплайны**: на концах рельс поставьте двусторонние сокеты (`bIsDirectional = false`, `RollMode = Fixed`). Маршрут от станции А до Б строится через `FindPathBetween(StationA, StationB, OutPath)` или `GetLinearChainFromBranch`, а сигналы светофорам рассылаются через `PropagateAssemblySignal`.
- **Трубопроводы и кабели**: насос/стенд пометьте как базу (`Static` или `bIsAssemblyBase = true`), сокетам труб задайте `RollMode = Free360`. Незаглушенные концы находятся проверкой `GetConnectionDegree(Part) == 1`, давление подаётся через `PropagateAssemblySignal`, а при выдёргивании трубы `OnAssemblyBroken` сразу отключает подачу.

---

## Сборка и автотесты

Плагин покрыт **34 автоматическими тестами** (`PointSnapTests.cpp` и `PointSnapM7StressTests.cpp`).

Сборка (при закрытом Unreal Editor):
```powershell
& "D:\UnrealEngine\UE_5.8\Engine\Build\BatchFiles\Build.bat" PointSnapDemoEditor Win64 Development "d:\Projects\Unreal_Projects\_Work\VRUnreal\PointSnapDemo.uproject" -WaitMutex -NoHotReload
```

Запуск всех тестов в headless-режиме:
```powershell
& "D:\UnrealEngine\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "d:\Projects\Unreal_Projects\_Work\VRUnreal\PointSnapDemo.uproject" -ExecCmds="Automation RunTests PointSnap; Quit" -TestExit="Automation Test Queue Empty" -stdout -nosplash -nullrhi -unattended
```
*(Ожидаемый результат: 34 passed, 0 failed, Exit Code: 0)*
