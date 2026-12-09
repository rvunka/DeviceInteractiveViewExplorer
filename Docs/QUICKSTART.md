# Настройка и авторинг DIVE

Руководство по текущему semantic API, обновлено 22.11.2026 после прохода controls,
per-Player session/presenter и GRIP ownership. Контракт — [ARCHITECTURE](ARCHITECTURE.md),
точные доказательства и оставшиеся выпускные gates — [IMPLEMENTATION](IMPLEMENTATION.md).

## Минимальное подключение

1. Включить `DeviceInteractiveViewExplorer`. Для Physical-захвата явно включить
   `GraspRigidbodyInertialPhysics` и настроить [внутренний GRIP-адаптер](GRIP_QUICKSTART.md).
   Отдельный DIVEGRIPBridge plugin reference удаляется; имя модуля сохраняется.
2. На device actor добавить `UDIVEInspectableComponent` и pickable primitives.
3. На локально управляемом Pawn добавить один `UDIVEPlayerComponent`.
4. В Blueprint проекта вызвать Inspectable `Request Inspection`, передав явного
   локального PlayerController и Params. Старые `Request Session`/`With Params`
   работают только при одном подходящем LocalPlayer. Для ACTS: событие device `OnActionExecuted` →
   `Try Request Session From Action Id`; принимается только `OpenDIVE`.
5. Настроить Enhanced Input проекта по таблице ниже. Для быстрых PIE-проверок можно
   отдельно добавить `UDIVELegacyKbmInputComponent` из RuntimeDev.

Game module C++ и Build.cs для подключения не меняются. DIVE не создаёт IA/IMC.
Проект сам переключает контексты и подавляет конкурирующий gameplay-ввод.

## Регистрация и изменение устройства

Inspectable автоматически вызывает RegisterDevice в BeginPlay. Для процедурно
созданного устройства сначала подготовьте компоненты, attachments и Bindings/Catalog,
затем вызовите RegisterDevice. Baseline позы фиксируются до первого жеста.

Для Demount binding с несколькими Targets задайте **Root**: query должен выбрать
ровно один primitive из Targets. Пустой Root разрешён только для одного target.
Непустой DriveTarget также должен иметь единственный match; близость в attachment
не устраняет неоднозначность. Для одинаковых component names в child actors задайте
различающие tags/semantic anchor IDs. Runtime PartId — отдельный непрозрачный GUID.

Catalog во время работы меняется через SetActionCatalog: при TopologyMismatch
прежняя конфигурация и состояние сохраняются. Прямое изменение topology/Bindings
требует NotifyExternalChange и успешного RebindDevice; до этого операции блокируются.
Совместимый rebind сохраняет Part IDs, rest и committed state даже после Stash.
Несовместимое устройство реконструируется через UnregisterDevice → construction →
RegisterDevice; старые handles/Part IDs принадлежат прежней эпохе.

UDIVEWorldRegistrySubsystem.FindRegisteredPart позволяет native/BP host найти
зарегистрированное устройство и epoch/PartId по primitive. Реестр не владеет сценой.
Границы проверенных сценариев и оставшиеся работы — [IMPLEMENTATION](IMPLEMENTATION.md).

## Pick и authored viewpoints

Меш или Box/Sphere/Capsule должен участвовать в query и Block `Pick Trace Channel`
(по умолчанию Visibility). Профиль Trigger часто игнорирует этот канал.
Shapes могут быть Hidden in Game; hidden mesh-proxy требует тега `DIVE.PickProxy`.
`DIVE.Skip` и `Pick Interaction Exclusions` исключают цель из интерактивного pick.
Проверьте shell перед панелью: дальняя цель может не попасть в hits трассы.

Binding Component Tag сопоставляет собственные Component Tags, Component Name —
имя/нормализованное BP-имя. Part Id используют для primitive, присоединённого под
`UDIVEAnchorComponent` с этим PartId; имя Box само по себе не является PartId.
Anchor — необязательная точка камеры. `Default Start Focus Id` может указывать
на Anchor PartId или pickable mesh. Focus выполняется явно, не при каждом primary.

