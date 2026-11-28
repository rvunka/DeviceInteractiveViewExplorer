> Исторический аудит своего среза. Сохранённые выводы, планы и closure не являются текущим статусом реализации.
> Действующий вход: [README](../../README.md); границы проверок: [TESTING](../TESTING.md).

# Аудит DIVE — проще, чище, эффективнее

> **Дата:** 2026-09-16  
> **Плагин:** `DeviceInteractiveViewExplorer` v0.8-dev  
> **Вопрос:** где систему **можно было сделать проще, чище и эффективнее** — не ломая рабочий контракт.  
> **Охват:** `DIVECore`, `DIVERuntime`, `DIVERuntimeDev`, `DIVEUncooked`, `DIVEUnrealEditor`; `.uplugin` / `Config/Engine.ini`; нормативные доки плагина. Sibling `DIVEGRIPBridge` — только шов `IDIVEPawnPhysicalDrive`.  
> **Эталоны:** [`ARCHITECTURE.md`](../ARCHITECTURE.md), [`QUICKSTART.md`](../QUICKSTART.md), [`Additional/DeviceInteractionModel.md`](../Additional/DeviceInteractionModel.md), [`Design_PhysicalControls_OneState_TwoInputs.md`](../Design_PhysicalControls_OneState_TwoInputs.md), [`Docs/Plugin_Architecture_Principles.md`](../../../../Docs/Plugin_Architecture_Principles.md).  
> **Предыдущие аудиты (не переписывать, не открывать закрытое):** [`Audit_DeviceActions_Architecture.md`](Audit_DeviceActions_Architecture.md), [`Audit_v08_CodeHealth_QoL.md`](Audit_v08_CodeHealth_QoL.md), [`Audit_2026-08-14.md`](Audit_2026-08-14.md), [`Audit_DIVE_Compliance_Deep_Architecture_2026-08-17.md`](Audit_DIVE_Compliance_Deep_Architecture_2026-08-17.md), [`Audit_DIVE_Rudiments_InteractiveControls_2026-08-19.md`](Audit_DIVE_Rudiments_InteractiveControls_2026-08-19.md).  
> **Код не менялся.** Это доказательный снимок, не план реализации.  
> **Ревизия суждений (тот же день):** часть P1 снижена; dual `OnValueChanged` — Keep; hover/трасса и «100 км» поправлены. См. §11.

Приоритеты в этом проходе:

| Метка | Смысл здесь |
|-------|-------------|
| **P1** | Шов, который уже врёт контракту или разъедет два пути (меню vs execute, тест vs runtime) |
| **P2** | Лишняя сложность, дубль, горячий путь; упрощать стоит, ломания нет |
| **Keep** | Выглядит сложно, но это цена правильной модели — **не** упрощать |

Confidence: **High** — call sites в C++; **Medium** — BP-only поверхность без C++ callers.

---

## 0. Вердикт

Объектная модель действий, два глагола (interact / grab), карантин Legacy в `DIVERuntimeDev`, GRIP только в sibling-bridge и один Feature Root `UDIVEPlayerComponent` — **не раздувание**. Это как раз то, что сделало v0.8 проще предыдущих FName/ActionSet/`IDIVEProxyDrive` стеков. Возвращаться туда или сливать DIVERuntime с GRIP **нельзя**.

Настоящая цена сложности сейчас не в идее, а в **наслоении обходов и двойных дверей** вокруг уже правильного ядра `DIVEActionExecution`:

1. **`UDIVEInspectableComponent` (~2022 строк)** — device god: пик, камера, сид биндингов, копии каталога, headless-слот, валидация, вход в сессию.
2. **`UDIVEPlayerComponent` (~1153 строк)** — input + UI + tick-hover + фасад Physical drive.
3. **Сессия** уже разложена на `Session/*Ops*`; обёртка `ExecuteResolvedAction` всё ещё нужна ради `ActivePhysicalDriveKind` и ignore-release, но дублирует канон Begin.
4. **Admin в World-меню** (design: `Both` для инструктора) исполняется только при активной камерной сессии — незакрытый VR-путь, не поломка фильтра Presentation. Focus/Isolate из World-меню **скрыты** (`Session`).
5. **Hover в сессии:** tick с `TickInterval = 0`; `LineTraceMulti` (~1 км луча, не 100) только если курсор сдвинулся больше ~2 px. Орбита при стоячем курсоре overlay не обновляет.

