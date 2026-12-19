# Реализация DIVE и приведение к эталону

## Полная повторная проверка текущего кода — 18.12.2026

Source8b5a248 / исходный HEADc271943: выполнен новый полный прогон без resume и
без использования старых PASS. Девять optional сборок, четыре packaged запуска,
по83runtime/UI tests on/off/absent, по19UI tests DPI1.5/2 и2Editor tests прошли.
Обе KDP UE5.8/5.9: build,80runtime tests, audit9packages/0errors, Pawn PIE1 прошли;
cook карты KDP5.9 успешен. Fail/NotRun отсутствуют; MESS Hand warnings проектных
fixtures и предупреждения cook остаются в свежих логах, не скрываются.
Source зафиксирован manifest и сверен после полного прогона. Ручная UX/VR-приёмка
остаётся открытой. Предыдущие ограничения объёма проверки ниже — история срезов.
Evidence: F:/repositories/DIVE-validation/2026-12-18-full-current/final-summary.json,
compact-evidence.zip. Budget20GiB/compact1GiB, хранение до01.01.2027.


## Финальная гигиена перед публикацией — 18.12.2026

Source8b5a248: CachedStyle меню стал UPROPERTY(Transient), чтобы GC удерживал custom
RowFont даже до создания строк. MenuStyleFontLifetime проверяет удержание и освобождение.
Удалены неиспользуемые Runtime/Public Utils/DIVEPlayerQuery.h и Runtime/Private cpp;
три smoke-consumers используют GetSessionController уже выбранной сессии. Удалён
пустой include из MonitorSession. Поиск callers выполнен по Source всех плагинов KDP;
GRIP/ACTS/MESS не редактировались. Остальные legacy adapters имеют активных consumers.

Проверки последнего Source: обе KDP UE5.8/5.9 build, по80runtime/UI tests,
по9packages/0errors audit и реальный Pawn PIE1; cook KDP5.9 —0errors.
Project warnings — MESS Hand. Последний cook содержит34строки предупреждений:
28строк о14старых Marketplace PoseAsset (повторный вывод) и6строк AsyncIoDelete о
двух временных каталогах (также повторный вывод). KDP-Cooked после архивации удалён;
проверено отсутствие этих каталогов. Ошибок cook нет.
Полная optional/packaged/DPI matrix ниже относится к11e7dd9; заново на GC cleanup
не запускалась. Новое поведение проверено runtime-тестом и cook, не переносом старого PASS.
Архив прежнего этапа повторно проверен CRC/SHA256 всех1157files;16asset backups целы.

Новый output F:/repositories/DIVE-validation/2026-12-18-final-hygiene;
общий budget20GiB/compact1GiB, хранение до01.01.2027. Прежние backups не удаляются.
Source/Docs копии KDP5.9 синхронизируются с публикуемым Git-срезом.

## Реализация U1–U5 — автоматическая приёмка завершена

Проверка18.12.2026: production Source — fe0c681 (включает ownership fix11c724b),
окончательные tests —11e7dd9, runner —519fcb6. Это предыдущий срез до финальной
гигиены, описанной выше. На этом срезе обе копии Source совпадали с его
final-source-inputs.json; после8b5a248 этот manifest не описывает текущий Source.
Автоматизируемая часть U1–U5 выполнена;
ручная приёмка удобства на моделях владельца и физического VR открыта.

<a id="реализация-u1u5--в-работе"></a>

- Rotary/Threaded/Linear фиксируют модель жеста по исходному grab context; у ray-only
  headless без pick — по первому кадру без bHasViewSample. MakeActionContext с bOverrideView и
  MakeHostActionContext выставляют признак корректного view. У бокового вращения используется экранная
  касательная точки захвата. Полярная/линейная проекция при вырождении перебазируется
  без смены gain/sign. Ray переводится в parent frame с scale; неположительный scale
  всей цепочки отказывается, включая две компенсирующие друг друга зеркальности.
- FDIVEInteractionUpdate.bHasScreenSample различает measured ScreenDelta=0 и ray-only
  ввод. Неподвижная мышь не приводит control в движение из-за камеры/родителя;
  ray-only транспорт сохраняется. После потери screen sample курсор перебазируется.
- Runtime slot API, disabled Simulate/Delete classes, пустые Admin entry points,
  implicit-controller RequestSession aliases и int32 Outliner revision wrapper удалены.
  Monitor/headless используют один typed executor. SubmitWithReceipt даёт handle
  до hooks; queued strategy остаётся nullptr до Start.
- Player не реализует backend-интерфейс и не ищет произвольный implementor на Pawn.
  Monitor Physical Begin/End типизированы. Root сохраняет handle при отказе повторного Begin,
  удерживает активный provider до End независимо от изменения конфигурации и не затирает
  successor handle из End callback. Recursive Begin и Begin при shutdown отклоняются.
  IDIVEPawnPhysicalDrive остаётся SPI явно назначенного provider. Debug actions в RuntimeDev
  наследуют UDIVEDeviceAction напрямую. Активный dev KBM adapter обращается только к root.
- Единственный оставленный внешний compatibility surface — read-only
  UDIVESessionSubsystem.IsSessionActive для ACTSRuntimeDev/Utils/ACTSDiveLegacyDevQuery.cpp.
  Остальные WorldSubsystem методы удалены; Source ACTS/GRIP/MESS не менялся.
- Host camera context строится только по явному Host/Controller; headless view задаётся
  явно. Отдельный regression покрывает два local player на одном устройстве.
- Chrome: bounded owner viewport, режимы/Cancel/Exit, target/action/backend, hold/latch
  hint, host-fed PrimaryActionHint и direction cue. Menu start перебазирует курсор и
  возвращает ввод viewport. Feedback ограничен target/session generation и8секундами,
  очищается новым действием/сменой режима. Outliner имеет empty state/reset и live fonts.
- Menu keyboard: Up/Down/Tab/Home/End, пропуск disabled, Enter/Escape и точный возврат
  предыдущего фокуса без перехвата чужого UI/отозванного input lease. Потеря viewport
  focus своего пользователя/деактивация приложения отменяет незавершённый жест.

Serialized migration выполнена в обеих копиях их собственными UE: в каждой удалены
14legacy exports/8disabled Admin entries в7packages. В Pawn Canceled переведён с
Released на HandlePrimaryActionCanceled, Completed сохранён. Backup всех изменённых
пакетов проверен SHA256; повторная загрузка даёт0изменений/0errors. Нативные старые
stubs/мигратор удалены из production; engine-only Editor tool хранится в Tests/Migration.
Backups LegacyBackup/LegacyBackupUE58/InputBackupUE59/InputBackupUE58 сохраняются
до приёмки владельцем; восстановление — с совместимым Source DIVE, см. README инструмента.

| Финальный gate | Результат |
|---|---|
| UE5.9 Editor/Game Development/Shipping, GRIP on/off/absent | 9сборок PASS |
| Runtime/UI corpus on/off/absent | по82;0warnings/failed/notRun |
| Development/Shipping packaged smoke on/off | 4реальных запуска PASS |
| No-GRIP DLL imports off/absent | GRIPCore/GRIPRuntime imports отсутствуют |
| UI 1920×1080/DPI1.5 и3840×2160/DPI2 | по18;0warnings/failed/notRun |
| Standalone Editor SharedPipeline/PIEStartup | 2PASS;0warnings/failed/notRun |
| KDP UE5.8 / KDP5.9 build и runtime | обе сборки; по79tests,0failed/notRun |
| KDP UE5.8 / KDP5.9 Content Audit | по9packages/0errors; primary wiring корректна |
| KDP UE5.8 / KDP5.9 реальный Pawn Editor PIE | по1PASS |
| UE5.9 Map_KDP cook | PASS;0errors |

Geometry regression покрывает X/Y/Z, radius0.2/1/10, near/far/front/back,
scale1/(2,1,1),30/60/120/144Hz, обе стороны боковой плоскости и exact0.
Moving-parent/projection regression проверяет все3controls и4частоты. Menu/Chrome/
focus/routing проходят через реальные Slate events. В runtime/PIE KDP есть отдельный
warning MESS Hand unresolved на тестовом Pawn без MESS Hand. Cook выдаёт28warnings
старых Marketplace PoseAsset; ошибки отсутствуют. Это не приёмка MESS authoring.
SSGI выключен только в процессах автоматической проверки из-за UE multi-view AO;
Config этим не менялся. Пользовательские input/материалы/VR оцениваются вручную.

Перепроверка выявила и исправила два дополнительных дефекта: повторный root Begin
терял handle при Busy; UE5.8 UEditableTextBox::SetWidgetStyle удерживал &InStyle,
а Outliner передавал локальную копию. Active provider теперь удерживается root,
SearchWidgetStyle — UPROPERTY на Outliner. Оба regression проходят; engine Source
не изменялся. Сначала UE5.8 воспроизводимо падал на font shaping, затем полный
корпус и latent paint/click прошли. Сохранённые неуспешные diagnostics не являются PASS.
Широкий Editor filter захватил ProjectPIESession, которому нужен проектный DefaultPawn;
standalone gate явно выбирает SharedPipeline/PIEStartup, KDP проверяется отдельно.

Source GRIP/ACTS/MESS этим проходом не менялся. Read-only IsSessionActive World adapter
остаётся действующим query для ACTSRuntimeDev согласно ARCHITECTURE §5; state/input/
camera в нём нет. Активный dev KBM adapter соответствует контракту RuntimeDev и не
является мёртвым кодом. Устаревшие dispatch/aliases/stubs удалены.

Результаты: F:/repositories/DIVE-validation/2026-12-17-u1-u5/final-summary.json;
final-source-inputs.json, per-project build pins и timestamped receipts определяют
точный Source/dependency/binary snapshot. Инструменты находятся в Git, outputs — вне Git.
Общий budget20GiB, compact1GiB; хранение до31.12.2026, backups — до приёмки владельцем.
После CRC/SHA256 проверки compact archive временные hosts/packages/cook удаляются.
Подробный сценарий ручной приёмки — TESTING.md. Весь эталон до неё не закрыт.

## Аудит UX и legacy — 17.12.2026

Проверены исходники жестов, monitor input, pick/world widgets, menu/outliner/readout/
chrome и legacy entry points. Основа Source — `650b749`, docs HEAD `0948913`;
Quickstart содержит локальные правки. Source Core/Runtime/Bridge не менялся этим аудитом.
KDP5.9 сравнивается с основной копией отдельно; прежние UE5.9 PASS относятся к их
зафиксированному набору, не являются новой UX-приёмкой. Физический VR не проверялся.

**Вывод:** функциональная основа есть — поиск/фильтр/виртуализация, меню с отказами,
ограничения menu/outliner/readout по viewport, owner-local session и typed executor.
Называть UI эталонно предсказуемым нельзя: геометрия мышиного жеста и пользовательская
обратная связь имеют обязательные к исправлению пробелы. Прошлые tests проверяют
основные paths, но не доказывают качество боковых ракурсов/масштабов и полного
keyboard/input routing. Оценка визуального удобства на пользовательских устройствах
без новой ручной приёмки не выставлялась.

### Подтверждённые геометрические дефекты — приоритет P1

1. **Rotary/Threaded у боковой плоскости.** DIVEDriveMapping.cpp:149 и
   DIVEBuiltInActions.cpp:710 пересекают ray с плоскостью вращения, отвергая только
   |dot(ray,axis)|<1e-4. Почти касательное пересечение уже далеко за пределами
   устойчивого экранного управления; гистерезиса/проверки screen conditioning нет.
   Потеря hit каждый раз включает MapScreenDeltaToAxisAngle, затем сбрасывает seed.
   Fallback не знает PickHit/radius и потому не гарантирует согласованное направление
   поверхности под курсором. Частые reseed дополнительно теряют движение.
2. **Единый dead radius 1cm.** DIVEBuiltInActions.cpp:661 не учитывает экранный размер
   ручки или scale: у rim radius<1cm полярная модель вообще не применяется. Поэтому
   маленькая и большая ручки с тем же видом имеют разное управление.
3. **Linear при взгляде вдоль оси.** DIVEDriveMapping.cpp:45/225 и
   DIVEBuiltInActions.cpp:1178 имеют независимые жёсткие пороги проекции; fallback
   переключает едва видимую осевую компоненту на полную horizontal delta. Получается
   резкая смена gain, а не только защита от деления на ноль.
4. **Неравномерный parent scale.** InGestureFrame (:681) преобразует ViewLocation
   через InverseTransformPosition с масштабом, а PickRayDir через NoScale. Они
   перестают описывать один локальный ray. KinematicControlProfile.h такой scale
   не отвергает. Требуются единая система координат/единицы travel и явная проверка
   неподдерживаемых вырожденных/отрицательных scale, а не скрытый NoScale fallback.

**Численная проверка исходного C++ (не UE runtime).**
`python Tests/Diagnostics/drive_mapping_probe.py --output <run>` компилирует
неизменённый DIVEDriveMapping.cpp и извлечённый без изменений ResolvePolarDeltaDegrees
с минимальной portable math-обвязкой для identity camera. Это диагностика геометрии;
она не проверяет UE transforms/Slate/frame timing и не заменяет regression в Engine.
Для axisY/camera(-100,0.1,0), rim radius2cm, подъёма0.2cm polar даёт +5.7106° на
near radius и −5.7106° на far radius. Между соответствующими лучами около0.00004rad
(~0.04px при focal length1000px); переход за один sample даёт +174.2894°. Exact
edge-on ray отклоняется и включает отдельный fallback. Rim radius0.283cm полностью
в dead zone. Linear fallback для axis(1,0.010001,0) vs(1,0.009999,0) при deltaX10px
меняется с0.100005 до10cm. Для parent scale(2,1,1) production-style transformed ray
даёт plane hit x≈48 вместо ожидаемого−1. Это контрпримеры текущим формулам, не
утверждение о точном размере скачка в модели владельца.

### Подтверждённые пробелы UI/контракта ввода — P1/P2

- **Отказ primary/Physical может быть без объяснения.** SessionPickOps возвращает
  false ещё на TryResolvePrimaryAction; PhysicalDriveOps проверяет bool CanBegin/Begin,
  пишет generic warning в log. Player BeginPawnPhysicalDrive отбрасывает typed
  Result.Reason. Это обходит имеющийся OnOperationResult/Chrome feedback. Меню
  объясняет отказ лучше, чем обычное нажатие по той же детали. Особенно заметны
  busy/blocked/no-backend/invalid profile. Проверено по control flow, не новым UE-case.