`DIVE | Camera | Camera Settings` задаёт чувствительность, zoom limits, масштабирование
шага с расстоянием, fit по bounds и Focus Blend Duration. Для общего пресета назначить
Device Definition и включить `bUseDeviceDefinitionSettings`. Это пресет камеры,
не описание электрической модели устройства.

`DIVE | Pick | Hover` задаёт default overlay и overrides по имени/PartId.
Материал должен быть рассчитан на mesh overlay. Без материала подсветки нет;
отсутствие материала не отключает pick для мировых панелей.

## Каталог и действия устройства

Content Browser → DIVE предлагает Action Catalog, Device Action, Continuous Device
Action и Action Condition. Назначить Catalog на Inspectable; Sections группируют
меню, Bindings связывают query с instanced Actions. Локальные Bindings компонента
дополняют Catalog. Первоначальные Focus/Isolate можно удалить. Разрушительные
debug-действия добавляются только явным `UDIVEDevActionLibrary::AddDebugDefaults`
из RuntimeDev; в production Catalog они не входят. Старый `Add Admin Defaults`
сохранён как неисполняемый совместимый alias для загрузки прежних Blueprint.

Для Instant BP переопределить Execute, использовать Context.DeviceHost/Target,
вернуть true при успехе. Доменную логику удобно вызывать через интерфейс устройства.
Condition Evaluate читает состояние без побочных эффектов. При override CanExecute
вызвать Super, чтобы сохранить Condition. Дефолтный GetDisplayState скрывает строку
при ложном Condition и отключает её при ложном CanExecute.

PrimaryActionIndex выбирается в Binding. Единственный continuous Action автоматически
становится primary; единственный Instant — нет, для него нужен индекс 0.
Правила specificity и fallback — в ARCHITECTURE; не устранять случайную неоднозначность
перестановкой мешей в Components.

## Typed host API

Для новых native/BP интеграций: Inspectable → GetActionExecutor → RegisterHost с явным
UObject owner. Подписаться на один OnActionEvent router до Submit; instant event может
прийти до возврата Submit. Inspectable.PrepareAction(Host, Action, Context) →
Executor.Submit(Prepared) возвращает status/reason/handle. Queued не равен успеху.
UpdateAction/EndAction используют тот же Host + Handle. ReleaseHost отменяет только
его операции; terminal result брать из события/возврата, не хранить receipt как save-game ID.

GetExecution(Host, Handle) даёт record; strategy GetAction у queued запроса ещё nullptr.
Из execution hooks: Get Outer Object → Cast to DIVEActionExecution → GetHost/GetHandle/
GetContext/RequestEnd. Самозавершение commit в Begin выполняется после успешного hook;
cancel сильнее commit. Mutating hooks не являются внешними entry points; вне hooks
действия направлять через executor. FindActionInstance — authoring prototype,
GetActiveActionExecution — только legacy slot, а не список typed операций устройства.