Упрощать надо **поверхность и дубли**, не каркас v0.8. P0/P1 этот проход после ревизии **не держит**: мониторный путь цел; незакрытое — VR-admin и гигиена.

---

## 1. Метод

Прочитаны public headers и реализации пяти модулей (~101 исходник), нормативные доки, `.uplugin`, `Config/Engine.ini`, граница Bridge. Крупнейшие файлы сверены построчно: Inspectable, Player, BuiltInActions, Session + `*Ops`, ActionExecution, K2 Action/Value Event, Scan vs `IsDataValid`.

Сверка с предыдущими аудитами: Feature Root Player, dump в Uncooked, `NotifyValueChanged`, polar/linear drives, фикс валидатора секций, удаление `IDIVEProxyDrive` / `DeviceActionsLibrary` — **закрыто, не повторять как открытое**. Аудит 2026-08-19 про «мёртвый value-HUD» и «Physical = proxy drive» **устарел относительно текущего кода**.

---

## 2. Keep — не упрощать

Эти куски выглядят «можно проще» только если забыть, зачем они.

| Что | Почему оставлять |
|-----|------------------|
| `UDIVEDeviceAction` / Continuous / Condition / Catalog copies | Замена строкового каталога. Параметры на инстансе, union биндингов, K2 без `Is_*`. |
| Два слота: session `ContinuousSlot` + Inspectable `ContinuousSlot` | `EndSession` не должен рвать standing-VR / headless жест. Сливать — регресс design §9. |
| Каталог = шаблон, runtime `DuplicateObject` (instant и continuous) | Outer/мир, сброс делегатов шаблона, rest pose на копии. Шарить instant — регресс подписок на ассет. |
| `CanContainContent: false` + сид Focus/Isolate/Admin в коде | Принципы §3.2. Дефолтный Content-каталог в плагине запрещён; native CDO обязан оставаться пустым. |
| Пять модулей (Core / Runtime / RuntimeDev / Uncooked / Editor) | Карантин Legacy и dump/K2. Склеивать RuntimeDev в Runtime — нарушение эталона. |
| Sibling `DIVEGRIPBridge`, не `#include` GRIP в DIVERuntime | Self-contained хост без VR. |
| Interact vs Physical как **политика сессии**, не два «инструмента мыши» | Один `IA_DIVE_PrimaryAction` на мониторе; VR режимы не нужны. |
| Polar base для Rotary/Threaded; Linear отдельно | Разный жест (угол vs см). Общая изоляция ребёнка уже вынесена в хелперы. |
| Player как `IDIVEPawnPhysicalDrive`-фасад над Provider | Resolve ищет **ActorComponent** на pawn (`DIVEPawnPhysicalDriveResolve`). Provider — UObject, в `GetComponents` его нет. Убрать фасад = менять правило резолва. |
| `MakeActionContext` как единый builder | Пик, меню, headless хост делят одни поля луча/вида. |
| Две подписки `OnValueChanged` (Inspectable + Session) | K2 устройства vs HUD **сессии**. Сливать в Inspectable — HUD начнёт показывать headless-жест на том же устройстве. |

**Не предлагать в следующем цикле:** новый FName-каталог, GAS, второй ассет-слой контролов, `IDIVEProxyDrive`, VR-меню внутри DIVERuntime, контролы внутри DIVERuntime.

---

## 3. Уровень A — продукт и модель

### A1. Keep. Граф действий + отдельная презентация

Разделение «Catalog/Bindings исполняются без камеры» / «камера — мониторный адаптер» — правильное. Headless API (`ExecuteAction` / `UpdateActiveInteraction` / `EndActiveInteraction`, `AppendConfiguredContextMenuEntries`) это уже держит.

Сложность, которой **ещё нет в Runtime**, не надо заранее строить в DIVE: VR-интерактор, world-space меню, маппинг руки. Это хост (`DeviceInteractionModel` §10).

### A2. P2. Admin `Both` + execute только в сессии — незакрытый VR-путь

`EDIVEActionPresentation` — **фильтр сборки меню**, не ACL на `ExecuteAction`. Так задумано: хост сам выбирает `Session` vs `World` при `AppendConfiguredContextMenuEntries`.