- **Input cancel и release имеют один entry point.** QUICKSTART направляет и Completed,
  и Canceled в HandlePrimaryActionReleased, а RoutePrimaryActionReleased (:505)
  выполняет EndSessionGesture(true). Отмена action input при удалении IMC может
  зафиксировать частичный поворот/съём вместо rollback. Отзыв lease отдельно отменяет
  сессию; он не доказывает правильность Canceled без revoke. Нужен явный Cancel.
- **Chrome не ограничен player viewport.** DIVESessionChromeWidget строит AutoSize
  top-right panel, wrap=320, без bounds/scroll/live viewport адаптации. Длинные hints
  и feedback в узком split viewport могут выйти влево/вниз. Остальные три панели
  уже bounded; их PASS не покрывает весь chrome в малом viewport.
- **Окно режима не даёт прямых UI-команд.** Chrome HitTestInvisible, тексты hints
  могут быть пустыми. Нет кнопки режима/выхода/отмены, названия выбранной операции,
  визуального направления drag и различия hold vs menu-latched gesture. Это UX-пробел
  в native UI, не missing Enhanced Input assets: ключи остаются у проекта.
- **Фокус клавиатуры слабо проверен.** SuppressSessionInput (:945) учитывает menu и
  cursor-over-outliner, но не text focus; Exit вообще минует suppression. Search
  тест напрямую вызывает OnKeyDown корня, а не доставляет key через Slate с focus
  внутри EditableTextBox/ListView. Поэтому Backspace/Tab/Enter/Escape и input conflicts
  требуют настоящих routing cases; наблюдаемый двойной ввод здесь не объявлен фактом.
- **Проверена и снята гипотеза о stale label при обычном ReservePart.** Хотя Outliner
  не читает claims revision напрямую, Executor.Publish(ReservationStarted/Ended)
  обновляет device presentation revision с full scope. Обычные reservations поэтому
  доходят до RefreshRows. Объявлять их подтверждённым дефектом нельзя; прямые native
  arbiter calls требуют отдельного контракта и в production consumers здесь не найдены.
- **Live style и empty-state.** Outliner.SetStyle (:595) обновляет rows, но не font
  SearchBox и FilterLabel, созданные до назначения style; row font и инструменты
  могут различаться. Нулевой результат фильтра даёт пустой list без «ничего не найдено»
  и действия сброса. Это доработка авторинга/ориентации, не поломка state.

### Legacy: что действительно удалять и от чего это зависит

В source-поиске найдены следующие группы. UPROPERTY/UCLASS/UFUNCTION нельзя объявить
неиспользуемыми только по отсутствию C++ callers: нужны package/reference inventory,
Blueprint compile и cook после миграции. Binary assets текстом не редактируются.

- bAutoCreatePhysicalDriveProvider — поле без runtime reader, deprecated; удалить
  после проверки/пересохранения затронутых serialized defaults.
- UDIVESimulatePhysicsAction/UDIVEDeleteMeshAction — неисполняемые runtime compatibility
  classes; AddAdminDefaultBindings (старый Admin API), ToggleMeshPhysicsForTarget/
  DeleteMeshForTarget — совместимые заглушки. Убрать из новых authoring menus сразу,
  заменить старые asset references на явные RuntimeDev actions где это диагностика,
  затем удалить classes/functions и проверки, утверждающие существование заглушек.
- UDIVESessionSubsystem — действующий World adapter, используемый ACTSRuntimeDev
  ACTSDiveLegacyDevQuery.cpp:26. IsSessionActive отвечает «есть любая session», getters
  требуют единственного LocalPlayer: это неодинаковый query scope. Целевой запрос
  должен принимать Controller. Изменение ACTS принадлежит владельцу ACTS; наша
  реализация удаляет adapter только после его миграции/проверки сборки.
- RequestSession/WithParams/TryRequestSessionFromActionId — путь без явного Controller,
  старый bool TryBeginSession и GetOutlinerRevision — compatibility API. Перевести
  consumers на явный RequestInspection/PresentationRevision, затем удалить aliases.
- FDIVEContinuousActionSlot, Executor.Begin/Update/End и DIVEActionExecution helpers
  не мёртвые: Monitor и Inspectable ещё исполняют через них операции и подписываются
  на старые device value delegates. Перевести Monitor на Host+ExecutionHandle и
  OnActionEvent; оставить один dispatch, затем удалить slot/helper forwarding.
- IDIVEPawnPhysicalDrive + Resolve → Player bool wrappers → typed Provider → backend
  interface — работающая двойная цепочка. Она теряет причины отказов и усложняет End.
  Выбранная цель — Monitor общается с typed provider/result; backend protected hooks
  реализует Bridge. Старые interface entry points удаляются после миграции consumers.
- UDIVELegacyKbmInputComponent и DIVEGripLegacyDevQuery — активные dev tools, а не
  мусор только из-за имени. Если цель — полный отказ от Legacy Input, сначала заменить
  тестовые сценарии/host wiring на Enhanced Input; затем удалить dev adapter и query.
  Production dependencies на GRIP/MESS/ACTS при этом не добавляются.
- Blueprint DIVE Action Event/Value Event — полезный authoring fan-out, а не мёртвый
  код по названию/возрасту. Их не удалять вместе с внутренним legacy slot; критерий
  чистоты — один executor/dispatch, а не отсутствие удобных device events.

### План исправлений и критерии выхода

**U1 — геометрия жеста (P1, первый обязательный блок).** Сохранить конкретную точку
захвата/плечо и использовать её projected screen tangent для бокового вида, выбирать
устойчивый режим при начале и ребазировать при изменении conditioning с гистерезисом.
Нельзя лечить проблему только увеличением epsilon или знаком оси. В стабильном
face-on виде сохранить polar rim drag; у маленьких ручек dead zone задавать в pixels
с учётом projected size, без фиксированного1cm. Для нулевого screen tangent явно
показывать выбранный запасной drag direction и фиксировать его на жест, не угадывать
знак каждый кадр. Ограничить gain и исключить скачок при переключении/reseed.
Linear получает согласованный mapping с тем же правилом устойчивости. Точки/rays/ось
перевести согласованно в frame; положительные nonuniform scales проверять тестами,
вырожденный/отрицательный scale явно отклонять в shared validation до Begin.
Приёмка: X/Y/Z, near/far silhouette, ±малые углы вокруг edge-on, вид спереди/сзади,
R0.2/1/10cm, scale(2,1,1), rotated/moving parent/socket, DPI1/1.5/2, минимум30/60/144Hz.
Проверять знак движения *проекции захваченной точки* против drag, continuity и
отсутствие усиливаемой субпиксельной дрожи. Exact degeneracy не объявлять определимой
геометрией; запасное направление должно быть видно и стабильно.

**U2 — единый typed lifecycle и legacy cleanup (P1).** Поднять причины Prepare/Submit/
BeginDrive/EndDrive до единого owner-local feedback. Развести Commit и Cancel в root
API и Blueprint wiring; Canceled/focus-loss/IMC removal/target destruction не commit.
Перевести внутренний Monitor на typed action/drive handles и event router; удалить
старые slots и bool forwarding после перевода callers. До удаления reflected aliases
снять inventory C++/BP/catalog/placed instances, мигрировать UE средствами, compile/cook
затронутый Content. Внешний ACTS caller — явная зависимость владельца; не править его
исподтишка в DIVE. Критерий: один рабочий dispatch, отсутствие legacy callers в source
и audited packages, отказ показывается обычным primary и Physical, потеря input
откатывает только незавершённый control gesture и не снимает чужой GRIP lease.

**U3 — понятный пользовательский UI (P2).** Bounded chrome по owner viewport/DPI,
кнопки Interact/Physical и Exit/Cancel через тот же semantic root API. Видимые
selected target/action, hold/latch hint и direction cue; backend-unavailable состояние
с объяснением. Единый источник host-fed key labels. В outliner — актуальные fonts/style и видимый empty-filter state со сбросом.
Сохранить проверку availability при начале/конце reservations. Обновить
правила срока/сброса feedback на смену target/operation, чтобы старый отказ не выглядел
как результат нового клика. Приёмка: реальные click/hover/press/release в маленьком
split viewport, длинные RU/EN тексты, DPI1/1.5/2; все controls остаются достижимы.

**U4 — keyboard/pointer routing (P2).** Единая policy text focus/menu/list/world;
каждый key/click обрабатывается одним владельцем. Настоящие Slate tests с фокусом
в Search/List/Menu: стрелки/Enter/Shift+F10/Escape/Tab/Backspace, keyboard после dismiss,
scroll у границы viewport, drag через панель/край окна и возврат фокуса после Alt-Tab.
Проверить captured widget sliders/scroll и occluders/движущиеся панели. Canceled
и window focus loss отправлять в U2 Cancel. Критерий: ввод текста не меняет world,
keyboard list selection соответствует visual selection, menu работает без мыши,
нет stuck capture и двойного press. Не выдавать прямой вызов OnKeyDown за этот gate.

**U5 — итоговая проверка и приёмка.** После изменений повторить targeted geometry/
lifecycle/routing tests, затем optional GRIP on/off/absent Editor/Game Development/
Shipping и packaged smoke, UI DPI/resize и actual project Pawn PIE/audit/cook UE5.9.
Рабочая копия/зависимости закрепляются inputs; отдельная ручная приёмка владельца на
его ручках/тумблерах и физическом VR остаётся обязательной. Устаревшие runtime aliases/slots/stubs удаляются после миграции consumers.
Действующий RuntimeDev KBM adapter сохраняется как dev-инструмент по архитектурному
контракту §5; его legacy input не переходит в Runtime/Bridge. Read-only World query
нельзя удалить до миграции ACTS consumer его владельцем; выход из зависимости —
явный Controller query и сборка ACTS без DIVESessionSubsystem, не изменение GRIP.
Это план работ по поручению, а не утверждение, что исправления уже выполнены.

Диагностические результаты — F:/repositories/DIVE-validation/2026-12-17-ux-audit;
raw observations/source hashes и границы — mapping-observations.json. Общий generated
бюджет20GiB, compact evidence1GiB/14 дней до31.12.2026. Исходники диагностического
инструмента — Tests/Diagnostics/drive_mapping_probe.py; UE-бинарники этим аудитом
не пересобирались, продакшен-код/GRIP/MESS/ACTS/пользовательские assets не менялись.

## Проверка UE 5.9 — 12.12.2026

Проверена UE 5.9.0 CL61469031 / Win64, код `650b749` поверх DIVE `2d5fa07`;
исправления этого среза касаются discovery/Editor tests/acceptance host, production
Core/Runtime/Bridge не изменялись. Точные inputs — final-source-inputs.json нового run.

Подтверждена ошибка UnrealVersionSelector в копии KDP 5.9: UBT включает targets
из Tests/Acceptance/Host в rules потребляющего проекта. Такое сканирование Tests
есть и в UE 5.8; это дефект изоляции шаблона, а не доказательство несовместимости
runtime с 5.9. Добавлен Tests/Acceptance/.ubtignore, не попадающий внутрь создаваемого
standalone Host. В изолированной копии отрицательный discovery case без marker
даёт CS0101/CS0111, положительный с marker генерирует project files успешно.

Реальная Editor build дополнительно выявила strict first-include у acceptance fixture
и LNK2019 параметризованного FStartPIEForAutomationCommand: installed UE5.9 не
экспортирует этот helper. Тест использует public RequestPlaySession с ограниченным
ожиданием HasBegunPlay и scoped strong settings вместо бесконечного AddToRoot.
Live-resize fixture использует GetGameViewport вместо deprecated ViewportFrame.
Отдельная регрессия проверяет фактический старт/завершение PIE.

**Результат после исправлений:** все DIVE-модули и public consumer собраны с GRIP on;
73 runtime/UI tests; по 10 UI tests на 1920×1080/DPI1.5 и 3840×2160/DPI2; два Editor
теста SharedPipeline/PIEStartup. Failed/NotRun отсутствуют; один ожидаемый provider
ambiguity warning в runtime, ноль warnings в UI/Editor reports. Восемь filesystem
регрессий runner прошли. Editor PIE проверялась с process-only r.SSGI.Quality=0;
проверка рендеринга с SSGI этим не подменяется.

Исправленные четыре файла DIVE перенесены в Plugins/DeviceInteractiveViewExplorer
копии F:/Unreal Engine/Projects/KDP 5.9. Её Source совпадает с tested host; Source
GRIP/SharedPluginUtils также совпадает с зависимостями проверенной копии. Повторная
генерация KDP5.9 уже не сообщает DIVE conflict, но останавливается на
GRIPPhysicsHostTarget в KDP.vcxproj. Чужие GRIP/MESS/VFG не редактировались.
Общая миграция/запуск KDP5.9 не приняты. Game Development/Shipping, packaged,
полная optional matrix, project-specific PIE и физический VR на 5.9 этим проходом
не проверялись. Прежние полные результаты UE5.8 не являются PASS для этих gates UE5.9.

Outputs — F:/repositories/DIVE-validation/2026-12-12-ue59: финальная сводка,
receipts/inputs/reports, discovery logs и проверенный compact archive. Общий generated
бюджет 20 GiB, compact evidence 1 GiB; срок нового run — 14 дней до 26.12.2026.
Tools/source сохранены локальным commit `650b749`; push этого прохода не выполнялся.
Compact archive — 1 132 812 bytes, 360 проверенных файлов, SHA-256
`914e40c68297b9e6442c1906a7b3ec1e473e84751b69adf0e691ba7ab66f934d`.
После CRC/SHA-256 проверки собственный Host очищен; копии KDP и пользовательские
assets в эту очистку не входят.

## Реализация продолжения блока 5 — 09.12.2026

Гигиена 09–10.12.2026 завершена. Проверенный production Source — `caf6bfd`,
инструменты — `a0aa240` (включая `87eb083`). 5Д — ручная приёмка владельцем — открыта.

Удалены дублирующий GC-массив Outliner entries, лишнее поле PanelScroll и недостижимый
расчёт высоты меню. Сборка hint-текста Chrome унифицирована, ссылка menu button → Action
явно включена в GC. Исправлен teardown/restart сессии из Install availability callback:
строка удерживает owner/себя до возврата, использует snapshot и проверяет generation,
revision/epoch и index; обход realized rows не зависит от изменяемого массива ListView.
После callback старый SelectRow не фокусирует новую сессию. Регрессия выполняет настоящий
Stash через typed executor, затем закрывает/перезапускает сессию из condition.

