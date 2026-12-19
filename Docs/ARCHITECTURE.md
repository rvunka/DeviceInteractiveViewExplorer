# Эталонная архитектура DIVE

Версия целевого контракта: 1.1, 20.11.2026. Документ разработан по поручению владельца
зафиксировать однозначную целевую архитектуру. **Он определяет, каким должен быть
плагин; он не утверждает, что описанное уже реализовано.**

Это единственный владелец архитектурных решений DIVE: границы модулей, ownership,
модель данных и протокол исполнения. Специализированный контракт разборки —
[DISASSEMBLY](Design_DeviceDisassembly.md); реализация, расхождения и обязательные
этапы приведения — [IMPLEMENTATION](IMPLEMENTATION.md). Принципы проекта —
[Plugin Architecture Principles](../../../Docs/Plugin_Architecture_Principles.md).

Названия новых сущностей ниже задают целевые роли и API, а не наличие классов в Source.
Неописанная функция не становится обязательством из слов «эталонная архитектура».

## 1. Назначение и граница продукта

DIVE предоставляет граф действий устройства, кинематические органы, разборку/сборку
и мониторный осмотр. Один граф исполняется камерным и внешним headless-хостом.
Граф и состояние устройства не зависят от камеры, UMG, клавиатуры или GRIP.

Проект владеет IA/IMC, ассетами, доменной логикой устройства, учебным сценарием,
оцениванием, save-game и сетевой authority. MESS владеет электрической моделью;
GRIP — физическим захватом. DIVE не включает эти системы в своё ядро.
KDP остаётся испытательной площадкой, не доказательством готовности продукта.

Мониторный presenter входит в DIVE. OpenXR-ввод, HMD-камера, world-space меню и
haptics принадлежат внешнему VR-хосту. Headless API — полноценный публичный контракт
исполнения, а не скрытый путь через открытие камерной сессии.

## 2. Модули и зависимости

- **DIVECore**: immutable definitions, binding/query/ID/result/value types,
  чистые геометрические mappings, интерфейсы хостов и провайдеров. UE Core,
  CoreUObject/Engine разрешены; зависимости на DIVERuntime, UMG и gameplay-плагины нет.
- **DIVERuntime**: Inspectable, device runtime state/topology, executor/executions,
  built-in actions, Player, monitor session/presenter, camera rig и UI.
  Зависит от Core, UE UI и SharedPluginUtils. Не зависит от GRIP/ACTS/MESS/RuntimeDev.
- **DIVERuntimeDev**: отдельный opt-in Legacy adapter, диагностические команды,
  debug actions и automation. Не участвует в production deployment и cook Shipping.
- **DIVEUncooked**: K2/palette/compiler и editor dump implementation.
  Скомпилированные runtime event bindings находятся в DIVERuntime.
- **DIVEUnrealEditor**: factories, Details, Scan, authoring preview/validation.
  Использует Uncooked; не требует RuntimeDev.
- **DIVEGRIPBridge**: внутренний адаптер Physical к GRIP; нейтральный reflected shell,
  условные private GRIP implementation dependencies. DIVERuntime не зависит от него.

Core/Runtime не содержат BindKey/production BindAction и не загружают IA/IMC по
зашитому пути. RuntimeDev forwards только на semantic Player API; межсистемный
input routing в Legacy не выполняется. Debug Delete/Simulate не входят в стандартный
runtime Catalog и не маскируются как учебная разборка.

CanContainContent=true. Единственный служебный UI asset —
`/DeviceInteractiveViewExplorer/UI/WBP_DIVEOutlinerRow`: минимальный Blueprint-наследник
нативной строки для штатного UListView UE. Поведение и пул строк принадлежат Runtime;
проект не назначает класс строки вручную. Материалы, звуки, IA/IMC, BPs устройств
и примеры принадлежат Content проекта. Скрытый Engine-content fallback отсутствует. Модульная граница
и public/private Build.cs зависимости совпадают с типами публичных заголовков.

## 3. Решение о DIVEGRIPBridge

