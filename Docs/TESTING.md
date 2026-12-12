# Проверки DIVE

Текущие инструменты — [Tests/Acceptance](../Tests/Acceptance/README.md): source-copy host,
Editor corpus, optional backend matrix, persisted BP/cook/packaged runtime, UI hit-test/DPI,
настоящая Editor PIE и read-only content audit KDP. Filesystem-регрессии runner
запускаются отдельно: `python Tests/Acceptance/test_acceptance.py`. Версия проверенного
кода, результаты матрицы/KDP и оставшиеся проверки ведутся только в
[IMPLEMENTATION](IMPLEMENTATION.md#реализация-продолжения-блока-5--09122026).
Source/наличие теста и прежний PASS не заменяют report соответствующего среза.
Проверка UE5.9 и её ограниченный объём — [IMPLEMENTATION](IMPLEMENTATION.md#проверка-ue-59--12122026).
Изоляция templates задаётся Tests/Acceptance/.ubtignore; PIEStartup проверяет
реальную Editor PIE без зависимости от пользовательского Pawn.

После очистки KDP/Saved 08.12.2026 manifests, отчёты, архивы и Saved-only acceptance
hosts по путям ниже недоступны. Результаты 20–23.11 — исторические сведения;
наличие тестов в Source не подтверждает их новый прогон. Что сохранено в Git и
что нужно восстановить для полной повторной проверки —
[IMPLEMENTATION](IMPLEMENTATION.md#доступность-доказательств--08122026).
Гигиена 23.11 и границы прежних прогонов описаны в
[IMPLEMENTATION](IMPLEMENTATION.md#гигиена-после-блока-5--23112026).

Блок 5 проверяется отдельно от исторических runtime/cleanup-прогонов ниже.
Прежнее расположение утраченных отчётов — `Saved/DIVE-Stage5-2026-11-23-01a1f4c8/` в KDP;
состояние и незакрытые проверки — [IMPLEMENTATION](IMPLEMENTATION.md).
`FormattedKDPReport` включает 63 теста без Fail/NotRun. `EditorPIEReport` проверяет
общий authoring pipeline и настоящую PIE-сессию с проектным Blueprint Pawn:
экземпляр presenter принадлежит Player, input lease приобретается/освобождается,
managed outliner создаётся. Проверка владельца выявила и закрыла ссылку presenter
на CDO при PIE-дублировании; прежний runtime-прогон эту ошибку не исключал.
`DIVEBenchmark.Workloads` требует явного `-DIVEBenchmarkOutput=<absolute-json>`;
результат включает raw samples и counters, а также проверки реализации видимых
строк, ограниченного числа виджетов и прокрутки до последней строки.
`DIVEProject.MigratedPlayerWiring` требует явного
`-DIVEAcceptancePawn=/Game/Project/Blueprints/BP_SimpleCameraCharacter.BP_SimpleCameraCharacter_C`.
Он подаёт реальные key events в Enhanced Input и проверяет фактический GRIP grab.

Этот документ фиксирует текущие проверки/инвентарь исходников. Обязательная приёмка
эталона 1.1 находится в [ARCHITECTURE](ARCHITECTURE.md), статус перехода —
[IMPLEMENTATION](IMPLEMENTATION.md). Внутренний Bridge компилируется нейтральным
без GRIP; текущий stub отказывает Physical-захвату, UHT/imports не требуют GRIP.
Изолированная упаковочная копия прошла четыре сборки —
[PACKAGING RECHECK](Audits/Audit_Packaging_Recheck_2026-11-20.md). Это не выполнение
всей приёмки нового runtime-протокола.

## Исторический runtime-срез после чистки — 23.11.2026

Изолированный GRIP-on host выполняет 61 DIVE test; KDP — 60 общих tests. Absent и
installed-disabled выполняют по 61, заменяя real Rig/Hand case на MissingBackend.
Во всех прогонах один ожидаемый provider ambiguity warning; Fail/NotRun/skip отсутствуют.
После финальных исправлений повторены шесть Editor/Game сборок. Counts, Source/Docs/
reports/binaries hashes и границы — Saved/DIVE-Implementation-2026-11-20-01a1f4c8/
cleanup-verification.json; источник — cleanup-source.zip. Предыдущие доказательства
сохранены в Cleanup-2026-11-23/prior-evidence.zip и относятся к прежним исходникам.
Сценарии чистки и команды запуска описаны в
[IMPLEMENTATION](IMPLEMENTATION.md#чистка-callbacks-и-внутреннего-состояния--23112026)
и в [разделе runtime-прохода](IMPLEMENTATION.md#runtime-проход-controls-player-и-grip--22112026).

Gate DriveCallbackOwnership проверяет повторный Begin из CanBegin/End, отзыв handle
в Update и отмену successor из callback Transfer. InputLeaseAndPossession дополнен
отзывом во время Acquire и повторным capture из Release. Реальная UMG fixture проверяет
EndSession из OnHovered до отправки press; закрытая кнопка не получает OnPressed.

Новые постоянные native gates в DIVEClaimsTests.cpp: AggregateCyclesAndProfiles,
FractionalThreadedCycles, MovingParentLocalFrame, InstallApplyRollback,
PerLocalPlayerOwnership, InputLeaseAndPossession, QueuedReopen. Проверяются все три
Disposition в двух циклах, два болта одного binding, fractional turns/ненулевой pitch,
точные starts/ends/values/commits, runtime welded body aliases, скорость движущегося
корпуса, per-view hidden sets, callback-owner token и local-control loss.

InstallApplyRollback намеренно отказывает второму attachment после применения root;
ожидаемый точный engine warning объявлен в тесте. Проверяются rollback всех poses,
physical weld, velocity, отсутствие state commit и успешный retry. Это не skip и не
успех только preflight. UMG fixture содержит две настоящие кнопки; движение панели и
press в одном кадре должны выбрать другую кнопку. Проверены mode release и capture
cleanup при уничтожении WidgetComponent, без исполнения catalog primary. OnPressed
настоящей кнопки отдельно запрашивает mode change и EndSession: переходы выполняются
после Slate dispatch, capture не остаётся и session можно открыть заново.

Saved host DIVEBridgeAcceptance.cpp использует настоящий GRIP Rig/Hand: typed denial,
manual rotate/capture, выбранный/чужой Rig, visibility owners, handoff/старый End,
непрерывный Part claim, preemption и подтверждённый внешний Release, simulation/Hand loss.
Host-only зависимости GRIP не добавлены в DIVERuntimeDev/Core/Runtime. Для absent/disabled
тот же host компилирует MissingBackend test вместо real backend case. Public consumer
компилируется отдельно от plugin Source; no-GRIP imports/generated code проверяются.

Game Development/Shipping с GRIP on компилируются без RuntimeDev/Uncooked/Editor.
Editor enabled/installed-disabled/absent — отдельные изолированные hosts. Полная
девятиконфигурационная Game optional матрица, cook/packaged, пользовательские карты/BP,
реальные Editor/PIE/VR и benchmarks на 23.11 оставались выпускным блоком 5;
результат продолжения — в начале IMPLEMENTATION. Native Controller
fixtures не создают проектный Pawn и не сертифицируют ACTS/MESS wiring KDP.

## Исторический срез Prepare/claims — 22.11.2026

Host и KDP: по 52 tests, 51 Success + 1 ожидаемое provider ambiguity warning,
0 Fail/NotRun/skip. Editor и Game Development/Shipping с GRIP on собраны без dev/editor
модулей в Game. Source/binaries/reports — claims-verification.json и claims-source.zip
в Saved/DIVE-Implementation-2026-11-20-01a1f4c8/. Механизм и границы —
[IMPLEMENTATION](IMPLEMENTATION.md#проверенная-подготовка-и-claims--22112026).

Восемь native DIVE.Claims tests находятся в
[DIVEClaimsTests.cpp](../Source/DIVERuntimeDev/Private/Tests/DIVEClaimsTests.cpp):
aggregate/failed Begin rollback, настоящий cross-device welded body, capability/reason
и прямые hooks, structural/stale Prepare, reservation lifetime/LeaseLost, atomic set/GC,
Control/Part/Device/AdditionalResources и single predicate evaluation. Ещё два теста
в DIVEUncooked проверяют реальный BP compiler: запрет call nodes, допустимый void
EventGraph Call Parent и запрет latent. BlueprintCompileReload также проверяет
readonly host отказ через BP VM. GeometryTestAccess служит только raw native algorithm
fixtures, не публичным command API. Исходные assertions сохранены.

Полная optional матрица, пользовательские Content BPs/карты, cook/packaged, real GRIP/VR,
полный widget pointer path и benchmarks остаются обязательными gates пакетов 2Б–5.

## Исторический срез registration/topology — 22.11.2026

42 tests на host и 42 на KDP: 41 Success + 1 ожидаемое provider ambiguity warning,
0 Fail/NotRun/skip. Снимок и границы —
[IMPLEMENTATION](IMPLEMENTATION.md#проверенная-регистрация-и-topology--22112026).
Семь новых сценариев DIVE.Topology.* находятся в
[DIVETopologyTests.cpp](../Source/DIVERuntimeDev/Private/Tests/DIVETopologyTests.cpp).
Проверены registration baseline/epochs, explicit roots/overlap/ambiguous drive,
Holders cycles/reverse graph, weak registry/GC, detached rebind, atomic Catalog
replacement с committed state, child-actor component identities, deferred Unregister,
настоящий welded body alias и потеря authored parent. Старые procedural fixtures
теперь явно заканчивают пустой construction lifetime перед authoring; multi-target
Demount fixtures задают Root. Raw geometry tests остаются тестами hooks, не обхода
полного Prepare/claims.

Evidence: Saved/DIVE-Implementation-2026-11-20-01a1f4c8/topology-verification.json,
TopologyCompleteHostReport/index.json и TopologyCompleteKDPReport/index.json.
Проверены свежие Editor host/KDP и Game Development/Shipping с GRIP on без dev/editor
модулей; no-dev installed-engine host workaround описан в IMPLEMENTATION. Ни cook,
ни packaged runtime, ни весь optional absent/on/disabled cross-product этим не приняты.
Сохранён настоящий Blueprint compile/save/fresh-process reload gate пакета 1А.

Далее описан исторический срез протокола до registered topology; его 35 tests
не заменяют текущий Prepare/claims Source snapshot.

## Статус и воспроизводимость

20.11.2026 Bridge перенесён внутрь DIVE; упаковочный срез прошёл Editor Development
absent/on/installed-disabled и public consumer. Это прежний Source: всю optional
Game/Shipping матрицу после execution-изменений не повторяли. Исторические baseline
падения и предыдущие device-state/execution прогоны сохранены в IMPLEMENTATION.
Крупный protocol проход 22.11.2026: final 35 tests — 34 Success + 1 ожидаемое
provider ambiguity warning, 0 Fail/NotRun/skip в host и KDP offscreen worlds.
Актуальные отчёты: TypedProtocolCompleteHostReport, TypedProtocolCompleteKDPReport;
Source и host/binary hashes — typed-protocol-verification.json. Native protocol
проверяет handles/hosts/queue/GC/losses/callbacks, 300-request teardown, cooperative
pump, early/self commit и rebind. BlueprintCompileReload создаёт через UE реальные
Saved packages, проверяет old K2 + typed listeners и opaque structs через BP VM;
в новом процессе проверяет сохранённые данные до настройки fixture.

Editor host/KDPEditor и настоящие Game Development/Shipping с GRIP on собраны;
no-dev link response не содержит RuntimeDev/Uncooked/Editor. Installed UE no-dev
Development требует host-only DirectShow dependency для предсобранного AVIWriter;
подробности и Target overrides — IMPLEMENTATION. Это compile/link, не cook или
packaged запуск. Полная absent/on/installed-disabled матрица этого Source остаётся gate 5.
Blueprint test parent находится в Uncooked и не служит packaged fixture; пользовательские
BPs/карты KDP этим тестом не мигрированы целиком.
NullRHI не проверяет изображение, UI hit-path, input restore, физический GRIP или VR.

Воспроизводимый targeted запуск: `UnrealEditor-Cmd.exe <host.uproject> /Engine/Maps/Entry
-game -NullRHI -unattended -nosplash -nop4 -nosound
-ExecCmds="Automation RunTests DIVE.Execution." -TestExit="Automation Test Queue Empty"
-ReportExportPath=<report>`. Для общего набора заменить фильтр на `DIVE.`.
Для всего набора применять `-RenderOffscreen -ResX=1280 -ResY=720 -ForceRes -windowed`
вместо `-NullRHI`: WidgetPointerNoPrimary требует viewport и не пропускает hit assertion.
Новое покрытие состояния — `DIVE.DeviceState.InstallationLifetime`:
seated Install, два болта, замена action, inverse Holders и отказ при missing parent.
Игровые тесты SessionCallbacks/InstallationLifetime требуют настоящий game world и local Controller:
их отсутствие является Fail, а не успешным skip.

19.11.2026 выполнена документационная сверка исходников, зависимостей, authoring
validation и объявлений тестов. UE, UBT, Automation, cook/packaged и VR в этом
проходе не запускались. Документация не сертифицирует текущие binaries.

Проверенная основа: DIVE `5d66460e2fae86d1fff93ccba8c1d516e24d33f0`,
DIVEGRIPBridge `8110c14c12f8ec98c7578a79ccf0ffe82a264782` **с унаследованными локальными
изменениями Source/Docs и untracked-файлами**. Один HEAD не определяет этот срез.
[Before manifest](../../../Saved/DIVE-Documentation-2026-11-19-01a1f4c8/before-manifest.json)
фиксирует SHA-256 рабочих файлов двух плагинов и исходный Git status;
[результат документационной проверки](../../../Saved/DIVE-Documentation-2026-11-19-01a1f4c8/verification.json)
показывает сохранность кода и проверку ссылок после правок. Эти локальные evidence
не поставляются вместе с отдельным clone плагина; прежние результаты запусков
из Audits относятся к своим срезам и не заменяют новые проверки.

## Editor-валидация

Запустить DIVE Scan Device для actor и Data Validation для Catalog/Inspectable/Player.
Проверяются SectionId/BindingId, actions/primary, camera settings, совпадения query,
PartId/anchors, collision pick shapes, hover, DriveTarget, Holders/Disposition и
Receive Hardware Input на панелях. Это проверка данных, не runtime-приёмка.
Scan/IsDataValid используют общие helpers, но имеют отдельные entry points;
согласованность сообщений проверять на одном наборе fixture, а не предполагать.

Новое покрытие DIVE.Execution.InstanceIsolation: независимые execution/strategy одного
определения, frozen settings/recompile, claims и disabled menu, lifetime при GC,
потеря weak target, foreign executor, отложенный межхостовый End, epoch/sequence,
отказ worker-thread команд. Это ещё не full typed protocol/compiled topology приёмка.

## Automation

Открыть отдельный тестовый host/копию уровня с local Pawn/PlayerController в UE Editor.
В Session Frontend → Automation выбрать `DIVE.`; для live-сценариев использовать PIE.
Console `Automation RunTests DIVE.` запускает тот же префикс в подходящем контексте.
Не выполнять автоматически на пользовательской сцене: fixtures создают actors,
меняют attachment/physics и могут открывать/закрывать камерную сессию.

Объявления находятся в
[DIVESmokeTests.cpp](../Source/DIVERuntimeDev/Private/Tests/DIVESmokeTests.cpp).
Список сверки 19.11.2026 (не отчёт о прохождении):

- Меню и экземпляры: `DIVE.ContextMenu.DefaultBindings`, `DIVE.Actions.BindingResolve`,
  `DIVE.Actions.PrimaryCanExecuteFallback`, `DIVE.Actions.CatalogInstances`,
  `DIVE.Actions.CollectMatchingPrimitives`, `DIVE.Actions.ComponentNameMatch`.
- Мир и headless: `DIVE.Actions.ExecutionWorld`, `DIVE.Actions.HeadlessExecute`,
  `DIVE.Actions.MomentaryPress`.
- Валидация и жесты: `DIVE.Inspectable.IsDataValid`, `DIVE.Player.IsDataValid`,
  `DIVE.Drive.Mapping`, `DIVE.Drive.BuiltInActions`, `DIVE.Drive.DriveTarget`.
- Сессия/интерфейс: `DIVE.PawnPhysicalDrive.Resolve`,
  `DIVE.PawnPhysicalDrive.PhysicalGrabOnly`, `DIVE.Session.Lifecycle`,
  `DIVE.Session.WidgetPointerNoPrimary`.
- Разборка: `DIVE.Disassembly.Phase1a`, `DIVE.Disassembly.Outliner`,
  `DIVE.Disassembly.Install`, `DIVE.QoL.OutlinerRevisionAndStashInstall`.

Исторический набор допускал успешные пропуски без live world/local PC.
WidgetPointerNoPrimary теперь требует hit панели; актуальный полный прогон проверяется
также на отсутствие сообщений skip. Success без чтения отчёта не доказывает сценарий. Commandlet-прогон не закрывает Editor/PIE UI.
PawnPhysicalDrive-тесты используют тестовые implementors и не являются интеграционной
приёмкой реального GRIP provider. Отдельных bridge automation tests в его Source нет.

## Ручные сценарии текущей сборки

Для каждого результата записать source snapshot/HEAD+dirty, UE/target/configuration,
точный host/fixture, способ запуска, сообщения skipped и путь отчёта.

1. **Lifecycle:** begin/end, restart на другом устройстве, EndPlay, потеря/возврат
   possession, teardown; ViewTarget, cursor, capture, look/move flags возвращаются.
2. **Граф:** два устройства с одним Catalog имеют разные action copies; Condition
   блокирует меню и primary; specificity fallback; BindingId/класс фильтруют K2;
   rebuild Catalog завершает связанные gestures без вызовов старых копий.
3. **Жест:** Begin/value/End, отмена, menu-start + ignore release, пределы/детенты,
   повторный grab без расширения диапазона, Press 1/0. Проверить смену Interact ↔
   Physical во время continuous: предыдущий жест должен отменяться.
4. **Pick/UI:** shapes/proxy/exclusions, hidden/Stash, overlay restore, смена view
   при неподвижном курсоре, панель press/drag/release, mode switch и teardown.
   На WidgetComponent не должен исполняться catalog primary.
5. **Разборка:** blocked cover, снятие всех Holders, payload click, leftover independent,
   Stash после Isolate, EndSession без возврата Stash, outliner RMB и Install.
   Несколько болтов, inverse Holders, compiled topology и physics rollback покрыты
   regression fixtures. Пользовательские модели проверять по
   [контракту разборки](Design_DeviceDisassembly.md).
6. **GRIP:** пройти [сценарии моста](GRIP_QUICKSTART.md), включая
   lease refusal/preemption, смену режима и восстановление proxy/cursor.

## Сборка и границы приёмки

Отдельно проверить: DIVE без моста; мост с GRIP и без него; Editor;
реальный Game target Development/Shipping без RuntimeDev; cook и запуск packaged.
Conditional Build.cs/stub по файлам не доказывают успешность этих сборок.
Историческое reflected GRIP-поле устранено при переносе; исходное A16/A17 — в
[аудите 20.11.2026](Audits/Audit_DIVE_DIVEGRIPBridge_2026-11-20.md).
Сборки выполнять последовательно в isolated host, не заменять DLL чужого открытого Editor.

Standing-VR/OpenXR/world menu/haptics — отдельная приёмка будущего хоста, не результат
headless API или мониторной сессии. Производительность без workload и замеров не заявлена.