Runner зеркалит source-copy без мёртвых файлов, генерирует public consumer всех headers
Core/Runtime/Bridge и требует совпадения successful-build/package certificates с inputs
и binaries/products. Cook caches и generated FileOpenOrder исключены из authored inputs,
Build assets сохраняются. KDP build пересчитывает граф UBT, включая новые .cpp зависимостей.
Prepare не затирает evidence очищенного run; compact не перезаписывает архив, проверяет
общий compact-бюджет; при исключении runner завершает только собственное дерево процесса.
Семь filesystem-регрессий инструментов прошли.

**Проверено UE 5.8.1 / Win64:** девять конфигураций Editor/Game Development/Shipping
с GRIP on/off/absent, по 73 Editor tests и четыре настоящих packaged smoke on/off.
По 10 UI tests при DPI1.5/2, включая live resize и реальный hit-test последнего пункта.
KDP: свежая Editor build, 70 runtime tests, отдельная Editor PIE, audit восьми пакетов
без compile errors/warnings и Map_KDP cook (4119 файлов, 5.34 GiB). В обязательных
финальных reports нет Failed/NotRun/skipped. Намеренный provider ambiguity warning
и отдельный MESS Hand unresolved в KDP сохранены; чужой wiring не исправлялся.
KDP UI/PIE работают с test-process `r.SSGI.Quality=0` из-за UE multi-view AO assert;
project Config не менялся. Изолированный host и KDP имеют отдельные pinned dependency
snapshots; рабочие Source GRIP/MESS/ACTS этим проходом не редактировались.

Повторный CPU workload на 1000 parts: p50/p95 полного outliner rebuild 0.4199/0.4264 ms,
выбора 0.0025/0.0037 ms, local update 0.0146/0.0168 ms. У двух local scopes после warm-up
0 model rebuilds и 0 новых entry items. Full rebind 36.92/37.62 ms. До/после замера
не наблюдались фоновые UE/dotnet/cl процессы; это scoped GT CPU без paint/GPU/FPS.

Evidence: `F:/repositories/DIVE-validation/2026-12-09-hygiene/final-summary.json`,
source/operation manifests, reports и проверенный compact-evidence.zip: 3 345 141 bytes,
516 файлов, SHA-256 `f55b7fb259c407c45ea65144ae87a7ebffd395e3649ba28bce909d1e7b36733f`.
Диагностические неуспешные отчёты сохранены отдельно от принятого финального набора.
После проверки CRC/SHA-256 и сохранения tools в Git собственные Host/packages/KDP-Cooked
удалены. Все retained runs — 44 031 725 bytes, compact-бюджет 1 GiB; новый run хранится
до 24.12.2026 (14 дней), прежние — по их срокам. Generated-бюджет этапа 20 GiB.
Следующий шаг — ручная приёмка удобства на пользовательских моделях и физического VR.

### Предыдущий проверенный срез до гигиены — 09.12.2026

**5А–5Г выполнены на зафиксированных inputs; 5Д — ручная приёмка владельцем — открыта.**
Проверенный код — `b40340a` поверх основного прохода `08b6741`. Source/Config/Content
DIVE совпадают с финальным manifest. Рабочие Source GRIP/MESS/ACTS этим проходом
не редактировались; их более поздние изменения автоматически не аттестуются.

Реализованы единый bounded presentation journal, стабильные PartId строк и адресное
обновление с full fallback, live refresh меню с сохранением scroll/focus, поиск,
фильтр, keyboard navigation, исправления подписей, видимые причины отказа и host-fed
подсказки. Полные menu/readout/outliner bounds учитывают owner viewport и DPI.
В очень низком viewport прокручивается вся панель outliner вместе с инструментами;
виртуализация строк сохранена. Bridge хранит полный opaque GRIP lease в CPP state;
неуспешный BeginDrive не возвращает заполненный handle.

**Свежая проверка UE 5.8.1 / Win64 / Ryzen 7 9800X3D:**

- GRIP on/off/absent: девять Editor Development/Game Development/Game Shipping builds,
  public consumer и no-GRIP DLL imports; по 72 Editor tests в каждом варианте.
- Четыре packaged Development/Shipping on/off запуска: persisted cooked BP hooks,
  typed/legacy counters, monitor, два demount/install цикла; on дополнительно real
  grab, handoff, Denied, cancel, preemption, внешний Release, lost simulation,
  Rig/Hand removal и защита чужого token/claim. Off — явный MissingBackend без handle.
- UI: по девять tests при 1920×1080/DPI1.5 и 3840×2160/DPI2; actual Slate hit-test
  доставляет ровно один click последнему из 40 пунктов. Live resize 640×360 и обратно,
  длинные строки, whole readout и весь outliner остаются внутри split viewport,
  в том числе при DPI2 и высоте owner 90 логических единиц.
- KDP: Editor build, 69 runtime tests, отдельная настоящая Editor PIE с проектным
  Pawn/input-stack и проверкой дублирования provider; read-only audit восьми пакетов
  без ошибок/compile warnings; Map_KDP cook — 4119 файлов, 5.34 GiB.
- В обязательных финальных reports нет Failed/NotRun/skipped. Один warning в каждом
  isolated corpus — намеренная проверка неоднозначного provider. В KDP дополнительно
  зарегистрирован MESS GRIP Bridge `Hand unresolved` на проектном Pawn; MESS wiring
  этим проходом не исправлялось и не сертифицируется.

**Границы проверки.** KDP UI/input/PIE запускались с `r.SSGI.Quality=0` только в
тестовом процессе: UE5.8 SSGI AO вызывает assert при нескольких views. Config проекта
не менялся; рендеринг split-screen с SSGI и физический VR не приняты. KDP source
архивируется до сборки и проверяется на неизменность после UBT; runtime принимается
по неизменным DLL, DIVE Source и project inputs. Последующие незасобранные правки
зависимостей не подменяют проверенный snapshot.

CPU workload: 10/100/1000 parts, 10 warm-up и 60 samples, без фоновых UE-сборок/cook.
На 1000 parts p50/p95 полного outliner rebuild — 0.4112/0.4155 ms (baseline p50
0.4976 ms); выбора — 0.0023/0.0023 ms, локального update — 0.0145/0.0146 ms.
В обоих локальных scopes — 0 full model builds и 0 новых entry items после warm-up.
Полный rebind остаётся 36.14/36.39 ms. Это scoped GT CPU; paint/GPU/FPS не измерялись.

**Воспроизведение и сохранение.** Tools/templates/generator — в Git `Tests/Acceptance/`
([инструкция](../Tests/Acceptance/README.md)); baseline HEAD57 ожидаемо выявил дефекты
в двух независимых UI cases и прошёл тот же общий CPU workload. Старые Saved evidence
не восстановлены. Новые результаты — `F:/repositories/DIVE-validation/2026-12-08-current`:
`final-summary.json`, `final-source-inputs.json`, per-operation inputs/receipts/reports,
`workload.json`, source snapshots и `compact-evidence.zip` с проверенным index/CRC/SHA-256.
Архив текущего этапа — 6 829 553 bytes, 892 проверенных файла; его SHA-256 —
`a326bc6050c4bf7e0a01360521d1ff55612fd96038347e8fab08a5145a73b5fa`.
Baseline архив также перепроверен. После сохранения инструментов в Git собственные
Host, Package-Development/Shipping и KDP-Cooked очищены; рабочие KDP DLL/Content сохранены.
Все оставшиеся outputs вместе — около 30.3 MiB при бюджете компактных evidence 1 GiB;
срок хранения 14 дней, до 23.12.2026. Активный бюджет прогона составлял 20 GiB.

Следующий шаг — 5Д: приёмка удобства на пользовательских моделях и физического VR host.
Полное соответствие эталону до неё не объявляется.

## Доступность доказательств — 08.12.2026

Владелец очистил `F:/Unreal Engine/Projects/KDP/Saved`; прежние DIVE source/evidence
архивы, manifests, отчёты, acceptance hosts и резервные копии по путям `Saved` ниже
утрачены. Упоминания «сохранён», «находится» и PASS в датированных разделах описывают
состояние на дату этапа, а не наличие файлов сейчас. Сводки результатов сохранены
как исторические сведения; повторно сверить их исходные отчёты и хеши невозможно.

Реализация, plugin tests и UI asset сохранены в репозитории DIVE, commit
`57b95e36af126655a8442cfe073ca9661d46638d`, ветка `feature/inspectable-action-instances`.
Saved-only acceptance harness и мигратор этим коммитом не сохранены. Для нового
полного прогона требуется восстановить harness из контрактов/исходников и сохранить
его в Git; runtime/editor тесты плагина остаются доступными. Проектные изменения
KDP вне репозитория DIVE этим коммитом не застрахованы. Новые UE-прогоны 08.12 не
проводились; ручная приёмка UI и физического VR остаётся открытой. Прогоны ноября
не подтверждают совместимость с последующими изменениями GRIP автоматически.