**DIVEGRIPBridge — внутренний Runtime-модуль плагина DeviceInteractiveViewExplorer.**
Его Source, descriptor entry, документация и release принадлежат DIVE. Отдельного
DIVEGRIPBridge.uplugin в целевой поставке нет. Имя модуля и /Script/DIVEGRIPBridge
сохраняются; перенос контейнера не является переименованием runtime-класса.

DIVECore/DIVERuntime не линкуют GRIP. DIVEGRIPBridge переводит команды Physical
из DIVE в вызовы публичного API GRIP. Физический захват, удержание, вращение тела
и освобождение выполняет сам GRIP; адаптер не содержит собственной копии этих механизмов.
Адаптер отвечает за связь с сессией DIVE: выбор GRIP hand/slot, передачу целевой позы
от курсора и управление правом DIVE задавать эту позу через drive lease.

Публичный UObject-класс адаптера и его настройки доступны системе reflection UE
без обязательной зависимости от GRIP. Код обращения к типам и API GRIP скрыт
в private реализации адаптера и компилируется/линкуется только при включённом
для target GRIP. Слово private относится к размещению кода адаптера, а не к копии GRIP.
В no-GRIP конфигурации класс адаптера остаётся загружаемым и возвращает
MissingBackend до побочных эффектов. Его generated code и DLL imports в этой
конфигурации не содержат GRIP classes/modules.

В .uplugin DIVE ссылка на GRIP Optional и не включает его сама. Наличие папки не
считается включением. Build resolver учитывает Target Enable/DisablePlugins,
project reference, platform/target/configuration filters и доступность модулей;
результат соответствует конфигурации UE plugin manager. Private compile definition
управляет только закрытой реализацией; UHT-описание нейтрально во всех конфигурациях.

Автор включает DIVE и GRIP и назначает provider в Player. Без GRIP осмотр/Interact
остаются работоспособны, Physical недоступен с MissingBackend. Включение DIVE не
включает GRIP и не создаёт его runtime objects. Глобального default-provider нет.

**Причина выбора:** адаптер обслуживает только внутренний Physical путь DIVE Player,
не имеет собственного Content или самостоятельного deployment. Изоляцию зависимостей
обеспечивает граница модуля; отдельный plugin добавлял настройку и отдельный цикл
версий без установленной пользовательской функции. Дополнительная стоимость
нейтрального shell/DLL в DIVE-only конфигурации принята ради цельного подключения
и выпуска. Ускорение исполнения от перемещения файлов не заявляется.

При включённом GRIP адаптер компилируется против его поддерживаемого Hand/Rig API,
даже если конкретный Pawn не использует Physical. Независимый plugin позволял бы
исключать эту интеграцию отдельно; в целевой поставке совместимость адаптера и
поддерживаемого GRIP проверяется как единое обязательство DIVE. Произвольная другая
версия GRIP не получает обещания бинарной/исходной совместимости.

Это пересмотр версии 1.0 по новым доказательствам. Изолированная копия реально прошла
Win64 Editor Development с GRIP absent/on/installed-but-disabled и Game Development
без RuntimeDev с GRIP off. PE imports и UHT проверены; gameplay/cook/Shipping этим
экспериментом не приняты. Метод, patches, manifests и границы —
[PACKAGING RECHECK](Audits/Audit_Packaging_Recheck_2026-11-20.md).

## 4. Минимальный deployment и владельцы

На устройстве автор добавляет **один UDIVEInspectableComponent**. Его managed internals:

- `UDIVEDeviceRuntimeState` — состояние деталей и органов, topology/index/revisions;
- `UDIVEActionExecutor` — подготовка операций, claims и lifetime executions;
- event router — доставка device events и K2 bindings.

Эти объекты имеют Outer=Inspectable и удерживаются Transient UPROPERTY. Части не
требуют authored ActorComponent на каждый mesh. Anchors необязательны и задают
семантическую область/камеру; они не являются владельцами состояния деталей.

На Pawn автор добавляет **один UDIVEPlayerComponent**. Только локально управляемый
Pawn активирует player-side internals:

- `UDIVEMonitorSession` — состояние одной камерной сессии этого Player;
- `UDIVEMonitorPresenter` — UI, view/input lease, cursor/capture;
- instanced `UDIVEPawnPhysicalDriveProvider` — backend Physical, явно назначенный
  автором; пустое поле означает отсутствие Physical backend.

BeginPlay remote Pawn не создаёт руки, camera/UI и input helpers. Acquire local
control активирует internals; потеря control/EndPlay симметрично завершает их до
утраты ссылок на исходный Controller. Передача possession закрывает прежнюю сессию.
Автор не выполняет ручной wiring внутренних ролей.

CameraRig actor, CameraComponent, временный WidgetInteraction и viewport widgets
создаются presenter/session по необходимости и уничтожаются при завершении.
Стоимость runtime объектов не приравнивается к одному authored root. Вне сессии
нет hover/drag/UI ticks; локальность контролируется lifecycle и проверкой входных API.

Для Physical дополнительно нужен GRIP Rig с управляемыми им Hands. Legacy adapter
добавляется отдельно только в dev host. Несколько DIVE Player/Inspectable одной роли
на одном actor — validation error, не выбор первого компонента.

## 5. Scope и идентичность

Камерная сессия принадлежит Player/Controller, **не singleton мира**. Два локальных
игрока имеют разные camera, input, pointer и presentation state. Мир не хранит
единственный active device/PreviousViewTarget. UDIVESessionSubsystem с таким
состоянием не входит в целевую runtime-модель. Старое имя сохраняется только как
stateless World adapter для legacy queries; mutable scope — UDIVEMonitorSession
(LocalPlayerSubsystem), а managed UDIVEMonitorPresenter владеет UMG/input lease.

`UDIVEWorldRegistrySubsystem` хранит только weak-индекс primitive → DeviceEpoch/PartId
для обнаружения зарегистрированной детали внешним host/backend. Он не тикает,
не владеет состоянием деталей, камерой, input или active session. Register/Unregister
устройства атомарно публикуют/удаляют индекс; stale entries не удерживают actors.

Отдельный `UDIVEResourceClaimsSubsystem` координирует claims всех executors мира.
Он хранит weak receipts и индексы занятости, не тикает и не дублирует состояние частей.
Control scope включает component/body alias, Part — весь compiled aggregate, Device —
все ресурсы эпохи. AdditionalResources добавляют целые Parts. Получение набора атомарно.
Host capabilities неизменны в lifetime host identity. Mutating hooks protected,
синхронны и вызываются только executor; BP Call Parent допустим внутри своего override.
Pre-grab ReservePart использует тот же opaque ExecutionHandle и общий claim lifetime.

Device runtime state принадлежит конкретному Inspectable. Catalog asset разделяется
как immutable configuration. Исполнение не меняет asset и не хранит на нём World,
ActiveTarget, делегаты или rest. Определение действия не является исполнением.

- `DeviceEpoch` обозначает lifetime зарегистрированного устройства.
- `BindingId` идентифицирует binding внутри объединения component+Catalog.
- `PartId` — непрозрачный ID зарегистрированного узла в DeviceEpoch; один binding
  Threaded на много болтов создаёт несколько Part records.
- `ComponentKey` учитывает actor instance/path и компонент; один FName mesh не
  считается уникальным в дереве child actors.
- `ExecutionHandle` содержит DeviceEpoch, sequence/generation и owner host.
- `Anchor PartId`/semantic focus ID не подменяет PartId runtime-узла разборки.

Ссылки наружу weak и проверяются перед применением. Execution/part records не
удерживают уничтоженные actors через скрытые сильные связи. Handles другой эпохи
отказывают с StaleHandle. Все изменения мира и состояния исполняются на game thread.
Потоковые вызовы API отклоняются; mutex не подменяет протокол синхронного повторного входа.

## 6. Authoring и компиляция topology