| Действие | `Presentation` | Меню World | `Execute` без сессии |
|----------|----------------|------------|----------------------|
| Catalog / Notify / drives | `Both` (дефолт) | видно | работает (headless) |
| Focus / Isolate | `Session` (ctor + seed) | **скрыто** | требуют сессию; в World-меню не попадают |
| Simulate / Delete | `Both` | видно (не Shipping) | `ToggleMeshPhysicsForTarget` / `DeleteMeshForTarget` требуют `IsSessionActive()` |

Design §10 явно допускает Admin как `Both` для инструктора. Код меню это делает; код execute — нет. Это **не** «Presentation врёт про Focus» (Focus из World спрятан правильно). Это незакрытый headless-admin.

Гейты `CanExecute` действительно разные (Focus без сессии, Isolate с сессией, Simulate CanExecute без / Execute с) — непоследовательность, не поломка мониторного пути.

**Честнее, когда дойдёте до VR-инструктора:** либо `Presentation=Session` на Admin, либо physics/delete без сессии. Не чинить «на всякий случай» до первого World-хоста.

### A3. P2. `UDIVEDeviceDefinitionAsset` — имя врёт

Ассет содержит только `FDIVECameraSettings` (`DIVEDeviceDefinitionAsset.h:21–22`). Это camera preset, не definition устройства. Второй дом тех же чисел, что `Inspectable.CameraSettings` + `bUseDeviceDefinitionSettings`. Для семейства шкафов с общей орбитой — ок; как сущность «устройство» — шум в Content Browser.

---

## 4. Уровень B — типы и ответственность

Крупнейшие единицы (физические строки файла):

| Строк | Файл |
|------:|------|
| ~2826 | `DIVERuntimeDev/Private/Tests/DIVESmokeTests.cpp` |
| ~2022 | `DIVERuntime/Private/DIVEInspectableComponent.cpp` |
| ~1153 | `DIVERuntime/Private/DIVEPlayerComponent.cpp` |
| ~1099 | `DIVERuntime/Private/Actions/DIVEBuiltInActions.cpp` |
| ~591 | `DIVEUncooked/Private/Debug/DIVEDebugDump.cpp` |
| ~566 | `DIVERuntime/Private/DIVESessionSubsystem.cpp` |

### B1. P2. Inspectable — главный god-object

Публичный header уже смешивает пик, камеру, каталог, сессию, семантики, headless (`DIVEInspectableComponent.h:35–295`). В cpp это отдельные пласты, которые **не обязаны** жить в одном `.cpp`:

| Пласт | Где |
|-------|-----|
| Сид Standard/Admin, named inners, `InstanceForeignPrivateActions` | `:78–270` |
| Копии каталога + teardown жестов | `:324–389` |
| ACTS `OpenDIVE` / `RequestSession` | `:391–418` |
| Semantic registry / PartId | `:420–508` |
| Правила пика | `:510–583`, `:943–1075` |
| Камера: 9 `GetEffective*` + fit | `:603–744` |
| Match / menu / primary | `:844–1217`, `:1327+` |
| Headless слот | `:1219–1325` |
| Editor validation | `:1587–2019` |

**Проще без смены Feature Root:** вынести в `*.cpp` / helper structs с тем же owner-компонентом:

- pick policy + hover **конфиг**;
- camera profile (`GetEffectiveCameraSettings` один, без восьми обёрток);
- catalog runtime (`RebuildInstancedCatalogBindings` + Destroy).

Не выносить наружу второй authored component на устройство — это откат аудита 2026-08-17.

Сид биндингов (`GetOrCreateNamedAction`, `RF_Public`, skip native CDO) — **не** случайный жир: это плата за пустой CDO и запрет плагинного Content. Чистить только комментариями и тестами, не «положить дефолты на CDO».

### B2. P2. Player смешивает три работы

`TickComponent` (`DIVEPlayerComponent.cpp:111–176`) за один кадр: late possession, orbit vs gesture, drag continuous, **hover pick**, `Provider->TickDrive`, value-HUD anchor.

Плюс: preserve `FInputMode`, chrome, Slate-меню, фасад `IDIVEPawnPhysicalDrive` (`:1299–1347` — чистый forward на Provider).

**Проще:** внутренние типы UI vs input (не два компонента на pawn). Фасад drive оставить — см. Keep.

### B3. P2. Сессия: Ops вынесены, жир остался

Уже хорошо: `FDIVESessionPickOps` / `FocusOps` / `IsolationOps` / `PhysicalDriveOps`.

Ещё в самом subsystem: lifecycle камеры, context menu state machine (`:285–436`), admin mesh API (`:475–522`), fork исполнения (`:384–421`, `:566–598`).