Реализация начата 20.11.2026. Bridge перенесён в рабочий DIVE; rest приводов и записи
установки перенесены в UDIVEDeviceRuntimeState. Изменения проверяются сборкой и Automation.
Исходный упаковочный прототип отдельно описан в [build proof](Audits/Audit_Packaging_Recheck_2026-11-20.md).
Исторические итоги ноября описывают реализацию [целевого контракта 1.1](ARCHITECTURE.md).
Повторная сверка 08.12 выявила незакрытые технические пункты UI и invalidation;
полное соответствие эталону сейчас не подтверждено. Действующее продолжение работ —
[в блоке 5](#продолжение-блока-5--план-от-08122026).

## Статическая перепроверка UI — 08.12.2026

Повторно сопоставлены ARCHITECTURE §§11–12/15, стандартные UI views, Presenter,
Session → Executor, state/topology invalidation, существующие runtime/PIE/workload
тесты и проектные input tests. Source/Config/Content/descriptor DIVE совпадают с
commit `57b95e36af126655a8442cfe073ca9661d46638d`; локальные правки — документация.
Текущий GRIP: HEAD `1d655f8cdb91c53a66345b9060443e7d1b612964` и локальные изменения.
Имена используемых Bridge методов найдены в его headers; соответствие сигнатур,
компиляция и поведение нового backend этим поиском не подтверждены. UE/сборки/
визуальная приёмка 08.12 не запускались. Scope — перепроверка прежних суждений
о UI и готовности, не новая сертификация всех алгоритмов DIVE.

**Подтверждено по исходникам; исправления открыты:**

- В `DIVERuntime/Private/UI/DIVEOutlinerWidget.cpp:202–214,398–403` пять исходных
  подписей/tooltip содержат обратимое cp1251↔UTF-8 mojibake. Проверены Unicode
  codepoints; искажение находится в Source. Скан строк Source этим способом
  обнаружил пять случаев в этом файле; это не полная проверка локализации.
- `DIVEContextMenuWidget.cpp:135,256–293,391–467`: меню — VerticalBox без scroll
  и предельной высоты. Clamp двигает панель, но не уменьшает её. Пример из defaults:
  40 строк занимают 1050 Slate units ещё до headers, что больше viewport высотой
  720 при DPI scale 1. Факт отсутствия защиты установлен; это не запись UE-repro.
- `DIVEInspectableComponent.cpp:1280–1377` передаёт Reason, но AddActionRow его не
  отображает. `DIVEMonitorSession.cpp:539–565` закрывает меню перед исполнением;
  `DIVEPlayerComponent.cpp:1066–1072` игнорирует возвращённый bool. Штатного feedback
  причины отказа по этому UI-пути нет. Executor повторно готовит/проверяет операцию;
  из этого нельзя делать вывод, что disabled/stale действие обходит проверки.
- `DIVEValueReadoutWidget.cpp:153–167`: clamp учитывает только точку привязки,
  а не desired size плашки с alignment (0,1). При anchor X=1272 и ширине 200
  правый край будет 1472 в viewport шириной 1280. Визуальный repro ещё требуется.
- `DIVEOutlinerWidget.cpp:340–365` проверяет отдельный int32 OutlinerRevision.
  PublishTopology/Rebind/SetActionCatalog публикуют runtime PresentationRevision,
  но не этот counter; NotifyExternalChange только помечает topology dirty и
  инвалидирует definitions. Открытая сессия при успешном rebind остаётся той же,
  поэтому early-return может сохранить старые строки. Это дефект связности
  invalidation по code path; end-to-end regression ещё не выполнен.
- `DIVEOutlinerWidget.cpp:420–462,503`: изменение revision или выбора приводит
  к обходу всех model items, SetListItems и RegenerateAllEntries. Виртуализация
  ограничивает созданные widgets, но не делает model update адресным. В Source
  нет потока affected IDs для outliner; это незакрытое требование ARCHITECTURE §12.

**Прежние оценки, которые уточнены:**

- Список прокручивается и виртуализирован; только меню не имеет overflow-защиты.
  Большой список не означает создание widget на каждую деталь. Его rebuild cost
  и стабильность scroll/selection нужно измерять на новой сборке.
- Фиксированная ширина 248 Slate units, ellipsis, отсутствие поиска/фильтра и
  краткий mode HUD установлены. Это ограничения UX, а не автоматическое нарушение
  каждого пункта 1.1. Default шрифты 11–14 не доказывают плохую читаемость без DPI/
  distance проверки; субъективная оценка удобства не заменяется осмотром кода.
- Меню focusable, Escape обрабатывается, кнопки наследуют стандартную UE navigation.
  Нельзя утверждать полное отсутствие клавиатуры. В outliner selection mode None,
  строки не focusable, свои mouse handlers не связаны с activation из keyboard.
  Полноценный путь keyboard select/focus/menu требует отдельной проверки.
- ModeSwitchHint задаёт host; плагин не должен угадывать реальные IA/IMC keys.
  Требование понятных подсказок следует реализовать через данные host, без
  переноса input bindings в DIVERuntime или game C++.
- Данные UI, local-player lifecycle и мировой WidgetInteraction имеют реализацию
  и тесты, включая две реальные UMG-кнопки и callback teardown. Эти тесты не являются
  свежей проверкой геометрии/DPI/длинных меню. Старые PASS после удаления evidence
  не доказывают текущую визуальную пригодность или совместимость с новым GRIP.

Итог: фраза «реализация эталона завершена, осталась только ручная приёмка» снята.
Архитектурная основа реализована, но есть технические исправления и незакрытый
пункт адресной invalidation. Переписывание executor/GRIP и перенос Bridge обратно
в отдельный plugin из этих находок не следуют. Один план продолжения — в блоке 5.

## Проверенная основа

Текущий Source прошёл дополнительную гигиену по поручению владельца от 23.11.2026;
исторический результат — раздел ниже. Выпускной manifest блока 5 утрачен вместе
с Saved; прежние прогоны не подтверждают последующие правки автоматически.

Source snapshot/HEAD+dirty и конкретные сценарии —
[аудит 20.11.2026](Audits/Audit_DIVE_DIVEGRIPBridge_2026-11-20.md).
При подготовке эталона Source не менялся. Последующая реализация описана ниже;
исходники GRIP этим этапом не изменялись.
Текущий срез включает [чистку callbacks от 23.11.2026](#чистка-callbacks-и-внутреннего-состояния--23112026).
Текущий способ подключения — [QUICKSTART](QUICKSTART.md), текущие тесты — [TESTING](TESTING.md).
Полные прежние описания сохранены в
[архиве перед целевым контрактом](Archive/Before_Target_2026-11-20/ARCHITECTURE.md).

## Гигиена после блока 5 — 23.11.2026

Область — DIVE и внутренний Bridge. Срез до правок сохранён в
`Saved/DIVE-Hygiene-2026-11-23-01a1f4c8/before-hygiene.zip`.
В 18 Source files удалены неиспользуемые helper authoring bindings и global viewport,
пустой механизм Admin seed и его ненужные Modify/PostEdit уведомления, 13 forwarding
методов Player → presenter. В compiled component оставлена одна запись `Rest` для
parent/socket/physics profile; зеркальные поля и неиспользуемый compiled Sources array
удалены. В Bridge убраны дублирующий drive-tick flag, write-only visibility flag и
лишняя копия authored visibility values; фактический visibility lease сохранён.
Внутренние SharedPluginUtils/DIVEUncooked dependencies перенесены в private.
Удалён невызванный native static Admin gate. Исправлены два compiler warning
зависимых template-вызовов и устаревшие подписи. Итог Source diff: +88/−248 строк.

Serialized compatibility members сохранены, старые Delete/Simulate классы явно
помечены Disabled в Editor, старые Blueprint-команды — deprecated. Пустые native access labels убраны. Сериализованные имена
UFUNCTION/UPROPERTY не удалялись. Старые generated `Binaries/Intermediate` отдельного
retired Bridge перенесены в `RetiredBridgeGenerated` той же Saved-папки; его Git и
документальные указатели сохранены. Рабочие GRIP/MESS/ACTS Source и Content KDP не менялись.

Проверки именно этого Source: KDPEditor и KDP Game Development собраны; девять
optional Editor Development/Game Development/Game Shipping сборок on/off/absent
прошли, включая public consumer. Общие host-наборы — по 61 тесту, KDP — 63,
Editor/PIE — 2; 0 Fail/NotRun. Expected ambiguity и MESS spawn warnings сохранены
в отчётах. Повторный content audit — 8 пакетов, 0 ошибок.
Четыре cook/package + запуска Development/Shipping on/off прошли с реальными
Blueprint hooks, typed/legacy event counters, controls, Install и grab/MissingBackend.
Cook реальной Map_KDP завершён с 0 ошибок и 14 прежними Quinn PoseAsset warnings.
Core/Runtime imports и Game link responses проверены заново. Сравнение всех 2148
пакетов Content KDP с исходным срезом не выявило изменений. Ни один из этих PASS
не перенесён из предыдущего отчёта без соответствующего повторного запуска.

Manifest — `Saved/DIVE-Hygiene-2026-11-23-01a1f4c8/hygiene-verification.json`;
Source/Config/Docs/служебный UI asset — `hygiene-source.zip`, проверочный host —
`acceptance-host-source.zip`. Ограничение descriptor GRIP в установленном no-dev
Development остаётся тем же, что описано в блоке 5: policy только в тестовой копии,
никакого изменения рабочего GRIP. Ручная приёмка владельца не заменяется гигиеной.

## Выпускной блок 5 — автоматическая приёмка 23.11.2026

После чистки начат блок 5 по прямому поручению владельца; пользователь проведёт
последующую ручную приёмку. Старые cleanup/runtime отчёты относятся к своим Source,
не подтверждают текущие изменения блока 5. Рабочие результаты и резервные копии —
Saved/DIVE-Stage5-2026-11-23-01a1f4c8/.

Подготовлены общий FDIVEAuthoringAnalysis (compiler snapshot + shared control profile,
DataValidation/Scan/Preview; live availability через Prepare), окно DIVE Preview Device,
inert legacy runtime shells Simulate/Delete и явные dev implementations/defaults в
RuntimeDev. Фактические project consumers найдены через Asset Registry и K2 graphs.
Четыре BP успешно прошли UE compile/save/reload; созданы проектные Enhanced Input
assets и Controller-owned input broker, назначен явный Rig/provider. Семь неподдерживаемых
control profiles мигрированы точечно. Никакие бинарные пакеты текстом не редактировались.
Исходники GRIP/MESS/ACTS не менялись. Project-specific мигратор вынесен из поставляемого
Source в Saved/ProjectMigrationSource и project-migration-source.zip. Постоянный
DIVEContentAudit commandlet только читает и проверяет контент; `-Migrate` отклоняет.

Итоговый manifest — `Saved/DIVE-Stage5-2026-11-23-01a1f4c8/stage5-verification.json`;
исходники, документация и изменённые project assets — `stage5-source.zip`.
Manifest связывает SHA исходников, настроек targets, assets, команд, binaries и reports.
Проверки выпускного среза:
FormattedKDPReport — 63 теста, 0 Fail/NotRun: общий runtime-набор, реальный BP Pawn,
Enhanced Input/session/lease/possession, Physical grab/release/install и workload.
Два теста SuccessWithWarnings: ожидаемая проверка неоднозначности и существующий
MESS Hand-unresolved при раннем spawn Pawn. FullInputStackReport отдельно подтверждает
тот же проектный сценарий с полным input stack PlayerController, включая Legacy-компоненты.
Настоящий KDP Game Development собран с bBuildDeveloperTools=false;
для установленного UE 5.8 добавлена требуемая AVIWriter DirectShow link dependency.

Content-audit-resume.json: 8 пакетов, включая четыре Blueprint и четыре внешних
экземпляра карты, 0 ошибок. AuthoringReport: отдельный Editor-тест общего pipeline
успешен. Preview не публикует topology и не регистрирует устройство. Проверка профиля
учитывает зарегистрированное demounted-состояние детали при live Preview.

Outliner переведён на штатный виртуализированный UListView. Один служебный Widget
Blueprint наследует нативную строку; 1001 строка модели создаёт 18 видимых виджетов.
Проверены owner/index повторно используемых строк и прокрутка до последней строки.
BenchmarkBeforeReport/BenchmarkAfterReport: по одному успешному workload, 10 warmup
и 60 samples на 10/100/1000 primitives. p95 widget rebuild: 0,604/5,600/76,762 мс до
и 0,098/0,187/0,495 мс после. Это scoped CPU с реализацией строк и prepass, без paint,
GPU и общей длительности кадра. Полный invalidation/rebind при 1000 primitives остаётся
35,61 мс; это отдельная явно измеренная операция, не idle tick. Первые замеры,
не включавшие отложенную реализацию строк, доказательством ускорения не являются.
Raw JSON и рецепт baseline находятся в рабочей папке этапа.

EditorPIEReport прошёл оба теста: общий pipeline и настоящая PIE-сессия с проектным
Pawn. Проверка обнаружила ссылку managed presenter на CDO после PIE-дублирования;
поле Presenter исправлено на Instanced. Теперь проверяются фактический Outer=Player,
создание outliner и acquire/release lease. Матрица повторена после исправления;
прежние native-fixture проверки ошибку дублирования не исключали.

DIVERuntimeDev дополнительно ограничен TargetAllowList=Editor. В установленном
UE Development Engine WITH_UNREAL_DEVELOPER_TOOLS включён независимо от no-dev Game
target; без ограничения packaged exe пытался загрузить исключённый модуль.
Та же проблема подтверждена для исходного GRIPRuntimeDev descriptor. Рабочий GRIP
не менялся: policy применяется только к копии изолированного acceptance host,
доказательства — release-host-descriptor-policy.json и сохранённый лог отказа.

Девять чистых Win64 пересборок прошли: Editor Development, Game Development и
Game Shipping × GRIP on/off/absent. Проверены Core/Runtime imports, no-GRIP generated
code, отсутствие dev/editor modules в Game link response и отдельный public consumer.
Все три host используют побайтно одинаковые Source/Config/Content/descriptor DIVE.
Общие runtime-наборы — по 61 тесту без Fail/NotRun; финальные отчёты связаны manifest.

Четыре cook/package + запуска exe Development/Shipping on/off прошли с native control,
Demount/Install, monitor/outliner, real grab либо MissingBackend. Runtime-parent Blueprint
fixtures прошли создание и fresh-process reload/recompile, затем cook и исполнение
bytecode из каждого packaged exe. Проверены точные legacy/typed события и readonly
capability refusal. Это не Editor-Cmd -game вместо packaged запуска.
Реальная Map_KDP прошла cook: 1645 пакетов, 0 ошибок, 14 предупреждений сторонних
Quinn PoseAssets; 1637 cooked, 8 исключены целевой платформой, incremental skip=0.

Ручная оценка удобства и проверка VR в физическом шлеме остаются приёмкой владельца.

## Текущая реализация и открытые границы

DIVE состоит из шести модулей, включая внутренний Bridge. Immutable definition,
execution/strategy и device-owned topology/rest/Part state разделены. Общий Prepare
и world claims arbiter защищают полный набор ресурсов между hosts/devices.

Controls работают в parent/socket frame без Begin physics conversions и остановки
корпуса. Release сохраняет payload как сваренную сборку одного физического root;
Install восстанавливает весь baseline и откатывает все members при apply failure.
Domain readout содержит current/min/max отдельно. Мониторная сессия принадлежит
LocalPlayer (UDIVEMonitorSession), UMG/input lease — managed UDIVEMonitorPresenter.
Статeless UDIVESessionSubsystem сохранён только для legacy query consumers.

Bridge использует явный instanced provider и Rig reference, typed DriveHandle,
pre-grab Part reservation, проверяемый lease/Feed и согласованный handoff. Физика,
grab policy и Hand implementation остаются в GRIP; его исходники не менялись.

Ноябрьский выпускной срез описан выше как исторический. Перепроверка 08.12
открыла технические исправления UI/invalidation в блоке 5; после них нужны свежие
технические проверки и приёмка удобства на пользовательских устройствах/VR host.
Legacy serialized shells сохранены для загрузки прежних packages; production debug
implementations из них удалены. Проверенные сценарии и assets не означают сертификацию
любого другого контента, meshes/materials или hardware host.

## План закрытия эталона — перепроверен 22.11.2026

Это канонический план реализации оставшегося, не новый архитектурный контракт.
Пять областей сохранены: 1 — execution, 2 — topology/controls, 3 — Player/presenter,
4 — Bridge, 5 — Editor/выпуск. Исторические итоги 1А/1Б/2А/2Б/3/4 описаны ниже;
блок 5 вновь требует технической работы по сверке 08.12 и затем свежей приёмки.
Порядок продолжения — в подразделе блока 5 ниже. Упаковочный
перенос Bridge завершён; переписывать его обратно в отдельный plugin не требуется.

**Порядок пакетов: 0 → 1А → 2А → 1Б → 2Б → 3 → 4 → 5.**
Типы/диспетчер вводятся до topology, но полный prepare/claims — после неё:
resource identities и revisions должны происходить из зарегистрированного устройства.
Иначе новый протокол повторит нынешнюю pointer-only модель и потребует замены.
Каждый пакет заканчивается сборкой, адресными regression tests и полным существующим
набором на его source snapshot. Следующий пакет не закрывает упавший gate предыдущего.

### 0. Закрепить регрессии и проверить владельца executor

Статус: закрыт 22.11.2026 сборкой и полным прогоном на host/KDP. Постоянные
Ownership/StaleDefinitionSource tests подтверждают gate ниже; evidence — раздел
«Исправления ownership и очереди». Первоначальные диагностические падения сохранены.

- Связать executor с его owning Inspectable: Begin/Evaluate/Update/End проверяют
  device/world/owner, чужое устройство не получает execution или claim. Не доверять
  переданному Device при маршрутизации End; authoritative owner берётся из handle.
- CrossExecutionUpdate закреплён в постоянном CommandQueue regression пакета 1А.
  Исправление использует общий dispatcher Update/End/invalidation; отдельного второго
  механизма deferral не добавлено.
- После GetDefinitionSource повторно проверить источник в FindOwningBinding:
  потерянный source не должен совпадать с nullptr в Binding.Actions.
- Перенести диагностические tests в RuntimeDev как постоянные regressions;
  проверять фактическую runtime strategy/record и cleanup, а не исходный template.

Готово: ExecutorOwner и новый stale-source regression проходят; неверный owner не
запускает hook, не резервирует ресурс; ordinary End не оставляет execution активным;
stale source с пустым slot не разрешает binding. Существующие 26 tests не регрессируют.
CrossExecutionUpdate также закрыт последующим command-drain изменением пакета 1А;
пакет 1А затем закрыт typed protocol/BP fixture проходом ниже. Пакет 1Б завершил этап 1; проверенный результат описан ниже.

### 1А. Типизированные контракты и единый диспетчер

Статус: закрыт как протокол действий 22.11.2026. Реализованы typed Prepare/Submit,
host-bound handles/results, queued Start, terminal events, execution hook API и совместимые
legacy/K2 adapters; проверены native и настоящие saved/reloaded Blueprint fixtures.
Пакет 1Б подключил compiled Part/resources/revisions, capabilities и единые
structural reasons к topology 2А и завершил этап 1. Переходы самой камерной сессии — пакет 3.

Область: DIVECore types/definition, DIVERuntime executor/execution, adapters
Inspectable/Session, event bindings DIVERuntime и K2/compiler DIVEUncooked.

- Ввести PreparedInvocation, Availability, ActionResult, ExecutionHandle и EndReason
  по ARCHITECTURE §§5,8,9. Handle включает device epoch, sequence и host identity.
  Причины различают Busy/ConditionFailed/TargetLost/DeviceLost/StaleHandle/
  TopologyMismatch/MissingBackend/MissingRest/InvalidHost/LeaseDenied/LeaseLost,
  AmbiguousTarget и AlreadySeated; bool-обёртки только переводят результат.
- Команды действий Begin/Update/End/invalidation, в том числе из session callbacks,
  проходят один executor; собственные Starting/Ending камерной сессии переводятся в пакете 3:
  deferred команда повторно проверяет generation/revision/owner при извлечении.
  Queued/accepted request не выдаётся за committed success. Cancel сильнее pending commit;
  terminal handle не запускается повторно. End из callback не выполняет nested cleanup.
- Доставлять InstantCommitted/GestureStarted/ValueChanged/GestureEnded с readonly
  context/handle и причиной. Финальная доставка удерживает execution; Press 1/0
  и восстановленное cancel value публикуются в определённом порядке ровно один раз.
- Закончить разделение authoring/definition/execution BP: editable settings не служат
  runtime hooks; mutable context не лежит на Catalog/template. Кэш evaluator не
  допускает runtime мутаций definition. Сохранить один authoring BP на простое действие.
- Старые semantic API и K2 nodes — временные forwarding adapters с проверяемой
  миграцией, без второго executor/владельца state. Подготовить минимальный BP fixture
  старого события и нового typed события уже в этом пакете, не ждать финального cook.

Готово: CrossExecutionUpdate выполняет B.Update ровно один раз после выхода из A,
а не внутри A callback. Также restart из Started/ValueChanged/Ended, self-complete Begin, failed Begin,
recursion A→B→A, отмена во время prepare/dispatch, GC и listener removal не оставляют
slots/claims/subscriptions; stale/foreign host handles отклоняются; события не теряются
и не удваиваются. BP fixture компилируется и reload сохраняет binding. Typed resource
resolution проверен в пакете 1Б; наличие типов само по себе не закрывает этап 1.

### 2А. Регистрация, compiled topology и стабильные ресурсы

Статус: закрыт как регистрация/компиляция topology 22.11.2026. Source snapshot,
семь новых runtime regressions и границы проверки — раздел «Проверенная регистрация
и topology». Выпускные gates, подготовка/claims 1Б и controls/Disposition 2Б этим
не закрываются. Runtime и placed-instance validation/Scan вызывают общий compiler;
полная authoring Preview и reason UI остаются пакетом 5.

Область: DeviceRuntimeState/Inspectable, Binding/TargetQuery, DIVEDisassembly,
новый weak world registry и общий compiler для runtime/Editor.

- Ввести Register/Unregister/NotifyExternalChange и epoch зарегистрированного lifetime.
  Создавать topology, baseline rest/parents/socket/physics profile до первой операции.
  Unregister снимает reverse-index, завершает свои executions и инвалидирует handles;
  reconstruction получает новую эпоху. Обычный совместимый rebind не сбрасывает sequence.
- Скомпилировать component index с actor/path identity, resolved queries, Part records,
  root/payload/independent membership, forward/reverse Holders и resource aliases.
  Demount с несколькими matches требует явный Root query. Удалить min attach-depth
  выбор и пересборку membership из уже отсоединённой сцены.
- Один Threaded binding на N болтов даёт N частей, а не одну shared запись. Aggregate
  resource set включает затрагиваемые controls/parts/body aliases. Проверить cycles,
  overlap, missing matches, duplicate IDs, foreign components и ambiguous DriveTarget.
- Публиковать topology/state/presentation revisions раздельно. Rebind сначала строит
  candidate snapshot, затем атомарно переносит совместимые Part records/committed
  controls. TopologyMismatch сохраняет прежний state без частичного применения.
- World registry хранит только weak primitive → device epoch/PartId; камера/input
  и второй mutable device state туда не переносятся. Внешние изменения уведомляются;
  неучтённая мутация останавливает затронутые операции до успешного rebind.

Готово: detached/Stash roots, child actors с одинаковыми mesh names, удалённый parent,
перестройка actor, compatible/incompatible Catalog replacement и внешний detach
дают определённые результаты. Compile/invalid candidate не меняют сцену. Reverse-index
не удерживает уничтоженное устройство. Predicate использует один compiled snapshot.

### 1Б. Общая подготовка и атомарные claims

Статус: закрыт 22.11.2026 на native и saved/reloaded Blueprint fixtures.
Подробности и границы — раздел «Проверенная подготовка и claims».

Зависит от 1А + 2А. Область: executor, menu/primary/outliner и внешний host API.

- Prepare один раз разрешает исходный pick, DriveTarget/PartId, capabilities,
  structural invariants, Condition и полный affected resource set. Меню, primary,
  outliner и Submit используют тот же availability/reason; stale menu entry готовится
  заново. Нельзя обойти ограничения прямым native/BP Execute или unbound action.
- Атомарно получать весь resource set до внешнего Begin; отказ одного ресурса
  освобождает только текущую reservation, не меняет чужой owner. Для body aliases
  одинаковое физическое тело не выдаётся разным владельцам как два разных mesh.
- Update/End адресуются host-bound handle. Prepare/Begin failure откатывают собственные
  snapshots; End monitor отменяет только его handles. Предоставить pre-grab reservation
  API для пакета 4; claim физического удержания живёт до Release/подтверждённого handoff.

Готово: два хоста одного control, aggregate против его child/payload, Install против
удерживаемого тела и два устройства на ошибочно общей primitive не имеют двух mutation
owners. Независимые resources/definitions работают параллельно. Menu/primary/direct
Submit дают одинаковый Reason. Failed Begin/End из notification не оставляют claims.
Этап 1 закрывается после этих tests и BP migration gate 1А, с сохранением выпускных gates 5.

### 2Б. Controls, Disposition и два полных цикла Install

Статус 22.11.2026: Реализован runtime-контракт controls/assembly; адресные сценарии и source proof — ниже.

- Перевести Rotary/Linear/Threaded на зарегистрированный local-frame rest/control state.
  Удалить скрытые SetMobility/UnWeld/SetSimulatePhysics из Begin. Неподдержанный профиль
  отклоняется до изменений; движение simulating parent не останавливает его скорости.
- Проверить geometric gesture/fallback seed/dead-zone и диапазоны. Readout передаёт
  Current/Min/Max/Unit раздельно: диапазон 220…240 при 230 не изображается как 230/20.
- Demount/Threaded Release действуют на compiled aggregate целиком; Release сохраняет
  payload как сборку, Kinematic/Stash используют тот же Part state. Cancel до commit
  откатывает свой snapshot, закрытие monitor не отменяет committed Disposition.
- Install обращается по PartId, проверяет inverse Holders и все ресурсы/parents,
  возвращает seated pose, collision/visibility/profile и progress=0 одним commit.
  Attach/apply failure откатывает полный набор, а не только root.

Готово: крышка + payload + минимум два болта одного binding проходят два полных цикла
для Release/Kinematic/Stash, с ненулевым pitch и fractional turns. Проверяются смена
Catalog, Stash→isolation→EndSession→Install, отсутствующий member/parent, удерживаемый
aggregate, cancel и движущийся корпус. Повторный Install даёт AlreadySeated без мутаций.
Проверять все members, velocity/profile и точные commit/value/end counts. Это закрывает
этап 2 и ARCHITECTURE §15.5, геометрию/readout; физическая GRIP-интеграция — пакет 4.

### 3. Конкретный Player, presenter и pointer pipeline

Статус 22.11.2026: Реализованы LocalPlayer session, managed presenter, queued lifecycle, host input lease и fresh widget path; проверки — ниже.

Зависит от typed host handles и device state пакетов 1/2.

- Перенести world-singleton session state в UDIVEMonitorSession/Presenter конкретного
  local Player/Controller. RequestInspection получает явного владельца. Удалить
  поиск первого local PC; remote Pawn не создаёт helpers. Possession/local loss
  закрывает прежние tokens до потери Controller.
- Ввести host input/view lease с точным restore callback/token, исключить угадывание
  FInputMode по cursor flags. Старый owner не восстанавливает поверх нового UI owner.
  Camera/headless lifetimes независимы; session cleanup освобождает только своё.
- Isolate и hover работают per-view, Stash остаётся world device state. Удалить
  глобальное скрытие/overlay как механизм локальной изоляции.
- На каждом актуальном sample выполнить ray→custom hit→widget movement/path→press.
  Дать каждому presenter свой virtual user/pointer ID. Release выполняется при
  drag cancel/mode/session/target loss. Pick fallback не проходит blocking shell.
  Outliner читает Part state/revisions и общий Prepare, не содержит второй dispatcher.

Готово: два local users на одном и разных устройствах, remote Pawn, possession,
callback reopen/EndSession и чужой headless жест; точное восстановление view/input.
Две реальные widget-кнопки различаются при движении панели и press в одном кадре;
проверены drag/cancel/teardown, occlusion, external mutation hover/outliner и per-view
isolation. Пакет закрывает этап 3, ARCHITECTURE §15.4/6.

### 4. Завершить GRIP-адаптер внутри DIVE

Статус 22.11.2026: Реализованы explicit provider, neutral typed drive protocol, reservation/lease/handoff и cleanup. Реальные Rig/Hand fixtures — ниже; packaged/VR остаются в 5.

Зависит от 1Б (pre-grab claims) и 3 (owner/view/input tokens). Упаковку не переносить заново.

- Заменить глобальный RegisterProviderClass/auto-create явным instanced provider Player.
  Ввести neutral PrepareDrive/Begin/Update/End с typed status/opaque DriveHandle;
  MissingBackend отказывает до создания slot/Hand/capture.
- Фиксировать явный Rig reference + SlotId + Hand + local owner на весь handle.
  Acquire lease предшествует transform/grab; Denied прекращает Begin. Каждый Feed
  проверяет результат. Удалить прямой SetHandWorldTransform fallback. Пользоваться
  переданным host ray, не повторно вычисленным другим view.
- Подписать внешний Release/slot/Hand/target/simulation loss; отслеживать отдельные
  drive и grab generations. Использовать публичные Rig lease и grab-state events
  GRIP, не private storage. Unknown ownership не разрешает Release чужого grab.
  Handoff передаёт Part claim согласованно, без окна свободного Install между owners.
- Сохранить policy commit/cancel: cancel не телепортирует тело и сохраняет velocity;
  очистка proxy/manual-rotate/capture касается только tokens текущего handle.
  Повторный End идемпотентен. Pre-grab entry point обязателен для интегрированных hosts;
  прямой обход GRIP API не получает обещания взаимного исключения.

Готово: реальные Rig/Hand/body fixtures проверяют Denied, Feed invalidation,
preemption/handoff на той же Hand/цели, внешний Release, missing simulation,
Rig/Hand removal, remote/local/possession, mode switch и повторный Begin/End.
Fake provider tests не засчитываются за эти сценарии. Нейтральная reflection/private
link граница сохраняется; public consumer и GRIP absent/on/installed-disabled сборки
повторяются на финальном Source. Этап 4 закрывает ARCHITECTURE §15.2/7.

### 5. Editor, миграция, выпуск и измерения

Исторический статус 23.11.2026: автоматизируемые пункты считались выполненными
по выпускному срезу. Действующий статус 08.12: технические пункты UI/invalidation
открыты повторно по проверке Source; прежние manifests утрачены. План ниже.

Validation/Preview подключать к compiler/Prepare с пакетов 2А/1Б; финальная приёмка
этого пакета выполняется после 2Б/3/4. Не создавать второй авторский Part Graph.

- Один resolver/validation pipeline для DataValidation/Scan/Preview, одинаковые
  IDs/reasons/physics/root/backend/input/widget ошибки. Preview показывает effective
  primary, target/root/payload, Holders/held-by и причину недоступности.
- Вынести Delete/Simulate/debug implementation и defaults в RuntimeDev. Production
  Catalog не содержит dev actions; opt-in Legacy не становится production input path.
  Сохранить нужные serialized aliases/migration и проверить старые Content assets
  UE средствами в копии, без текстовых правок .uasset.
- Compile/reload fixture со старыми action/value K2 bindings и новым typed lifecycle,
  проверить ровно один вызов после recompile/reload, отсутствие потерянных параметров.
  Отдельно проверить фактические DIVE-dependent BPs/карты KDP; список проверенных assets
  сохраняется. Старые adapters удалять только после подтверждённого перевода потребителей.
- На одном финальном snapshot выполнить девять clean Win64 сборок: Editor Development,
  Game Development, Game Shipping × GRIP absent/enabled/installed-but-disabled.
  Game собирается без RuntimeDev; enabled DIVE сам не включает GRIP. Для no-GRIP
  проверить generated code/imports и Interact + MissingBackend без side effects.
  Public consumer проверяет production заголовки/Build.cs без случайных transitive deps.
- Cook/package Game Development/Shipping с GRIP off/on; запустить packaged smoke
  осмотра, typed events, control, Demount/Install и backend refusal/real grab.
  Editor-Cmd -game не считается Game/packaged. Ручной Editor/PIE, monitor input и
  реальный VR host проверяются отдельно; в VR подтверждается headless contract,
  OpenXR/world UI/haptics остаются у внешнего host по ARCHITECTURE §1.
- Измерить menu-open, outliner rebuild, idle/active CPU на 10/100/1000 primitives.
  Для каждого workload зафиксировать anchors/bindings/depth, частоту external mutations,
  UE/build/config, машину, warm-up, число samples и p50/p95 в мс. Отдельно считать
  query/snapshot rebuilds и invalidation cost: один operation snapshot не доказывает
  ускорения кадра. Сопоставить одинаковые workload до/после, сохранить сырые измерения;
  процент/поддерживаемый масштаб без замеров не заявлять.

Готово: все девять пунктов ARCHITECTURE §15 имеют evidence на финальном source snapshot,
без skipped веток, открытых обязательных сценариев и противоречащих статусов. Manifest
включает Source/Config/descriptors, host/target settings, commands, binaries/reports hashes,
среду, workload и границы; прежний PASS не переносится на изменённый код автоматически.
После приёмки обновить QUICKSTART/TESTING/IMPLEMENTATION, краткую базу и закрыть существующую
карточку по MAINTENANCE. До этого задача остаётся активной. Ноябрьская реализация
сохранена в commit `57b95e3`; новых commit/push этим планированием не выполняется.

#### Продолжение блока 5 — план от 08.12.2026

Это продолжение единственного плана 0–5, а не вторая очередь архитектуры.
Статус 09.12: 5А–5Г выполнены на финальном срезе; результаты и ограничения — в начале документа;
5Д остаётся открытой. Ниже сохранены критерии этапов для воспроизведения и приёмки.
5А/5Б закрывают воспроизводимость и установленные технические дефекты; 5В —
предлагаемый конкретный объём улучшения удобства, не уже принятое требование 1.1.
5Г/5Д подтверждают результат. Основная реализация 5Б–5В выполняется одним крупным
проходом с общими регрессиями; мелкие изменения не объявляются завершением эталона.

**5А. Воспроизводимая приёмка и исходный baseline.**

- В `Tests/Acceptance/` DIVE сохранить scripts, host/target templates, generator
  минимальных fixtures и packaged native smoke. Editor-only тестовый host допустим
  по общему контракту §3.3; game fixture не наследуется от Uncooked/RuntimeDev.
  Использовать существующие runtime/PIE tests, не переписывать их копии в host.
- Зафиксировать DIVE commit/dirty Source, UE/toolchain и точные GRIP/SharedPluginUtils
  inputs; зависимости — отдельные source-copy fixtures. Сравнить исходники fixtures
  с выбранной рабочей копией; не изменять рабочие плагины GRIP/MESS/ACTS.
- В чистом output воспроизвести UI cases до исправлений: пять подписей, меню из
  40 actions, отказ после открытия, края readout, live rebind/catalog replacement.
  Записать ожидаемый дефект отдельно от результата его будущего исправления.
- Outputs — `F:/repositories/DIVE-validation/`, исходников инструментов только
  там быть не должно. Бюджет на весь активный прогон — 20 GiB, включая hosts,
  intermediates и packages; варианты выполнять последовательно и освобождать
  завершённые generated copies. При достижении предела остановить накопление и
  явно пересмотреть бюджет по измеренному составу. После этапа сохранить компактные
  receipts/скриншоты до 1 GiB на 14 дней; итог/команды/границы и scripts — в Git
  владельца. Проверить сохранение перед очисткой своих generated outputs.
- Готово: инструменты отслеживаются Git и сохранены отдельным commit перед очисткой
  результатов; один documented entry point строит fixtures заново без старого Saved.

**5Б. Исправить корректность UI и поток invalidation.**

- Исправить пять подписей с сохранением NSLOCTEXT keys. Проверить реальные Label/
  tooltip texts, а не только возможность decode исходного файла.
- Ограничить меню доступным player viewport, добавить scroll; учитывать DPI,
  фактический размер, длинные подписи и resize. Последний пункт должен оставаться
  достижимым и кликабельным в маленьком viewport без клика в мир под меню.
- Clamp readout по полному measured bounds с учётом alignment, перенести плашку
  внутрь безопасного rect. Обновлять после изменения текста/размера viewport.
- Объяснять disabled reason читаемым текстом; не полагаться исключительно на hover
  отключённой кнопки. После отказа уже выбранной операции показывать результат
  текущему owner. Получать FDIVEActionResult существующего Executor, сохранить
  legacy bool wrappers; второй executor или повторные побочные Execute не вводить.
- Оставить один device-owned источник presentation revision. Связать topology/
  catalog/external/state changes с outliner и menu projection. Полная topology
  publication даёт full rebuild; локальное изменение — affected Part IDs и closure
  зависимых Holders/aggregate rows, с full-refresh fallback при потере change cursor.
- Идентичность строк привязать к device epoch/PartId и отдельным section keys,
  а не положению в массиве. При выборе обновлять прежнюю/новую видимые строки;
  при смене статуса — только затронутые. Сохранить virtualization, scroll и выбор
  при переиспользовании entries. Закрыть/обновить stale menu при потерянной цели;
  revalidate при клике остаётся обязательным независимо от свежести отображения.
- Готово: live rebind/catalog/state отражаются в открытом UI; untouched rows не
  пересоздаются при локальном выборе/изменении. Тесты проверяют реальные widget
  bounds, доставку click, display reasons и lifetime, включая два local players.

**5В. Сделать навигацию и управление понятными.**

- Предлагаемый объём: поиск по названию детали, фильтр статуса, полное имя и
  пояснение состояния без потери Stash/Hidden частей. Фильтрация меняет projection,
  не topology/state; при 1000 деталях нужная часть находится без ручного пролистывания.
- Ограничивать размеры списка viewport, вынести его размеры/типографику в настройки
  presentation. Ellipsis дополнить доступным полным названием. Единую палитру и
  размеры использовать в стандартных views без обязательного полного редизайна.
- Проверить стандартную UMG navigation меню; дополнить только недостающие действия.
  Для списка обеспечить keyboard select, явную focus activation, открытие menu и
  возврат фокуса. UI navigation не должна запускать grab или действие в мире.
- Расширить host-fed подсказки режима/основной операции/выхода; проект передаёт
  реальные bindings и их изменения. На экране не обещать клавишу, которой нет в IMC.
  Production input остаётся в project Blueprint/Content.
- Готово: из списка мышью и клавиатурой выполняется один сценарий выбрать→фокус→
  открыть действия→понять отказ/выполнить→вернуться; поиск/фильтр не теряют выбор
  или безопасно сообщают, что выбранная часть больше не входит в projection.

**5Г. Полная техническая перепроверка финального среза.**

- Все девять критериев ARCHITECTURE §15 на актуальных inputs. Девять Editor
  Development/Game Development/Game Shipping × GRIP on/off/absent builds, public
  consumer и no-GRIP imports. Четыре packaged Development/Shipping on/off запуска
  с cook-версиями BP hooks, typed/legacy counters и actual grab/MissingBackend.
  Source working GRIP не исправлять ради PASS; несовместимость фиксировать отдельно.
- Действующие runtime, authoring/Blueprint reload, real widget pointer/teardown,
  project Pawn input-stack и PIE tests; content audit и cook Map_KDP. Старые assets
  не переписывать без установленного дефекта и проверки в UE.
- Добавить осмысленные UI regressions для 5Б. Геометрия/ввод: 1280×720, 1920×1080,
  3840×2160, DPI 1/1.5/2, уменьшенный/split viewport, resize при открытом меню,
  длинные названия, 40 actions, 10/100/1000 parts. Проверять полные bounds и клики,
  а не только создание widget. Скриншоты и визуальный проход выполняет исполнитель.
- Замеры warm-up/p50/p95 и счётчики model rebuilds/created entries для menu-open,
  локального выбора/изменения, полной topology invalidation и active/idle CPU.
  Сравнивать один workload до/после без фоновой сборки; стоимость paint/GPU выделить
  явно. Измерить эффект адресности, не переносить ноябрьские проценты/времена.
- Готово: 0 Fail/NotRun в обязательных сценариях, все варианты реально выполнены,
  ограничения/expected warnings объяснены, компактный отчёт привязан к final Source.

**5Д. Приёмка владельцем и закрытие задачи.**

- Предъявить рабочий UI на пользовательских моделях, понятное управление,
  разборку/возврат, отказы и большие списки. Окончательная оценка удобства и
  физический VR host — за владельцем; это не передача ему восстановления harness,
  технического исправления или автоматических проверок.
- OpenXR bindings, HMD camera, world-space menus/haptics остаются внешним host
  по ARCHITECTURE §1; этот план не добавляет их реализацию в DIVE.
- После подтверждения критериев обновить docs/KB и закрыть эту же карточку задачи.
  Полностью заменять архитектуру или создавать новый UI framework план не требует:
  установленная проблема решается существующими Executor/state/presenter и views.

## Выполненный этап 20.11.2026

Bridge Source перенесён в `Source/DIVEGRIPBridge`; /Script/DIVEGRIPBridge сохранён.
Отдельный descriptor выведен из обнаружения как `.uplugin.retired`, его `.git`
сохранён. До переноса сохранены вся dirty/untracked рабочая копия и полный Git bundle.
KDP.uproject включает GRIP явно вместо отдельного plugin reference.

В изолированном host из рабочего Source прошли Win64 Editor Development сборки:
GRIP отсутствует, включён, установлен/отключён. Без GRIP DLL Bridge не импортирует
GRIPCore/GRIPRuntime. Отдельный consumer с единственной gameplay dependency
DIVEGRIPBridge компилирует публичный provider header без прямой GRIP/DIVERuntime dependency.
Это упаковочная проверка, а не приёмка физического захвата, BP assets или cook.
Сам рабочий `KDPEditor Win64 Development` также успешно собран после переноса;
Editor перед сборкой был закрыт. Оба новых теста повторно прошли на рабочем
KDP `/Engine/Maps/Entry -game -NullRHI`: 2 Success, без предупреждений и skip.

Два новых теста `DIVE.Execution.ReentrantTermination` и `DIVE.Execution.SessionCallbacks`
прошли в UE 5.8 Editor-Cmd `-game -NullRHI`, без пропусков: отмена Begin/Update,
recursive End, два хоста одного instance, session-close из Begin/Executed/lifecycle,
смена Interact→Physical и удаление устройства. Исходный набор до реализации не был
зелёным: BaselineReport фиксирует шесть падений. При переносе state исправлены
fixtures: отдельный неснимаемый device root; непрерывные четверти оборота вместо
неоднозначного скачка 0→180/360°; camera cache обновляется перед синхронной проекцией.
Старое ожидание отдельного rest на каждом action заменено проверкой общего device state.
Проверка WidgetComponent больше не допускает успешного пропуска основной assertion.

`DIVE.DeviceState.InstallationLifetime` проверяет два болта одного binding,
независимые записи/Install, seated-позу до выкручивания, zero progress при замене action
и нулевом pitch, обратные Holders и отсутствие частичной установки при потере родителя.
ApplyInstall сначала планирует весь порядок, отклоняет missing parents/cycles до мутации,
проверяет Attach и откатывает snapshots при отказе. Полная physics/lease/claims приёмка
этим тестом не покрывается.

## Проверенная регистрация и topology — 22.11.2026

Пакет 2А реализован поверх протокола 1А. HEAD DIVE прежний
5d66460e2fae86d1fff93ccba8c1d516e24d33f0 + унаследованная рабочая копия + этот
проход; коммитов/push нет. Исходники GRIP и пользовательский Content не менялись.

- Inspectable регистрируется в BeginPlay; публичные RegisterDevice, UnregisterDevice,
  NotifyExternalChange, RebindDevice и SetActionCatalog доступны native/BP. Для
  процедурного host сначала заканчивается construction/authoring, затем RegisterDevice.
  Executor регистрирует ещё не зарегистрированное owning устройство до первого host;
  ownerless native geometry/protocol fixtures не являются зарегистрированной сценой.
- FDIVECompiledDeviceTopology хранит weak component index с полным actor/component
  path, отдельные opaque Part IDs, semantic anchor snapshot, resolved authoring queries,
  root/payload/independent membership, forward/reverse Holders и resource/body aliases.
  Один Threaded binding создаёт N Part records для N болтов. Runtime PartId не равен
  semantic Anchor PartId; GUID имеет смысл только вместе с DeviceEpoch.
- Binding.Root — явный FDIVETargetQuery. При единственном Demount target допустим
  пустой Root; при нескольких нужен ровно один root внутри Targets. Min attach-depth
  heuristic удалён. Непустой DriveTarget также обязан разрешаться ровно в один компонент;
  выбор «ближайшего» mesh по текущему attachment удалён. Повторяющиеся mesh names
  child actors не совпадают по ComponentKey; неоднозначный authoring требует уникальных
  tags/semantic IDs либо точного component path для запроса текущего lifetime.
- Compiler проверяет structural IDs/matches, duplicate IDs, конфликтующих владельцев,
  aggregate overlap, ambiguous root/drive, missing Holders и циклы. Он не меняет сцену
  и не публикует частичный snapshot. Runtime и placed-instance validation/Scan используют
  одну функцию Compile; финальная интерактивная Preview остаётся пакетом 5.
- Baseline rest, parents/socket, collision/hidden, mobility/simulation/auto-weld/profile
  фиксируются при регистрации до первой операции. CaptureInstallation у зарегистрированного
  устройства только возвращает совместимую существующую запись; поздняя фиксация уже
  изменённой позы запрещена. Registry и snapshot не держат сильных scene references.
- Detached/Stash members, в том числе из child actor, остаются в device snapshot.
  Demount/Threaded membership, queries, semantic lookup, inverse Holders и registered
  outliner читают его вместо повторной сборки attachment. Логическое Seated/Demounted
  берётся из device record. Controls пока сохраняют legacy geometry/physics conversion;
  полный переход на целевые profiles/local frames и aggregate Disposition — пакет 2Б.
- Compatible Rebind/SetActionCatalog сначала строят candidate, затем публикуют его
  и reverse index. Part IDs, baseline, committed controls/disposition, DeviceEpoch и
  execution sequence сохраняются. Несовместимый SetActionCatalog оставляет прежний
  Catalog, snapshot и исполнимые bindings. Для прямого native/authoring изменения
  текущих Bindings нужен RebindDevice: его отказ сохраняет прежний state и блокирует
  операции до исправления candidate, не выдаёт частично изменённый authoring за валидный.
- Unregister закрывает свою камерную сессию и все execution hosts, после cleanup снимает
  reverse index, очищает state и меняет epoch. При вызове из Begin/Update/End hook epoch
  живёт до выхода из hook и terminal cleanup; новые hosts в этом интервале запрещены.
  Новый registered lifetime имеет новые epoch/Part IDs; старый handle получает StaleHandle.
- NotifyExternalChange помечает topology dirty и отменяет executions. На границах
  Prepare/Update и idle monitor проверяются weak members и parent/socket projection;
  неожиданный detach завершает затронутую операцию с TopologyMismatch. Rebind не
  узаконивает случайно отсоединённый seated member: проекцию надо восстановить либо
  явно начать новый registered lifetime. Произвольные изменения tags/physics/authoring
  требуют notification; универсальное обнаружение любых внешних записей не обещается.
- Topology/state/presentation имеют отдельные revisions. UDIVEWorldRegistrySubsystem
  не тикает и хранит только weak primitive → device/epoch/PartId. Blueprint/native
  discovery не переносит туда камеру, input или второй mutable state. Чужое устройство
  не может перезаписать зарегистрированного владельца primitive.

Приёмка именно этого Source: **42 tests на host и 42 на KDP**, в каждом 41 Success +
1 SuccessWithWarnings (ожидаемый PawnPhysicalDrive.Resolve ambiguity), 0 Fail/NotRun/skip.
Семь новых DIVE.Topology.* проверяют registration/baseline/epochs/stale handles,
atomic invalid candidate, detached migration/notification, Holders cycle/reverse edges,
weak registry/GC/ownership conflict, compatible/incompatible Catalog replacement,
child-actor identity и deferred retirement, реальные welded body aliases и lost parent.
Сохранены native/protocol regressions и настоящий fresh-process BP reload/recompile gate.

Host Editor Development и KDPEditor собраны; Game Development/Shipping с GRIP on также
собраны без RuntimeDev/Uncooked/Editor (проверены link response files). Installed UE
host-only no-dev/DirectShow workaround остаётся тем же, что описан в срезе 1А ниже.
Compile/link не засчитывается за cook/packaged. Полная optional матрица и реальный
GRIP/VR не повторены этим проходом.

Evidence: KDP Saved/DIVE-Implementation-2026-11-20-01a1f4c8/:
before-topology.zip, topology-source.zip/topology-verification.json;
topology-complete-host-build.log, TopologyCompleteHostReport/index.json;
topology-complete-kdp-build.log, TopologyCompleteKDPReport/index.json;
topology-game-development-build.log и topology-game-shipping-build.log.
SHA связывают Source/Config/descriptors, targets, binaries, reports и imports.
Ранние topology regression/build attempts сохранены как диагностические срезы.

Этот срез 2А исторический; текущие claims и проверенный Source описаны ниже.
Следующий обязательный пакет после 1Б — 2Б, затем 3 → 4 → 5.

## Проверенный execution-механизм — 22.11.2026

Промежуточный срез пакета 1А до registered topology. Его конкретные 35-test отчёты
относятся к Source того прохода; срез 2А с 42 tests описан выше; тогдашний 1Б — ниже.

Пакет 1А завершён на native/script API и BP fixtures; это не приёмка всего эталона.
Текущие объявления — DIVECore/Public/DIVEActionProtocol.h, DIVEActionDefinition.h и
DIVERuntime/Public/DIVEActionExecutor.h, DIVEActionExecution.h.

### Владельцы и снимки

Authoring Catalog/Bindings компилируются в immutable UDIVEActionDefinition. Параметры
не получают World даже через цепочку Outer. Executor кэширует по одному evaluator на
текущую definition/configuration revision, без UObject на каждый hover/tick. Runtime
mutation authoring action вступает в силу после InvalidateDefinitions/rebind. При смене
revision старый кэш не используется новым запросом, даже внутри callback до drain.

Execution Outer=Executor, strategy Outer=Execution. Executor держит активный/queued record
до окончания финальной доставки; weak receipts не создают бесконечной terminal history.
Typed queued request получает handle сразу, а strategy создаётся только при фактическом
Start по той же definition, по которой прошла повторная проверка. GetAction до Start
возвращает nullptr. Legacy immediate slot публикует strategy до внешнего Begin hook.

FDIVEActionContextSnapshot хранит scene references как weak и разрешает их только для
синхронного hook/event. Подготовленный запрос не удерживает target от GC. Поля context
в событии — отдельный снимок; сохранение сильных ссылок слушателем является его выбором.
Persistent rest, committed controls, installation records, epoch/sequence принадлежат
UDIVEDeviceRuntimeState. DeviceEpoch пока lifetime state UObject; формальная регистрация
и reconstruction topology затем реализованы в 2А (см. проверенный срез выше).

### Публичный протокол

Один native/BP host регистрирует UObject-владельца через RegisterHost. Повторная
регистрация живого owner идемпотентна; ReleaseHost отменяет только его queued/active
operations. Новая регистрация после release получает новый HostId. Host handle и receipt
содержат DeviceEpoch; receipt также содержит sequence/HostId и opaque weak record.
Чужие/изменённые/stale handles отказывают; завершённый handle не возобновляет execution.
Собранный GC terminal record даёт StaleHandle. API обращения к состоянию — game thread.

Подписку установить **до** Submit: instant может завершиться внутри вызова. Для одного
consumer выбрать один router — Executor.OnActionEvent или Inspectable.OnActionEvent.
Внешнему host для terminal device-loss подходит executor router: удалённый device BP
не становится адресатом callbacks после своего уничтожения.

```cpp
auto* Executor = Inspectable->GetActionExecutor();
const auto Host = Executor->RegisterHost(this);
const auto Prepared = Inspectable->PrepareAction(Host, Action, Context);
const auto Result = Executor->Submit(Prepared);
```

Prepare возвращает readonly Availability, weak original/resolved context и configuration
revision. Submit/фактический Start повторно проверяют request. Queued — принятие в очередь,
не успешный Begin/commit. UpdateAction/EndAction используют Host + Handle; GetActionResult
даёт текущий status/reason, GetExecution — record при действующем receipt. При shutdown
host вызывает ReleaseHost; потеря owner/target/world дополнительно обнаруживается
lifecycle ticker без обязательного следующего Update. Тикер существует только пока есть
pending/active operations. Это не Player input tick и не постоянный world registry.

В Begin/Update/End strategy получает свой record через Get Outer Object → Cast to
DIVEActionExecution. GetHost/GetHandle/GetContext дают identity и снимок; RequestEnd
адресует только этот record. RequestEnd(true) в успешном Begin выполняет commit после
hook; End(true) queued request разрешает Begin и немедленное завершение. End(false)
до Start отменяет request без hooks. Cancel имеет приоритет над pending commit.

### Очередь и события

Start/Update/End/invalidation используют один command drain. Команда не хранит ссылку
на внешний Slot, в dispatch удерживается локальный strong record. Перед применением
проверяются owner/phase/liveness. A→B→A update chain отклоняется как ReentrantCommand.
Повторный End идемпотентен; устаревшие updates после End/invalidation не применяются.
Cooperative budget 256 команд уступает следующему core ticker, не теряя оставшиеся
requests. DeviceLost закрывает вход новых requests и синхронно дренирует конечную cleanup
очередь до возможного GC; 300 pending starts проверены без вызова их Begin.

События: GestureStarted, ValueChanged, GestureEnded, InstantCommitted и Rejected.
Values из Starting буферизуются до успешного Begin. Press: Started → 1 → 0 → Ended;
failed Begin не публикует частичный Press1, но выполняет cleanup. InstantCommitted
наблюдает terminal Completed и освобождённые claims. Queued отказ/отмена до Begin
публикуется как Rejected с terminal result; GestureEnded относится к принятому жесту.
Старые OnActionExecuted/OnActionValueChanged и K2 filters сохранены без template fan-out.

Legacy bool Begin по-прежнему отклоняет повторный вход: queued outcome выражается через
Submit/Result. Его bool сохраняет смысл принятого hook, не заменяет terminal status.
GetAllActionInstances/FindActionInstance возвращают authoring prototypes;
GetActiveActionExecution описывает legacy slot. Для typed операции использовать
GetExecution(Host, Handle), не искать единственный active action на всём устройстве.
Camera legacy adapter регистрируется отдельным session host; EndSession освобождает
его operations и сохраняет чужие headless handles. Сам world-singleton presenter ещё
не заменён per-Player реализацией.

### Открытые границы

Историческая граница 1А: pointer/device claims и отсутствие capabilities устранены
пакетом 1Б. Полный перевод пользовательских BP/карт KDP, cook/packaged, VR и GRIP
ownership остаётся непринятым. Typed K2 PartId filtering, per-Player presentation и
provider lifecycle завершаются пакетами 3–5. Strategy хранит состояние одного запуска;
доменное состояние пользовательского действия принадлежит устройству/проекту.

### Проверки и evidence

Final Source: 35 tests в UE 5.8 offscreen game world на isolated host и KDP —
34 Success + 1 ожидаемое предупреждение provider ambiguity, 0 Fail/NotRun/skip.
Помимо прежних regressions добавлены DIVE.Protocol.HostHandlesAndQueue,
ValuesAndTerminalOrder, CooperativeDispatch, IdleLossAndDeviceTeardown,
CallbackRestartAndRevalidation и BlueprintCompileReload. Проверены early/self commit,
queued cancel/Busy/target GC, Started/ValueChanged/Ended restart, listener removal,
worker refusal, idle losses, teardown 300 requests и rebind внутри callback.

Blueprint fixture — настоящий BP Begin override и BP передача opaque Prepared/Result,
старые K2 Action/Value и typed component event. Save/load/recompile выполняет UE;
повторная загрузка в новом процессе проверяет binding/class/параметр до любой настройки
тестом. За два выполнения после recompile события не удваиваются. Fixtures живут только
в Saved/DIVEProtocolBlueprintFixtures, mount /DIVEProtocolAudit, parent scaffold в
Uncooked; это не packaged fixture и не массовая миграция Content KDP.

Final Editor host/KDPEditor и Game Development/Shipping с GRIP on собраны. Game link
response не содержит RuntimeDev/Uncooked/Editor. У установленного UE Development
предсобранный AVIWriter требует DirectShow при no-dev target: только Saved host имеет
явные bBuildDeveloperTools=false, bOverrideBuildEnvironment=true и эту статическую
dependency. Engine/DIVE Build.cs и рабочий KDP target ради обхода не изменялись.
Первый autogenerated Game build с RuntimeDev и промежуточный link failure не используются
как no-dev acceptance. Полная optional GRIP матрица на этом Source не повторена.

Evidence: Saved/DIVE-Implementation-2026-11-20-01a1f4c8/:
before-typed-protocol.zip, typed-protocol-source.zip, typed-protocol-verification.json;
typed-protocol-complete-host-build.log, TypedProtocolCompleteHostReport/index.json,
typed-protocol-complete-kdp-build.log, TypedProtocolCompleteKDPReport/index.json,
typed-game-nodev-development-complete-build.log, typed-game-nodev-shipping-complete-build.log.
Manifests включают Source/Config/descriptor, host targets/settings, link rsp, binaries,
BP packages и отчёты. Предыдущие 25/26/29/33/34-test Source snapshots — история.

## Исправления ownership и очереди — 22.11.2026

Исторический промежуточный срез до полного typed protocol выше: пакет 0 выполнен,
пакет 1А на тот момент начат. DIVEActionExecutor проверяет свой Outer/Device,
совпадение world зарегистрированного устройства и согласованность SourceComponent/
DeviceHost до создания execution/claim и вызова hooks. Для native без-world fixtures
допускается явный действующий World; это не регистрационный lifecycle эталона.
CanExecute/GetDisplayState проходят ту же проверку. FindOwningBinding повторно
проверяет source после GetDefinitionSource, поэтому null template не совпадает
с пустой Actions-строкой. Update/End adapters маршрутизируются по execution Outer,
не по переданному Device или mutable Slot.Inspectable hint; foreign executor
не получает права завершить чужой record.

Единый command drain обрабатывает Update/End/invalidation. Очередь хранит weak execution
и копию frame, не ссылку на внешний Slot. Перед применением повторно проверяются
phase/owner/target; активный массив удерживает record, локальные strong guards защищают
GC во время dispatch. End coalesces, cancel сильнее commit; pending End/invalidation
подавляет stale Update. Invalidation сначала latch-ит отмену, чтобы unfinished Begin
не сообщил успех, а cleanup/cache reset выполняет после callback. Снимок команды
копируется перед hooks, которые способны перевыделить очередь. Weak update lineage
отклоняет self/cyclic legacy Update, включая A→B→A; обычный B.Update доставляется один
раз после A callback. Начало из legacy bool API всё ещё не queued Start.

Три постоянных теста добавлены в DIVEExecutionOwnershipTests.cpp:
Ownership, StaleDefinitionSource, CommandQueue. Покрыты foreign Device/SourceComponent/
actor/world, authoritative End/Update при неверном или отсутствующем hint, повторное
использование claim, настоящий GC потерянного source, deferred B.Update + GC,
A→B→A, cancel-over-commit, подавление Update после End/invalidation и cleanup count.
Существующие assertions сохранены. Промежуточный ownership-срез прошёл 28 tests в
host и KDP; после command drain финальный Source прошёл 29: 28 Success + 1 ожидаемое
предупреждение неоднозначности provider, 0 Fail/NotRun/skip, в обоих offscreen viewport.
UE 5.8 Editor Development build host и рабочий KDPEditor успешны; Editor перед сборками
KDP закрыт. Это не Game target/cook/packaged/real GRIP/VR приёмка.

Evidence в Saved/DIVE-Implementation-2026-11-20-01a1f4c8/:
before-owner-fix.zip, ownership-source.zip/ownership-verification.json (срез 28 tests),
command-queue-final-build.log, CommandQueueFinalReport/index.json,
kdp-command-queue-final-build.log, KDPCommandQueueFinalReport/index.json,
command-queue-source.zip и command-queue-verification.json. SHA связывает актуальный
Source, конфигурацию и отчёты; ранние 26/28/29 прогоны относятся к своим срезам.

Этот промежуточный срез затем заменён typed protocol и registered topology выше.
Подготовка/resources/claims 1Б не закрываются успехом lifecycle и topology regressions.

## Перепроверка реализации — 22.11.2026

Исторический срез перед исправлениями ownership/очереди выше. Падения ниже устранены
в постоянных regressions; результаты/логи отрицательного воспроизведения сохранены.

Все 122 Source-файла совпали по SHA-256 с execution-isolation-verification.json.
Рабочие Source/Config/descriptors и UE assets при этой перепроверке не изменялись.
На неизменённых KDP binaries повторён полный DIVE. offscreen набор: 25 Success +
1 ожидаемое предупреждение, 0 Fail/NotRun/skip. Recheck20261122Report подтверждает
прежние сценарии; это не доказательство непроверенных веток.

**Два новых диагностических теста упали в отдельном Saved host:**

- DIVEAudit.ExecutorOwner: executor устройства A принимает Begin с устройством B;
  обычный End через B маршрутизируется к другому executor и оставляет execution активным.
  Begin проверяет Context.SourceComponent против аргумента Device, но не против своего Outer.
  Основание: DIVEActionExecutor.cpp Begin/End и DIVEActionExecution.cpp routing.
- DIVEAudit.CrossExecutionUpdate: A.Update callback вызывает B.Update немедленно внутри
  себя. Update проверяет bDispatching только текущего execution, тогда как Finish
  использует общий IsDispatching. Отложенный End не означает единый queued protocol.

Это подтверждённые дефекты публичного C++ API, а не провал штатного прогона из 26 tests.
Поведение штатных menu/Session entry points в первом сценарии не объявляется сломанным:
они получают executor от того же Device. Общая гарантия ownership шире их текущего пути.
На момент этого диагностического среза production Source ещё не исправлялся.
Последующие исправления и новый положительный прогон описаны выше.

По коду дополнительно выявлен stale-source edge: FindOwningBinding проверяет Action
до GetDefinitionSource, но не после него. Потерянный source может совпасть с пустым
элементом Binding.Actions. Это вывод по коду; отдельным UE сценарием он ещё не проверен.

Подтверждены реальные результаты выполненного: внутренняя упаковка моста,
definition/strategy separation, device-owned rest/Install, executor lifetime и
проверенные End callbacks. Уточнение: definition сейчас компилируется лениво, а authoring
остаётся старым Action API; наличие wrapper не закрывает BP-модель и typed lifecycle.
Claims сейчас только target pointer/device и не защищают aggregate/body aliases.
Epoch пока lifetime state UObject, а не полноценная регистрация устройства.

Build.cs и public header границы Core/Runtime не добавили GRIP dependencies. Но
absent/disabled/Game/Shipping упаковочные результаты относятся к прежним срезам:
после новых execution-классов вся матрица не повторялась. GRIP lease fallback/global
provider, min-depth roots, Begin physics conversion, world-singleton/per-view
ограничения по текущему Source сохраняются. План выше закрывает их явно.

Evidence в Saved/DIVE-Implementation-2026-11-20-01a1f4c8/:
audit-boundary-build.log, AuditBoundaryReport/index.json (2 Fail),
Recheck20261122Report/index.json (26 выполнены), recheck-2026-11-22-verification.json,
AuditProbes/DIVEAuditBoundaryTests.cpp. Диагностика добавлялась только в host и после
запуска вынесена из его Source; production Source остался тем же. Host DLL после
диагностической сборки содержит probe tests до следующей сборки; это не выпускной binary.

## Перепроверка целевого выбора 1.1

Версия 1.0 сохранена в [архиве](Archive/Target_1_0_2026-11-20/ARCHITECTURE.md).
Отдельный plugin был выбран из-за переоценки сложности optional UHT. Эксперимент
опроверг этот довод: нейтральный reflected shell компилируется без GRIP и не импортирует
его DLL. Конечное решение — внутренний модуль. Прототип изменяет только копии в Saved;
продукционный модуль затем перенесён и проверен как описано выше. Остальные этапы обязательны.

## Проверенная подготовка и claims — 22.11.2026

Пакет 1Б завершён. Prepare использует зарегистрированный binding/query snapshot,
сохраняет original pick, разрешает DriveTarget/root, PartId и revisions, проверяет
immutable host capabilities, профиль движения и структурные ограничения. Condition
вычисляется один раз за Prepare; базовые display/CanExecute используют этот результат.
Menu/primary/outliner и Submit получают общий Reason; Submit/queued Start повторяют
подготовку. Unbound action и подмена публичных полей PreparedInvocation не дают прав.

RegisterHost сохраняет default Mutate; RegisterHostWithCapabilities явно задаёт права
и InputSource. Повторная регистрация того же owner не повышает права. Focus/Isolate/Admin
требуют подходящую активную session; Physical требует backend capability. MissingRest,
AlreadySeated/AlreadyDemounted, BlockedByHolders, UnsupportedProfile и CapabilityDenied
различаются до Begin. Неподдержанные movable/simulation/weld профили не преобразуются
скрытно через публичный executor; полная переработка controls остаётся 2Б.

UDIVEResourceClaimsSubsystem — отдельный нетикающий world arbiter с weak receipts;
UDIVEWorldRegistrySubsystem остаётся только discovery-индексом. Scope Control защищает
component и canonical body alias; Part добавляет весь compiled aggregate; Device — всю
эпоху устройства и её ресурсы. Custom action по умолчанию Part; stock Press/Rotary/Linear
используют Control. AdditionalResources расширяют набор целыми compiled Parts.
Все ключи приобретаются до hooks одним атомарным шагом; чужой receipt их не снимает.
Update проверяет все заявленные Parts, включая дополнительные; неожиданная projection
mutation завершает execution с TopologyMismatch и требует успешного Rebind.

ReservePart выдаёт обычный host-bound ExecutionHandle без action strategy и публикует
ReservationStarted/Ended. Claim живёт до EndAction/потери host/target; EndAction принимает
явный LeaseLost/LeaseDenied. Поздний End старого handle не затрагивает преемника.
Это готовый pre-grab API; подключение реального GRIP grab/lease ownership — пакет 4.

Execute/BeginInteraction/UpdateInteraction/EndInteraction — protected override hooks,
не BlueprintCallable. Executor вызывает их через закрытый dispatch/одноразовый guard:
UE native event fast path сам по себе обходит ProcessEvent, поэтому один reflection guard
недостаточен. Прямой reflective вызов отказан; native внешний вызов недоступен по C++.
Compiler extension запрещает ручные BP call nodes; Call Parent разрешён внутри того же
override, включая void EventGraph. Action Blueprint не содержит latent/async nodes;
асинхронность координирует host, посылая новые команды. Имена overrides сохранены.
Пользовательские Content assets этим проходом не мигрированы и не сертифицированы cook.

Текущая рабочая копия поверх HEAD 5d66460e2fae86d1fff93ccba8c1d516e24d33f0:
52 tests на isolated host и 52 на KDP, в каждом 51 Success + 1 ожидаемое предупреждение
DIVE.PawnPhysicalDrive.Resolve, 0 Fail/NotRun/skip. Десять DIVE.Claims.* проверяют
aggregate/rollback, настоящий cross-device welded body, capabilities/запрет hooks,
structural reasons/stale Prepare, reservation lifetime, atomic arbiter/GC, дополнительные
ресурсы/scopes, единичный predicate, BP call rejection и Parent/latent compiler rules.
Raw geometry fixtures используют private RuntimeDev helper для native алгоритма;
они не выдаются за end-to-end authority checks. BlueprintCompileReload подтверждает
сохранённые старые K2/typed bindings и CapabilityDenied через настоящий BP VM Submit.

Editor host/KDP и Game Development/Shipping с GRIP on собраны. Game link не содержит
RuntimeDev/Uncooked/Editor; Core/Runtime DLL не импортируют GRIP/ACTS/MESS. Installed UE
host-only DirectShow workaround сохранён только в Saved. Evidence в
Saved/DIVE-Implementation-2026-11-20-01a1f4c8/: before-preparation-claims.zip,
claims-source.zip, claims-verification.json, ClaimsCompleteHostReport/index.json,
ClaimsCompleteKDPReport/index.json и claims-*.log. Архив/SHA связывают Source и проверки;
прежние topology/typed protocol evidence остаются историческими.

Этот 1Б срез исторический; последующий runtime-проход 2Б/3/4 описан ниже.
DIVE целиком не объявлен эталонным до выпускной приёмки 5.

## Runtime-проход controls, Player и GRIP — 22.11.2026

Выполнен единый проход 2Б/3/4 поверх 1Б. Исходная рабочая копия сохранена в
Saved/DIVE-Implementation-2026-11-20-01a1f4c8/before-controls-player-grip.zip.
Source snapshot, native/host fixtures, commands/binaries/reports и границы связывает
controls-player-grip-verification.json; исходники — controls-player-grip-source.zip.
Коммитная основа остаётся 5d66460e2fae86d1fff93ccba8c1d516e24d33f0 + inherited dirty
и этот проход; коммиты/push не выполнялись. Старые 1А/2А/1Б evidence исторические.

### Controls и aggregate state

Begin проверяет кинематический профиль, не меняет mobility, weld, collision/simulation
и не трогает velocity/sleep корпуса. Polar/linear pointer mapping переводит host ray
в актуальный parent/socket frame; baseline зарегистрированного органа не recapture-ится
из изменённой сцены. Native unregistered geometry fixtures остаются отдельным adapter.

Release отсоединяет корни агрегата, сохраняет внутренние attachments и сваривает payload
с physical root. Kinematic offset применяется к корням один раз; Stash скрывает весь
набор world state. Prepare добавляет текущий canonical body owner к compiled ресурсам:
последующий runtime weld не превращает общий body в два независимых control claims.

Installation baseline содержит parent/socket/local pose, collision profile/responses/
object type/enabled, visibility, mobility, auto-weld/simulation/gravity. Install планирует
parent-before-child порядок, применяет весь набор и проверяет проекцию перед commit.
Rollback восстанавливает все poses/profiles, прежние runtime welds и скорости физических
корней; failure не переводит Part в Seated. Успех сбрасывает все member controls/progress.
FDIVEInteractionValue.bHasDomainRange различает endpoints AbsoluteMin/AbsoluteMax и
старый legacy span; новое domain представление 230 [220…240] не использует 230/20.

### LocalPlayer и presenter

UDIVEMonitorSession — LocalPlayerSubsystem. Явный Controller определяет scope; старый
WorldSubsystem — stateless adapter, а не второй state owner. RequestInspection typed
возвращает Queued/Active/Cancelled; lifecycle Start/End обрабатываются после текущего
callback/cleanup, проверяют generation и подавляют причинный feedback loop. Камера
восстанавливается только если её ViewTarget всё ещё принадлежит завершаемой session.
Unregister/EndPlay устройства закрывают его sessions всех локальных игроков.

UDIVEMonitorPresenter — managed UObject DIVE Player, владелец UMG и input restoration.
Widgets добавляются в Player screen; координаты menu/readout учитывают viewport rect.
Хост предоставляет Acquire/ReleaseInputLease; callback фиксируется при выдаче token.
DIVE не угадывает FInputMode. RevokeInputLease запрещает старому owner восстановление
поверх нового UI; possession loss очищает захваченную прежнюю session/Controller.

Isolate использует Controller.HiddenPrimitiveComponents; Stash не меняется cleanup-ом.
Hover static mesh отображается отдельным owner-only компонентом без изменения global
source overlay. Каждый pointer имеет отдельный virtual user. Перед press выполняются
новый ray/custom hit и SimulatePointerMovement; cache не заменяет pick при движении
геометрии под неподвижным курсором. Slate press/release dispatch входит в queued lifecycle: EndSession и смена режима из
OnPressed применяются после обработки Slate reply, а не разрушают pointer внутри него.
Mode/session/target loss освобождает press. Physical
object-query fallback не проходит за блокирующую оболочку.

### GRIP ownership

Module startup не регистрирует глобальный backend. Instanced provider выбирается явно,
с явным GripRigComponent и SlotId на локальном Pawn. Runtime/Core не используют GRIP
типы. Bridge вызывает только публичные Rig/Hand API; transform fallback удалён.
PrepareDrive/BeginDrive/UpdateDrive/EndDrive/TransferDrive используют opaque provider-
bound receipt; новый Begin/handoff не принимает старый handle. Host передаёт свой ray.

Lease приобретается до transform/grab, затем до TryGrab резервируется полный Part.
Denied отказывает без grab. Feed result проверяется, связка Rig/Hand/target зафиксирована.
Внешний Release, simulation/Hand loss и terminal event снимают соответствующий monitor
slot. Lease preemption сама по себе не доказывает прекращение grab: старый driver не
отпускает чужое тело и держит claim до подтверждённого Release. Явный handoff передаёт
reservation без освобождения arbiter receipt; старый End не затрагивает преемника.

Manual rotate не меняет FInputMode и восстанавливает точные cursor/capture значения
своего input token. Visibility leases действуют только на выбранный Rig: старый owner
не раскрывает proxy поверх нового. Shutdown снимает свои subscriptions/prerequisites,
не создавая proxy заново. Cancel не телепортирует физическое тело и сохраняет velocity.
Прямой внешней GRIP-команде в обход reservation гарантии DIVE не приписываются.

### Проверки и оставшаяся приёмка

Полный offscreen DIVE набор с настоящим viewport, новые native cases и real Rig/Hand
host проверены на одном source snapshot; окончательные counts — в verification.json.
Покрыты два цикла Release/Kinematic/Stash, два болта одного binding с fractional turns
и ненулевым pitch, точные lifecycle/value/commit counts, moving parent, mid-apply Install
failure, два local users на разных/одном устройстве, per-view isolation, input broker/
revocation/possession и queued reopen. Реальные UMG кнопки различаются после движения
панели в том же кадре; mode switch доставляет release, catalog primary не исполняется.

Отдельный Saved host с реальными GRIP Rig/Hand проверяет Denied, preemption/Feed,
handoff/старый End/непрерывный Part claim, внешний Release, simulation/Hand removal,
manual rotate и proxy owners на двух Rig. Этот host не выдаётся за пользовательский
Pawn KDP. Game Development/Shipping без dev/editor и optional Editor absent/disabled
повторены; точный перечень и no-GRIP stub/public consumer evidence — verification.json.
Это compile/link и Editor-Cmd runtime, не cook/packaged или real VR.

Следующий обязательный этап — 5. Помимо перечисленного плана, нужно проверить все
пользовательские mesh/material/Blueprint варианты, перенести нужный wiring на явный
provider/Controller и input broker и принять реальные Editor/PIE/device/VR сценарии.
Legacy WorldSubsystem/BP adapters не считаются мигрированным Content. Статический
hover implementation и процедурные fixtures не доказывают поддержку всех skeletal/
material assets проекта. Эталон целиком остаётся незавершённым до этих gates.

## Чистка callbacks и внутреннего состояния — 23.11.2026

Проход поверх завершённого runtime-среза 2Б/3/4; обязательный выпускной этап 5
остаётся открытым. Проверены provider lifecycle/transfer, input broker/presenter,
Slate dispatch, claims/executor, compiled topology/registry и Install/disposition.
В пределах этого прохода исправлено следующее:

- PrepareDrive блокирует рекурсивный Begin из CanBegin callback. End backend не может
  начать пересекающийся drive до завершения cleanup. Update/Transfer повторно сверяют
  receipt после callbacks и не возвращают Active для уже отозванного handle.
- Presenter после Acquire callback сверяет token/revocation; прежний callback Release
  отсоединяется до вызова внешнего кода, поэтому повторный capture сохраняет новый callback.
- RefreshPath защищён тем же dispatch guard, что press/release. OnHovered может закрыть
  сессию; после возврата проверяется generation/target/mode и закрытый widget не получает press.
- Удалены неиспользуемые hover sample cache, previous overlay state и setter прежнего
  глобального overlay, неиспользуемый capture/lock snapshot presenter, повторный Initialize
  provider в BeginPlay и лишние owner queries в методах скрытия managed widgets.

Добавлен native gate DIVE.Session.DriveCallbackOwnership; расширены
InputLeaseAndPossession и реальная UMG fixture WidgetPointerNoPrimary. Итог: host,
installed-disabled и absent — по 61 tests (60 Success + 1 ожидаемое warning), KDP —
60 (59 Success + 1 ожидаемое warning). Fail/NotRun/skip отсутствуют. Warning только
в PawnPhysicalDrive.Resolve — ожидаемое named lookup required. Шесть повторённых
сборок: KDP Editor, три host Editor, host Game Development/Shipping. Core/Runtime
imports, no-GRIP generated code/public consumer и отсутствие dev/editor Game linkage
проверяются вместе с source/report/binary hashes.

Доказательства в Saved/DIVE-Implementation-2026-11-20-01a1f4c8/:
cleanup-verification.json, cleanup-source.zip, verify_cleanup.py. Перед чисткой сохранены
Cleanup-2026-11-23/before-cleanup.zip и prior-evidence.zip. Проход изменил 13 существующих
Source files, не добавлял и не удалял Source files. GRIP source hashes совпадают с
предыдущим подтверждённым срезом; пользовательские binary Content assets не менялись.
Результаты compile/link и Editor-Cmd не закрывают packaged/PIE/VR и остальную приёмку 5.