Catalog/Bindings остаются единственным authoring membership действий. Component
bindings дополняются Catalog bindings в стабильном порядке; разделы меню не задают
ownership деталей. Непустой BindingId уникален; обязательные структурные bindings
без ID не проходят validation.

При регистрации строится `FDIVECompiledDeviceTopology`: component index,
component→semantic ID, resolved queries, parts/root/payload, Holders и обратные связи,
resource map и исходные authored poses/parents. Query разрешается по зарегистрированным
данным устройства; результат не пересоздаётся из уже изменённого scene attachment.

Для Demount с несколькими target matches автор явно задаёт уникальный Root query.
Выбор корня по минимальной текущей attach-глубине исключён. Root входит в тот же
агрегат; payload и independent части однозначны. Два определения владельца одной
детали, циклы Holders, неоднозначные root/drive queries и пересечения агрегатов,
нарушающие независимость деталей, являются ошибками. Preview показывает резолв.

Полная topology строится на bind/rebind и при structural authoring changes.
Операция использует один согласованный snapshot; predicates не перестраивают
semantic registry и всё дерево для каждого вызова. Revision раздельны для topology,
состояния и presentation. Catalog replacement подготавливает новую configuration,
отменяет несовместимые executions и публикуется атомарно. Сохраняемые Part records
переносятся по идентичности; несовместимое изменение отклоняется с TopologyMismatch,
не удаляет rest и не оставляет половину старых bindings.

Внешний host изменяет структуру через Register/Unregister/NotifyExternalChange.
Несогласованная внешняя мутация обнаруживается на границе операции, останавливает
затронутые executions и требует успешного rebind. Кэш не обещает обнаружение любых
произвольных изменений без notification. Scene attachment — проекция состояния,
не единственный источник логического Seated/Demounted.

## 7. Definition, execution и постоянное состояние

`UDIVEActionDefinition` — immutable настройки и требования операции: execution class,
label/presentation, pure Condition, target/DriveTarget и параметры жеста. Catalog
содержит определения. Runtime-запись в definition и multicast на template запрещены.

`UDIVEActionExecution` — отдельный transient UObject на одну instant/continuous
операцию, Outer=Executor. Он хранит context, фазу, host handle, текущий жест и
подписки. Executor удерживает его сильной Transient ссылкой до конца доставки
финальных событий. Объект создаётся на операцию, не на каждый tick.

Разделение lifetime не требует двух авторских Blueprint assets на простое действие:
стандартное native definition хранится inline в Catalog, автор пишет один execution
BP и задаёт его класс/параметры. Editor не заставляет создавать отдельный definition
BP только ради Execute hook.

`UDIVEDeviceRuntimeState` хранит значения органов, seated rest, screw progress,
Part records, снятые aggregates и installation records. Состояние не исчезает при
смене session, выбора действия или замене Catalog с совместимой topology.
Reconstruction устройства создаёт новую эпоху и завершает прежние executions;
старые handles не обращаются к новым компонентам.

Blueprint расширение разделено так же: definition содержит редактируемые параметры,
execution BP реализует ограниченные Begin/Update/End hooks, Condition читает context
и readonly state без побочных эффектов. World берётся из execution/device context;
definition не использует GetWorld или скрытую глобальную camera session.

## 8. Подготовка и результаты операций

Хост передаёт явный device, hit/touch, view origin/direction, host capabilities и
источник ввода. `PrepareInvocation` формирует единый `FDIVEPreparedInvocation`:
definition/binding, исходный PickTarget/PickHit, resolved Target/PartId,
state/topology revision, view/ray и набор требуемых resources.

DriveTarget разрешается **до** оценки availability. Меню, primary resolver и Execute
используют одну подготовку и одну причину недоступности. Исходный pick сохраняется
для Focus/Isolate. При изменении revision между меню и кликом операция повторно
готовится; stale menu entry не исполняется на прежнем предположении.