Typed события Started/ValueChanged/Ended/InstantCommitted/Rejected дополняют старые K2
события ниже. Для терминального device-loss внешнему host подходит executor router.
Полные semantics/границы claims и reason codes —
[реализация протокола](IMPLEMENTATION.md#проверенный-execution-механизм--22112026).

## События и значения

На Event Graph device Actor BP: DIVE → Events → DIVE Action Event / DIVE Action Value
Event нужного класса. BindingId в Details ограничивает событие одним слотом; пустой
принимает соответствующий класс из всех слотов этого устройства.

- Action Event: успешный Execute либо Begin, не завершение Threaded.
- Value Event: текущий FDIVEInteractionValue. Threaded Absolute — витки,
  AbsoluteMax — порог; на пороге публикуется значение снятия.
- Momentary Press: Normalized 1 при Begin и 0 при End, включая отмену.
- Unlimited Linear: Absolute — сантиметры, AbsoluteMax=0, Normalized не доля позиции.

Не подписываться на OnExecuted/OnValueChanged authoring action в Catalog или Bindings
Inspectable: они не являются текущим запуском. Executor компилирует immutable definition
и создаёт отдельную strategy для каждого execution. FindActionInstance/GetAllActionInstances
возвращают authoring prototypes. GetActiveActionExecution → GetAction описывает legacy
slot соответствующего host; для typed операции использовать GetExecution(Host, Handle).
У continuous GetInteractionContext даёт снимок контекста.
После правок authoring settings нужен rebind/invalidation для новой definition. Inspectable `On Action Executed`/`On Action Value Changed`
подходят для общего логирования. Notify Action — простой fan-out без своей логики
или checkmark. Для тумблера с галочкой использовать Instant BP и GetDisplayState,
который читает состояние устройства.

## Кинематические органы

1. Поставить тег на moving primitive, например `DIVE.Knob`, `DIVE.Slider`, `DIVE.Bolt`.
2. Создать Binding с Rotary Drive, Linear Drive, Threaded Drive или Momentary Press.
3. Задать ось и пределы: стандартный cylinder UE ориентирован по Z; Rotary Z —
   вращение, Linear X — сдвиг по рельсу. Пределы относятся к rest регистрации устройства,
   а не выдаются заново при каждом нажатии. Rest/committed state хранится на устройстве
   и сохраняется при смене action instance; native Begin требует Context.SourceComponent=Inspectable.
4. В Interact удерживать primary; из контекстного меню continuous запускается
   модально до следующего primary, отмены или self-completion. Для PTT предпочтителен
   hold, а не menu-latch.

Rotary/Threaded используют полярный жест, Linear — проекцию на ось; при вырожденном
ракурсе применяется fallback DegreesPerPixel/CmPerPixel. Control должен быть Movable,
кинематическим, с parent и query collision, без simulation/weld/auto-weld. Prepare
отказывает неподдержанному профилю до Begin; Begin не преобразует physics и не
останавливает скорости корпуса. Pointer mapping выполняется в parent/socket frame,
поэтому перемещение корпуса не меняет local rest и диапазон.

Domain Readout у ограниченных Rotary/Linear отображает Normalized на Domain Min/Max
и суффикс. FDIVEInteractionValue передаёт Absolute, AbsoluteMin, AbsoluteMax и
bHasDomainRange раздельно: 230 в диапазоне 220…240 показывается как 230 [220…240].
Электрическое состояние остаётся на устройстве/MESS.

Если хит приходится на гнездо, а двигаться должна палка, назначить Action Drive Target
по имени/тегу палки. Query должен разрешаться однозначно; полный контракт —
[разборка и многомешевые органы](Design_DeviceDisassembly.md).

## Разборка

Авторинг Cover + Bolts, Disposition, Holders, меню Install и текущие ограничения
описаны только в [документе разборки](Design_DeviceDisassembly.md).
RuntimeDev Delete Mesh уничтожает компонент; учебный съём выполняется действиями разборки.
Install использует отдельную запись детали на устройстве: возвращает seated-позу до
выкручивания, сбрасывает screw progress и проверяет обратные Holders. Текущие игровые
сценарии, включая два цикла и mid-apply rollback, описаны в [IMPLEMENTATION](IMPLEMENTATION.md).

## Мировые панели

На `UWidgetComponent` выключить Receive Hardware Input. Collision profile UI либо
другой профиль должен Block pick channel. Interact направляет primary через
WidgetInteraction Custom hit с немедленным обновлением Slate path перед press;
catalog primary на панели не выполняется. Каждый presenter имеет отдельный virtual
user/pointer, mode/target/session loss закрывает press. Проверить
реальное нажатие, drag/release, перекрытие shell и teardown в PIE.

## Ввод игрока

Рекомендуемые имена принадлежат Content проекта; это не assets плагина.

| IA проекта | Событие и вызов на DIVE Player |
|------------|------------------------------|
| IA_DIVE_Orbit | Started → HandleOrbitPressed; Completed/Canceled → HandleOrbitReleased; Player сам читает мышь |
| IA_DIVE_Zoom | Знак оси → HandleZoomIn/Out; при pawn grab меняется hold distance |
| IA_DIVE_PrimaryAction | Started → HandlePrimaryActionPressed; Completed/Canceled → HandlePrimaryActionReleased |
| IA_DIVE_FocusTarget | Started → HandleFocusUnderCursor |
| IA_DIVE_ContextMenu | Started → HandleContextMenuRequested |
| IA_DIVE_SetMode_* | Started → SetInteractionMode |
| IA_DIVE_Back / IA_DIVE_Exit | Started → HandleNavigateBack / HandleExitSession |
| IA_DIVE_ManualRotate | Started → HandleManualRotatePressed; Completed/Canceled → HandleManualRotateReleased, только активный pawn grab |

Альтернативный путь орбиты для оси хоста: передавать Triggered → HandleOrbitDelta,
самостоятельно ограничивая вызовы своим orbit-жестом, без HandleOrbitPressed/Released.
При удерживаемом HandleOrbitPressed метод HandleOrbitDelta игнорирует дельту.
Для удерживаемых команд направлять и Completed, и Canceled на Released; проверить
завершение при удалении IMC/потере ввода. Exit разрешён при открытом меню.
Смена режима отменяет несовместимый live-жест и освобождает pointer.

Legacy KBM (dev-only): MMB — orbit, колесо — zoom/hold distance, LMB — primary,
RMB — menu, G — focus, Tab — mode, Ctrl+Z — back, Backspace — exit, I — isolate,
R — manual rotate. Биндинги активны во время сессии; это не production-политика IMC.

## Диагностика и headless

RMB по actor в Editor → DIVE Scan Device / DIVE Dump Device. Console PIE:
`DIVE.DumpDevice [NameSubstring]`, `DIVE.DumpAll`; результат — `Saved/DIVE/Dumps/`,
toast и LogDIVE. Scan и IsDataValid проверяют данные, не заменяют запуск сценария.

Headless-хост собирает pick/context и строки World через Inspectable, вызывает
ExecuteAction, тикает UpdateActiveInteraction и обязательно EndActiveInteraction.
При MakeActionContext передать свой view/ray (`bOverrideView=true`). Не вызывать
RequestSession для standing-VR панели. Готовый VR-хост этим руководством не поставляется;
его граница — [два глагола](Design_PhysicalControls_OneState_TwoInputs.md).

## Подготовка, права и hooks

Для команд используйте Inspectable.ExecuteAction либо PrepareInvocation → Submit;
UpdateAction/EndAction адресуются выданному handle. Prepare не резервирует ресурсы,
Submit повторно проверяет актуальность. Ограниченные stock controls передают
фактические AbsoluteMin/AbsoluteMax и Unit с bHasDomainRange=true; старый span-формат
остаётся только legacy-адаптером. Reason и PartId доступны в typed result/display.
RegisterHost даёт Mutate по умолчанию. RegisterHostWithCapabilities явно задаёт Flags,
InputSource и доступность physical backend; повторный owner сохраняет прежние права.
Session-only Focus/Isolate/Admin требуют соответствующий host активной сессии.

У custom action ResourceScope по умолчанию Part; Control подходит для независимого
привода, Device — для изменения всего устройства. AdditionalResources — queries целых
дополнительных Parts. Объявляйте все изменяемые ресурсы: executor не выводит эффекты
произвольного пользовательского кода. Query должен разрешаться в registered topology.

Execute/BeginInteraction/UpdateInteraction/EndInteraction реализуются как protected
native/BP overrides, а не вызываются напрямую. В Blueprint допустим Call Parent внутри
соответствующего override. Старые ручные call nodes и latent/async nodes action Blueprint
дают compile error: замените вызов публичной командой executor, задержку вынесите в host.
Сохранённые пользовательские assets требуется перекомпилировать; полный migration/cook
остаётся пакетом 5, Saved fixtures не мигрируют Content автоматически.

Для внешнего physical host ReservePart(Host, PartId) выдаёт ExecutionHandle до grab;
удерживайте его до Release и завершайте через EndAction. Потеря lease передаётся явно
EndAction(..., false, EDIVEActionReason::LeaseLost/LeaseDenied). Backend обязан согласовать
реальный grab с reservation; интеграция этого ownership в GRIP относится к пакету 4.

## LocalPlayer, presenter и input lease

UDIVEMonitorSession получается через ForController/GetLocalPlayerSubsystem. Камера,
focus/isolation, меню и жесты независимы у разных локальных игроков. Managed
UDIVEMonitorPresenter создаётся внутри DIVE Player: второй компонент на Pawn не нужен.
UDIVESessionSubsystem сохранён как stateless World adapter для старых query consumers;
он не владеет камерой/input и не выбирает игрока при неоднозначности. Старые Blueprint
WorldSubsystem nodes переводятся на LocalPlayer API при миграции Content в пакете 5.

Для callback-start используйте typed MonitorSession.RequestInspection: Queued означает
принятый запрос, не завершённый start. Start/End выполняются одной очередью после текущего
cleanup; повторный причинный цикл подавляется. Legacy TryBeginSession внутри callback
не запускает вложенную сессию. Команды другого Controller не обслуживают эту session.

Хост задаёт AcquireInputLease(Token) и ReleaseInputLease(Token) на DIVE Player.
Acquire возвращает разрешение; Release — сохранённый callback брокера, восстанавливающий
точный исходный input mode. DIVE не угадывает FInputMode по cursor flags и без брокера
вообще не меняет input mode. Собственные cursor/look/move слои очищает presenter.
Перед передачей ввода новому owner брокер вызывает RevokeInputLease(Token); старый
callback тогда не восстанавливается поверх нового UI. Callback фиксируется при acquire,
его замена в настройках не меняет владельца уже выданного token.

World Stash остаётся состоянием устройства. Isolate использует per-Controller hidden
components, hover — отдельное owner-only представление static mesh; исходные global
visibility/overlay не изменяются. Пользовательские skeletal/material Content paths
подлежат отдельной приёмке пакета 5, без утверждения о проверке всех ассетов.


## UI списка и результатов операций

Outliner строится из device topology по PartId и device epoch. Поиск по названию
и фильтр «Все детали → Удерживаются → Снятые → Скрытые» меняют только отображение.
Полное имя доступно в подсказке; Stash-детали остаются доступны через список.
Стрелки выбирают строку, Enter фокусирует деталь, Shift+F10 открывает её действия.
Escape очищает поиск. Выбор строки сам по себе не запускает действие в мире.

`DIVE Player.OutlinerStyle` задаёт ширину, предельную высоту, размер шрифта и строки.
Размеры дополнительно ограничиваются viewport владельца. Если его высоты не хватает
даже для заголовка и инструментов, прокручивается вся панель, включая поиск и фильтр;
сама виртуализация строк сохраняется. `ChromeStyle` принимает
ModeSwitchHint, InteractHint, PhysicalHint и ExitHint от проекта: передавайте реальные
подписи действующих bindings. Плагин не угадывает клавиши и не создаёт IA/IMC.

Длинное контекстное меню прокручивается; причины disabled доступны отдельным текстом.
Live refresh сохраняет scroll и фокус той же доступной операции. Если она исчезла
или отключилась, фокус остаётся у меню. Клик повторно проверяет доступность в Executor.
`MonitorSession.OnOperationResult` передаёт typed результат menu/primary operation;
managed presenter показывает причину отказа текущему владельцу. Неуспешный BeginDrive
не возвращает действующий drive handle. Полная плашка значения ограничивается measured
bounds player viewport, включая DPI и выравнивание.

Локальные state changes обновляют затронутые PartId и их Holders closure. При полной
публикации topology/catalog или потере journal cursor выполняется полная перепроекция.
`GetOutlinerRevision` — legacy wrapper над PresentationRevision, отдельного счётчика нет.