Admin-действия — объекты меню, которые тут же зовут методы подсистемы. Дверь одна по смыслу, две по API. Имеет смысл оставить **один** `FDIVESessionDeviceAdminOps` (или методы на Inspectable для headless) и тонкие action-обёртки.

### B4. P2. Built-in drives: polar оправдан, linear копирует lifecycle

`IsolateDrivenPrimitive` / `RestoreDrivenPrimitiveIsolation` уже общие (`DIVEBuiltInActions.cpp:254–312`). Linear не наследует polar (правильно — другая геометрия), но снова тащит `FDrivenRestStore`, `ActiveTarget`, saved collision/weld (`DIVEBuiltInActions.h:391–416` vs polar `:155–168`).

**Проще:** общие **хелперы / struct** rest+isolation+target. Новый `UCLASS`-mixin в UE часто дороже дубля полей. Не сливать Linear в Polar.

---

## 5. Уровень C — двойные двери API

### C1. P2. Два `ExecuteResolvedAction`

| Место | Что делает |
|-------|------------|
| `DIVEActionExecution::ExecuteResolvedAction` | Канон: instant `Execute` или `TryBeginContinuousAction` |
| `UDIVESessionSubsystem::ExecuteResolvedAction` | Сессия + **свой** continuous begin (`:400–413`), instant делегирует в канон (`:415–420`) |

Session `TryBeginContinuousAction` (`:566–598`) — третья обёртка: guard `IsSessionActive` / `IsSessionGestureActive`, подписка HUD, вызов канона, `ActivePhysicalDriveKind`.

Сессия **не может** «просто вызвать канон»: после Begin нужно выставить `ActivePhysicalDriveKind` и ignore-release, иначе `IsSessionGestureActive()` врёт и tick не пойдёт в Update. Обёртка оправдана; лишнее — повтор имени `ExecuteResolvedAction` и ветка continuous **мимо** канона вместо `ExecuteResolvedAction` + post-hooks.

Headless `Inspectable::ExecuteAction` уже идёт в канон — этот шов правильный, его не трогать.

### C2. P2. Public helper ranking ≠ полный LMB-путь

`SelectPrimaryBinding` (`DIVEActionBinding.h:118–138`) — только specificity, ничья = первый в `Matched`. Продакшен его не зовёт.

LMB: `TryResolvePrimaryAction` (`DIVEInspectableComponent.cpp:1159–1216`) — тот же ranking **плюс** первый с `CanExecute`. Scan overlap (`:1651–1704`) предупреждает о нескольких primary **одной** specificity без `CanExecute` — это авторинг «кто выиграет, если оба живы», не runtime-fallback. Текст warning («Earlier binding wins LMB») верен для равной specificity; не описывает skip по `CanExecute`.

Smoke `DIVE.Actions.BindingResolve` тестирует helper как **чистый ranking** (`:628`, `:665`) — для Name>Any и ничьей это совпадает с runtime. `DIVE.Actions.PrimaryCanExecuteFallback` уже бьёт в `TryResolvePrimaryAction`. Тесты **не врут** про LMB; врут, только если принять helper за полный контракт primary.

**Проще:** helper оставить private/internal или подписать «ranking only»; не поднимать до P1.

### C3. Keep подписки; P2 — мёртвая ветка `NotifyInteractionValueChanged(Action)`

На session Begin две подписки на один multicast — **разные потребители**:

1. `DIVEActionExecution` → `Inspectable::OnActionValueChanged` (K2 на устройстве, session **и** headless).
2. Session → `OnInteractionValueChanged` (чип HUD **только камерной** сессии) (`DIVESessionSubsystem.cpp:581`, `:610–616`).

Свести HUD на Inspectable нельзя без смеси headless-жеста в мониторный чип. Это Keep (§2).

`NotifyInteractionValueChanged` при ненулевом `Action` ещё раз зовёт `Inspectable->NotifyActionValueChanged` (`:619–632`). Live-callers передают только `nullptr` (сброс HUD: `PhysicalDriveOps.cpp:168`, failed begin `:591`). Если вызвать ветку с Action при живой подписке (1) — **двойной** K2. Мёртвый API, не мёртвый канал значения.

### C4. P2. Девять `GetEffective*` без C++ callers