`FDIVEActionAvailability` разделяет Visible, Enabled и Reason. `FDIVEActionResult`
содержит success/status, reason, handle и затронутую сущность. Обязательные причины:
Busy, ConditionFailed, AmbiguousTarget, TargetLost, DeviceLost, StaleHandle,
TopologyMismatch, MissingBackend, MissingRest, InvalidHost, LeaseDenied, LeaseLost.
Повторный Install даёт AlreadySeated; это отказ без мутаций, не повторный commit.
Типы результатов не содержат GRIP-классов. Логи и UI используют тот же result.

Name > semantic PartId > Tag > Any задаёт primary ranking; tie сохраняет authored
order. CanExecute/availability=false позволяет fallback. Sole continuous — implicit
primary; Instant требует явного индекса. Presentation фильтрует меню; capabilities
и preconditions проверяются независимо и не обходятся прямым Execute.

## 9. Протокол исполнения и владение resources

Фазы: Preparing → Starting → Active → Ending → Completed/Cancelled/Failed.
Terminal execution не возвращается в Active. Синхронные callbacks не прерывают
переход: команды из notifications становятся в очередь до завершения текущего
перехода и затем проверяются заново по generation/revision.

1. Prepare валидирует host/device/target и readonly preconditions без мутаций.
2. Нативный SubmitWithReceipt публикует opaque Queued receipt до hooks; это ещё не
   владение resources. Executor повторно проверяет запрос, атомарно резервирует
   resources и переводит record в Starting **до** внешнего Begin. Один ресурс имеет
   одного mutation owner; отказ — Busy. Queued strategy создаётся только при Start.
3. Begin либо приводит execution в Active, либо откатывает собственные эффекты
   и освобождает reservation. Self-completion в Begin завершается тем же протоколом.
4. Update принимает handle, проверяет phase/owner/target и изменяет только свои
   resources. Потеря объекта переводит execution в окончание с явной причиной.
5. End сначала делает повторный End идемпотентным и закрывает вход новых updates,
   применяет commit/cancel, освобождает только собственные claims и подписки,
   фиксирует terminal state. Затем публикует финальные значения/события со снимком
   прежнего context. Handle уже нельзя использовать для повторной мутации.

Resource identity задаётся Part/control/aggregate и каналом мутации, не указателем
Action. Разные executions одного definition допустимы на независимых resources.
Два host не могут одновременно изменять один control/part. Camera и headless
имеют независимый lifetime: End monitor session не отменяет чужие headless handles.

События устройства: InstantCommitted, GestureStarted, ValueChanged, GestureEnded
с EndReason и immutable context/handle. K2 фильтрует definition class/BindingId/PartId.
Press публикует 1 после успешного Begin и 0 ровно один раз при любом End. Instant
не сообщает успех до commit. Callback не получает ссылку на изменяемый asset state.
Публикация событий не означает новый способ обхода executor.
Cancel публикует восстановленное итоговое control value до GestureEnded. Атомарность
DIVE охватывает собственный state и заявленные resources; произвольные внешние
эффекты проекта не обещаются как автоматически откатываемая транзакция.

## 10. Кинематические органы и разборка

Rotary/Linear/Threaded работают в локальной системе координат органа. Rest/range и
committed value принадлежат control state устройства; повторный grab не расширяет
пределы. Геометрическое движение — основной mapping, screen delta fallback имеет
определённые dead-zone/seed правила без скачка при смене пути. Движение корпуса
меняет world frame, но не rest и не диапазон органа.

Поддержанный профиль — Movable кинематический control с определённым parent и
коллизией для query, без самостоятельной simulation/auto-weld. Симулирующий корпус
разрешён как parent, но жест не останавливает его скорости. Неподдержанный профиль
отклоняется до мутации; Begin не делает скрытые unweld/physics/mobility conversions.

Domain value содержит Current, Min, Max и Unit/Suffix раздельно. Normalized — 0..1
в механическом диапазоне; span не выдаётся за абсолютный максимум. Momentary Press
не является toggle и не хранит доменное электрическое состояние.

Разборка использует device-owned topology и installation records. **Install —
дискретное восстановление исходной seated-позы и сброс screw progress в 0.**
Возврат в выкрученную позу и отдельный режим закручивания в этот контракт не входят.
Полный контракт агрегатов, Holders, Disposition и atomic Install —
[DISASSEMBLY](Design_DeviceDisassembly.md), без его дублирования здесь.

## 11. Monitor session, ввод и представление

Session phases: Inactive → Starting → Active → Ending → Inactive. Starting/Ending
защищены от повторного входа тем же queued-command протоколом. Session ID/generation
отделяет старые callback/pointer/menu entries от нового открытия.

RequestInspection получает явный local Player/Controller и Inspectable; поиск первого
local controller в мире исключён. Session захватывает view/input lease у host policy,
создаёт CameraRig/pointer и presenter, применяет начальный фокус и публикует Started
после успешного commit. Ошибка любого шага симметрично освобождает созданное.

Host input policy выдаёт token и точную операцию восстановления своего режима.
Cursor/click flags не используются для угадывания FInputMode. Presenter сохраняет
собственные capture/lock/look/move изменения и освобождает их ровно один раз.
Новый владелец UI/input не перетирается старым token. Политика IA/IMC и приоритет
ACTS/GRIP остаются у проекта; никаких взаимных Legacy-перехватчиков.

Завершение: блокировать новые команды; закрыть menu/pointer с release; отменить свои
executions и drive; снять свои isolation/hover overlays; восстановить lease; удалить
rig/widgets; опубликовать Ended с terminal context. Повторный End ничего не меняет.
Device/target loss, possession loss и teardown используют этот путь, не отдельный
неполный cleanup. State деталей и чужие headless executions сохраняются.

Любая смена Interact/Physical отменяет несовместимый активный жест до изменения
mode. Cancel control возвращает позу/значение начала жеста; уже committed Disposition
не откатывается закрытием сессии. Cancel physical grab сохраняет физическую позу и
скорость тела, не телепортирует его назад.

Рекомендуемые IA проекта и единственный target routing:

- `IA_DIVE_Orbit`: Started → HandleOrbitPressed; Completed/Canceled → HandleOrbitReleased.
  Monitor view adapter читает один pointer sample за кадр; при удержании gate session
  получает его delta. Второго параллельного OrbitDelta input path нет.
- `IA_DIVE_Zoom`: значение/знак оси → HandleZoomIn/Out; при своём physical drive
  команда меняет hold depth через provider.
- `IA_DIVE_PrimaryAction`: Started → HandlePrimaryActionPressed;
  Completed/Canceled → HandlePrimaryActionReleased.
- `IA_DIVE_FocusTarget` / `IA_DIVE_ContextMenu`: Started → HandleFocusUnderCursor /
  HandleContextMenuRequested.
- `IA_DIVE_Back` / `IA_DIVE_Exit`: Started → HandleNavigateBack / HandleExitSession.
- `IA_DIVE_SetMode_Interact` / `_Physical`: Started → SetInteractionMode.
- `IA_DIVE_ManualRotate`: Started → HandleManualRotatePressed;
  Completed/Canceled → HandleManualRotateReleased.

Имена обозначают рекомендации для Content, не assets плагина. События идут в
конкретный Player; старые способы подключения текущего кода описывает QUICKSTART.

## 12. Pick, панели, outliner и invalidation

Interact pick ограничен зарегистрированными primitives устройства, учитывает
Skip/exclusions, visibility и authored proxies. Proxy не позволяет игнорировать
blocking occluder. Physical pick работает по телам мира; object-type fallback
ограничен ближайшей блокирующей преградой по явной visibility policy.

Pointer pipeline: свежий ray/hit → SetCustomHitResult → обновить widget path/movement
→ press. Tick order определён; совпадение cursor/camera не считается доказательством
неизменности движущейся панели. Pressed pointer освобождается на input cancel,
mode/session change и потерю цели. Catalog primary на WidgetComponent не запускается.
Каждый local presenter имеет собственный virtual pointer/user identity.