Девять field-геттеров (`DIVEInspectableComponent.h:186–210`, cpp `:603–645`) — тонкие обёртки над `GetEffectiveCameraSettings`. Сессия и focus ops зовут **структуру** (`DIVESessionSubsystem.cpp:102`, `FocusOps.cpp:84`). Индивидуальные геттеры — BP-only, уже отмечались 2026-08-05. Blend duration отдельного геттера не имеет.

**Проще:** оставить один `GetEffectiveCameraSettings`. Ломать BP только если хост ими не пользуется (Medium).

### C5. P2. Focus / Isolate / Admin через меню и через `Handle*`

| Жест | Прямой API | Тот же эффект объектом |
|------|------------|-------------------------|
| Focus под курсором | `HandleFocusUnderCursor` → `FocusAtScreenPosition` | `UDIVEFocusAction` |
| Isolate | `HandleToggleIsolate` | `UDIVEIsolateAction` |
| Simulate / Delete | нет Handle* | action → методы subsystem |

Это не баг: меню **должно** быть объектами. Прямые Handle* для chrome — тоже нужны. Не сливать. Не плодить третьего «ToggleIsolateFocused» без нужды — он уже тонкий (`:451–456`).

---

## 6. Уровень D — эффективность

### D1. P2. Hover: трасса при движении курсора; stale при орбите

Вне сессии tick Player = **0.15 с** (`IdleLocalControlTickInterval`, ctor `:39`; restore `:645`). В сессии `TickInterval = 0` (`BeginSessionPresentation` `:315`).

Цепочка hover: `TickComponent` → `UpdatePickHover` (`:142–158`) → при сдвиге курсора > ~2 px (`PickHoverScreenEpsilonSq = 4`, `DIVESessionPickOps.cpp:17`, `:123–127`) → `LineTraceMultiByChannel`, луч **100000 uu ≈ 1 км** при 1 uu = 1 см (`DIVEPick.cpp:70–77`). Не 100 км.

Стоячий курсор: early-out **до** трассы. «Почти каждый кадр LineTrace» — неверно. Трасса при движении мыши в Interact; на плотной видимости это всё ещё лишнее, но не 60 трасс/с на неподвижном прицеле.

Орбита при стоячем курсоре: экранные координаты те же → трассы нет → overlay может не соответствовать новому лучу камеры. Это главная находка, не «трасса каждый кадр».

**Проще:** учитывать смену view origin/rot в троттле hover.

### D2. P2. `DuplicateObject` всех catalog actions на каждый `OnRegister`

`RebuildInstancedCatalogBindings` (`:324–388`) копирует **каждый** action, в т.ч. instant Notify, и сбрасывает делегаты (`:374–383`). Плюс teardown жестов, если копия была в слоте.

Для continuous копия обязательна (rest store, `bInteractionActive`). Instant копируют **тоже не зря**: Outer/GetWorld, сброс `OnExecuted` на копии (`:379–383`) — иначе снова подписки на шаблон каталога. Share instant = регресс той дыры, ради которой копии завели.

Цена — N UObject на Inspectable на каждый `OnRegister` (не каждый кадр). Не копить: Destroy старых копий в том же rebuild.

**Не предлагать** share instant как дешёвый win. Оставлять в Keep, пока нет измерения на реальном каталоге.

### D3. P2. Match без индекса; PartId без тёплого кэша на hover

`GatherMatchingBindings` — линейный обход authored bindings (`:1077–1092`). При десятках биндингов это ничто рядом с tрассой.

`ResolveSemanticPartId` на каждый выбранный хит линейно сканирует якоря и считает attach-depth (`:485–507`). Реестр строится на старте сессии (`DIVESessionSubsystem.cpp:68`), не на hover — хорошо. Если якорей много, дешевле карта «примитив → PartId» на `BuildSemanticRegistry`.

### D4. P2. Condition считается дважды на строку меню

`GetDisplayState_Implementation` (`DIVEDeviceAction.cpp:48–55`): `bEnabled = CanExecute` (уже `Condition->Evaluate`) и снова `Evaluate` для `bVisible`. Только **сборка меню**. `TryResolvePrimaryAction` зовёт один `CanExecute` — не дважды.

Мелочь на RMB, не горячий путь LMB.

**Проще:** один `Evaluate` внутри `GetDisplayState`. `bVisible = !Condition || bEnabled` нельзя: override `CanExecute` может отключить строку при истинном Condition.

### D5. Info. Tick Player: 0.15 с idle, полный кадр в сессии