Hover сохраняет/возвращает только свой overlay token. Sample включает view projection,
viewport, pose и device/pick revision; для динамических целей актуальность проверяется
во время UI tick. Outliner — projection device state, не новый dispatcher/источник
ownership. Обновление state/topology публикует revision/affected IDs; строки и
availability инвалидируются адресно. Внешний host обязан уведомлять о мутациях.

Isolate применяется через per-view HiddenPrimitives конкретного local presenter;
hover рисуется его view-filtered proxy/material pass. Глобальные SetHiddenInGame и
SetOverlayMaterial на device meshes не реализуют независимое представление двух
local users. Stash — world state устройства и действует на все views; isolation —
presentation state конкретной сессии. Highlight proxies входят в runtime cost presenter.

LMB строки Seated/Blocked выбирает и фокусирует; Demounted/Stash выбирает без Install.
RMB формирует тот же PreparedInvocation/Availability, что и pick. Hidden/Stash узлы
доступны из списка и не исчезают из-за отсутствия collision. Presentation не меняет
состояние детали; isolation и снятие части имеют разный lifetime.

## 13. Backend и GRIP

Player имеет один явно назначенный instanced provider. Provider не выбирается
последним StartupModule и не хранится в глобальном class pointer. Пустой provider
даёт MissingBackend; Physical недоступен, Interact/осмотр работают.

Provider контракт: PrepareDrive → BeginDrive → UpdateDrive → EndDrive с opaque
DriveHandle, status/reason и явными owner/target/view/ray. Player не реализует
backend-интерфейс и не ищет backend среди компонентов Pawn; reflected SPI принадлежит
явно назначенному provider. Хост задаёт cursor policy;
backend не угадывает другой camera ray. Provider сообщает внешнее завершение и
потерю ownership, а не оставляет session ждать следующего клика.

GRIP Bridge связывает явный Rig reference + SlotId на том же Pawn и фиксирует
конкретную Hand на весь DriveHandle. N>1 без явной ссылки и несогласованные
Rig/Hand/owner — отказ. Rig владеет слотами/Hands; provider владеет своим drive,
lease, подписками и presentation tokens. Отдельного device Bridge component нет.

Acquire lease обязателен до изменения Hand/захвата. Отказ не меняет тело. Все записи
идут через Feed; результат каждого вызова обрабатывается. Direct setter fallback
после Denied/InvalidLease запрещён. При потере lease DIVE прекращает запись;
не отпускает захват преемника. Правила drive/grab ownership и terminal cleanup
определены в [архитектуре GRIP-адаптера](GRIP_BRIDGE.md).

Захват зарегистрированной детали также получает Part resource claim через executor
её устройства. Install не меняет удерживаемое другим owner тело: получает Busy.
Bridge передаёт claim между физическим host и device state и освобождает его на
фактический Release/подтверждённый handoff. Другие host-драйверы используют тот же
reservation API **до** изменения тела; пассивное наблюдение OnGrabStateChanged после
захвата не заменяет reservation. Прямой GRIP-вызов в обход интеграционного host API
не получает обещания взаимного исключения. Неучтённая мутация инвалидирует state.

## 14. Диагностика и authoring validation

Один validation pipeline обслуживает Data Validation, Scan и Preview; различаются
только формат/точка запуска. Проверяются IDs, resolve, ownership, topology/Holders
cycles, control physics profile, Catalog, backend references, root count, input
policy и widget hardware-input configuration. Ошибки сообщают device/part/binding,
reason и конкретное поле автора. «Не удалось» без reason недостаточно.

Preparation/availability/validation используют общие resolvers. Preview показывает
effective primary, driven target, root/payload, Holders/held-by и недоступность.
Предикаты чистые, повторный вызов не меняет мир. Наличие IsDataValid не заменяет
сценарий исполнения. Debug/runtime instrumentation не включает Legacy input.

## 15. Приёмка эталона

Все пункты обязательны; соответствие документа не является результатом проверки кода.

1. DIVECore/Runtime независимы от GRIP/ACTS/MESS/RuntimeDev; public headers согласованы
   с Build.cs. Editor и Game Development/Shipping без RuntimeDev собираются в чистом host.
2. DIVE с внутренним Bridge проходит GRIP absent, enabled и installed-but-disabled
   в Editor/Game Development/Shipping. No-GRIP UHT/imports не содержат GRIP references;
   Interact работает, Physical возвращает MissingBackend без side effects. GRIP on
   проходит реальный grab. Включение одного DIVE не включает GRIP автоматически.
3. Recursive Begin/End/EndSession, self-complete в Begin, два hosts на одном resource,
   stale handles, callback-restart и failure rollback не оставляют захватов/подписок.
   Последовательность Press=1/0 и terminal event проверяется фактическими listeners.
4. Несколько устройств/локальных игроков/разных resources независимы; remote Pawn
   не создаёт player helpers. Посессия, target/device loss и teardown восстанавливают
   исходный view/input и завершают только принадлежащие owner операции.
5. Крышка с payload и несколько болтов проходят два полных цикла снять→Install.
   Ненулевой pitch, fractional turns, inverse Holders, Stash/isolation и Catalog
   replacement не теряют state. Недопустимая structural migration атомарно отказывает.
6. Две реальные widget-кнопки получают правильный click при движении и press в одном
   кадре; drag/cancel/teardown симметричны. Динамические цели и external invalidation
   обновляют hover/outliner. Тело за blocking shell не захватывается fallback-трассой.
7. Реальный GRIP проходит Denied, preemption/handoff, внешний Release, lost simulation,
   Rig/Hand removal и commit/cancel без воздействия на чужой token/grab.
8. Blueprint compile/reload, cook и packaged smoke подтверждены source snapshot,
   target/configuration и fixture. Skipped test не засчитывается как выполненный.
9. Повторный обход query ограничен одним operation snapshot. Измеряются menu-open,
   outliner rebuild и active/idle CPU на 10/100/1000 primitives с указанными anchors,
   bindings, depth, частотой мутаций и машиной. Проценты ускорения без замеров не заявляются.

Приведение существующего кода и статусы приёмки ведутся только в
[IMPLEMENTATION](IMPLEMENTATION.md). В эталоне нет этапа «оставить неопределённым».

## 16. Перепроверка остальных решений

Остальные границы проверены отдельно от упаковки адаптера; они не меняются вслед
за повторным вопросом. Основания решений:

- Definitions/executions разделены из-за разных lifetime, reentrancy и конфликтов
  общего ActiveContext, а не ради количества классов. Per-operation UObject выбран
  для BP hooks; per-frame allocation и второй обязательный авторский asset исключены.
- Device-owned state и compiled topology устраняют потерю root/rest после detach и
  Catalog rebuild. Не вводится отдельный авторский Part Graph рядом с Bindings.
- Per-Player session следует scope Controller/view/input. World registry нужен
  исключительно для reverse lookup физического hit; он не дублирует device state.
- Rig/Hand/lease/grab имеют отдельные identities. Передача transform lease не даёт
  старому owner права отпустить grab преемника. Part claim получается до мутаций,
  а не считается гарантированным по последующему событию GRIP.
- Кинематический профиль не маскирует изменение physics-state, discrete Install
  имеет явно выбранную seated/progress=0 семантику. Ручная симуляция закручивания
  после наживления не является неявным обязательством этой команды.
- Topology — компактные typed arrays/maps с forward/reverse adjacency; отдельный
  универсальный graph/storage framework не создаётся. GDSK/SMDS Core проверены как
  альтернативы; их graph merge/slot reuse API не нужен этому operation snapshot.
  Execution sequence не переиспользуется внутри DeviceEpoch; слот-аллокатор ради
  одного handle не требуется.
- Пять основных модулей изолируют editor/compiler/dev от production; шестой Bridge
  изолирует GRIP. Input/Content остаются у проекта. Эти границы не требуют переноса
  gameplay plugins в game module и подтверждаются build dependency graph.

Эталон 1.1 определяет конечную модель. Успешный packaging prototype не означает,
что остальные переходы рабочего Source уже реализуют эту модель.