`bCanEverTick = true`, idle interval 0.15 с — possession poll, не 60 Hz вне сессии. В сессии interval 0 (orbit / gesture / hover). Оптимизировать idle tick нечего; смотреть D1 (hover+орбита).

---

## 7. Уровень E — авторинг, тесты, документы

### E1. P2. K2 Action Event / Value Event — почти копия

`K2Node_DIVEActionEvent.cpp` (~534) и `K2Node_DIVEActionValueEvent.cpp` (~548): ExpandNode, spawner, BindingId-фильтр, дубликат-проверка. Общее уже в `DIVEActionEventNodeShared.cpp`. Bound-ноды отличаются классом binding (`K2Node_DIVEActionBoundEvent.cpp` vs `ValueBoundEvent` — по ~28 строк).

`UDIVEActionEventDelegateBinding.cpp` и `ValueEventDelegateBinding.cpp` — один `FindInspectableOnInstance` + `BindOrUnbind`, разный multicast.

Общий Expand/bind helper реален. Экономия **не** «−1k строк»: файлы ~534 / ~548, уникальны пины Value, типы классов, заголовки; дубль в основном ExpandNode + spawner. Две ноды в палитре оставить.

### E2. P2. Scan vs `IsDataValid` — общий валидатор, разный набор

Оба зовут `DIVEActionBindingValidation` + `AppendDeviceAuthoringValidation`. Дальше расходятся:

| Проверка | Scan | `IsDataValid` |
|----------|------|----------------|
| Duplicate PartId (иерархия) | свой цикл `:70–97` | свой цикл `:1918–1950` |
| Hover overlay отсутствует | warning `:99–101` | нет (есть per-key overlay `:1999–2015`) |
| Camera settings | **нет** | полный блок, копия `ValidateCameraSettings` из Definition `:1873–1910` vs `DIVEDeviceDefinitionAsset.cpp:11–53` |
| Info catalog/bindings | да `:172–177` | нет |

Автор, который лечится только Scan, не увидит ошибки орбиты. Автор, который смотрит только Data Validation, иначе видит hover.

**Проще:** `ValidateCameraSettings` в одном месте; Scan = `IsDataValid` + scan-only info, либо наоборот один `AppendAllDeviceValidation`.

`AppendDeviceAuthoringValidation` — O(примитивы × биндинги) для overlap primary. Editor-only, на огромном устройстве Scan станет тяжёлым раньше runtime pick.

### E3. P2. Smoke — один файл на весь плагин

`DIVESmokeTests.cpp` ~2826 строк, 16 тестов (имена совпадают с ARCHITECTURE). Блок `DIVE.Drive.BuiltInActions` один ~640 строк. Покрывает модель действий хорошо. Не покрывает: hover/трассу, стоимость catalog rebuild, K2 compile, эквивалентность Scan vs `IsDataValid`.

`SelectPrimaryBinding` в BindingResolve тестирует ranking, не полный LMB (C2).

**Проще:** разрезать по доменам (`Actions`, `Drive`, `Session`, `Player`). Не резать покрытие.

### E4. P2. Документы и `.uplugin` отстают от кода

- `.uplugin` Description: «physical **proxy** controls» — `IDIVEProxyDrive` в Source нет.
- Аудиты 14–19 августа всё ещё описывают proxy drive, `UDIVEInputComponent`, отсутствие Player. Для навигации они вредны, если не читать баннер «исторический».
- QUICKSTART / ARCHITECTURE / DeviceInteractionModel / Design **трижды** пересказывают Catalog/Bindings/K2. Норматив можно сузить: QUICKSTART = как авторить, ARCHITECTURE = слои, Design = два глагола; остальное — ссылка, не копия.

`Config/Engine.ini` CoreRedirects (K2 Editor→Uncooked, `Default`→`Interact`) — оставлять, пока старые ассеты не пересохранены.

### E5. Info. `InstanceForeignPrivateActions`

Копирует чужие private inners в Inspectable (`:232–270`). Это обход правил пакетов UE, не доменная сущность. Документировать в ARCHITECTURE одной строкой, не строить вокруг новый слой.

---

## 8. Сводка: что упрощать, в каком порядке

Не backlog на спринт — порядок **выигрыш / риск / объём**.

| # | Pri | Что | Зачем | Риск |
|---|-----|-----|--------|------|
| 1 | P2 | Подписать/спрятать `SelectPrimaryBinding` как ranking-only; Scan warning не путать с CanExecute-fallback | Один читаемый контракт LMB | Низкий |
| 2 | P2 | Когда появится World-хост: Admin `Session` **или** headless physics/delete | Меню инструктора не врёт | Средний (продукт); не блокер монитора |
| 3 | P2 | Session Begin = канон + post-hooks (`ActivePhysicalDriveKind`, ignore-release); удалить ветку `NotifyInteractionValueChanged(Action)` | Меньше копипаста Begin; без двойного K2 | Низкий. **Не** сливать HUD на Inspectable |
| 4 | P2 | Hover-троттл по курсору **и** виду камеры | Overlay не врёт на орбите; меньше лишних трасс при движении мыши | Низкий |
| 5 | P2 | Общий `ValidateCameraSettings`; Scan ≈ тот же набор, что `IsDataValid` | Авторинг не расходится | Низкий |
| 6 | P2 | Общий Expand/bind для K2 Action vs Value Event | Меньше дубля editor, не «−1k» | Средний (K2 хрупкий) |
| 7 | P2 | Хелперы rest+isolation для Linear; не новый UCLASS | −дубль lifecycle | Низкий |
| 8 | P2 | Внутренний split Inspectable cpp, **один** компонент снаружи | Читаемость | Низкий, если не трогать UPROPERTY |
| 9 | P2 | Урезать девять `GetEffective*` до структуры; в доке Device Definition = camera preset | Меньше ложной поверхности | Medium (BP) |
| 10 | P2 | Разрезать smoke-файл | Навигация тестов | Низкий. Share instant catalog — **не делать** |

Не в таблице нарочно: слияние слотов сессии и headless, GRIP в Runtime, дефолты на native CDO, новый VR-каталог.

---

## 9. Что этот аудит сознательно не считает проблемой

- Объектные действия «сложнее FName» — да, и это цель v0.8.
- `PrimaryActionIndex` вместо bool на действии — в биндинге несколько действий, индекс правильный.
- Union биндингов вместо winner-take-all — выразительнее; детерминизм = порядок массива + specificity.
- Два дома авторинга (Bindings компонента + Catalog) — Catalog для семьи устройств и UE instanced-багов; компонент для Focus/Admin, которые можно удалить.
- Модальный continuous из меню (не hold) — продуктовый UX, уже в QUICKSTART.
- `const_cast` в `MakeActionContext` — типичный UE const API → `TObjectPtr`.
- Отсутствие индекса биндингов при текущих размерах каталога.

---

## 10. Одна строка

**Ядро v0.8 простое и правильное; ужимать god-Inspectable, дубль Begin в сессии, Scan vs IsDataValid и hover при орбите — не граф действий, не слоты, не dual value (HUD vs K2) и не proxy-drive.**

---

## 11. Ревизия суждений (2026-09-16, повторная сверка)

Код не менялся; менялись оценки аудита.

| Было | Стало | Почему |
|------|--------|--------|
| P1 Presentation ≠ execute, World показывает мёртвый Focus | P2 только Admin; Focus/Isolate из World скрыты | Presentation — фильтр меню; design §10 сам ставит Admin в `Both` |
| P1 helper ≠ LMB, «тесты врут» | P2 ranking-only helper; Fallback-тест уже на runtime | BindingResolve проверяет specificity, не CanExecute |
| Dual `OnValueChanged` — упростить в один fan-out | **Keep** | HUD сессии ≠ K2 устройства; headless не должен кормить чип |
| Hover: LineTrace почти каждый кадр, луч 100 км | Трасса при сдвиге >2 px; 100000 uu ≈ **1 км**; idle tick 0.15 с | Пропущены `TickInterval` и early-out |
| 8 `GetEffective*` | **9** field-геттеров | Неверный счёт |
| K2 «−1k строк» | Дубль Expand/bind, не сумма файлов | Завышение экономии |
| Share instant catalog как P2-win | **Не делать** (Outer + сброс делегатов) | Регресс шаблона каталога |
| Condition дважды на primary | Дважды только в `GetDisplayState` (меню) | Primary зовёт один `CanExecute` |
| `UDIVEDrivenPrimitiveInteraction` UCLASS | Хелперы/struct | UObject-mixin дороже дубля полей |
| Session «всегда звать канон» | Канон + обязательные post-hooks | Иначе `IsSessionGestureActive` сломается |
