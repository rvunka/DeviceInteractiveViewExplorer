> Исторический снимок перед введением целевой архитектуры 20.11.2026. Не действующий контракт. Точка входа — [README](../../../README.md).

# Архитектура DIVE

Статус: действующий контракт и отдельно отмеченное описание текущих исходников.
Сверка по файлам — 19.11.2026; запуск UE в этой сверке не выполнялся.
Правила проекта — [Plugin Architecture Principles](../../../../../Docs/Plugin_Architecture_Principles.md).
Авторинг — [QUICKSTART](../../QUICKSTART.md), проверки — [TESTING](../../TESTING.md).

## Модули и границы

- **DIVECore**: типы, запросы целей, Actions/Continuous/Condition, Catalog,
  `IDIVEPawnPhysicalDrive`, геометрия жестов. Зависит от Core/CoreUObject/Engine;
  не является библиотекой без UE. Editor-валидация подключается при editor target.
- **DIVERuntime**: Inspectable, Player, камерная сессия, built-in actions, разборка,
  UI и extension slot физического провайдера. Использует UMG/Slate и инфраструктуру
  SharedPluginUtils; не зависит от ACTS/GRIP/MESS.
- **DIVERuntimeDev** (`DeveloperTool`): opt-in Legacy KBM, smoke-тесты, регистрация
  dump-команд. DIVEUncooked линкуется отсюда только при `Target.bBuildEditor`.
- **DIVEUncooked** (`UncookedOnly`): K2 Action/Value Event nodes, поддержка палитры,
  editor dump. Runtime binding-классы скомпилированных событий остаются в DIVERuntime.
- **DIVEUnrealEditor**: Scan, factories, Details customization, меню редактора.
  Не линкует RuntimeDev.
- **DIVEGRIPBridge**: отдельный sibling-плагин. Его условные зависимости, регистрация
  провайдера и lifecycle описаны в [архитектуре моста](../../../../DIVEGRIPBridge/Docs/ARCHITECTURE.md).

В shipping необходим semantic API Runtime; Legacy снимается из target/дескриптора.
Сборка без RuntimeDev требует отдельного прогона, не подтверждается графом зависимостей.
`CanContainContent=false`: Input Actions, IMC, материалы overlay и устройства — Content проекта.

## Владельцы состояния и время жизни

**Устройство — `UDIVEInspectableComponent`.** Хранит локальные Bindings/Sections,
ссылку на Catalog, настройки pick/камеры и headless continuous-slot. Не тикает само:
headless-хост обязан подавать Update и End. Inspectable `EndPlay` отменяет свой жест.
Обход устройства включает actor-хост и присоединённые actors (`DIVEHierarchy.h`).
Anchors задают PartId и точки камеры, не членство разборки и не группы органов.

**Catalog — шаблон.** При `OnRegister`/смене Catalog создаются transient-копии всех
его действий с Outer=Inspectable; делегаты шаблона на копиях очищаются. Перед
перестройкой связанные session/headless-жесты завершаются, старые копии уничтожаются.
Локальные instanced Actions принадлежат компоненту; чужие private inners при необходимости
копируются для корректного сохранения пакета. Native CDO не засеивается действиями;
на обычном компоненте первоначально создаются редактируемые Focus/Isolate/Admin.

**Экземпляр действия.** Хранит параметры, состояние активного жеста, rest/committed
travel приводов, а у Demount/Threaded — данные возврата Install. Weak-key maps не являются
сохранением разборки на диск. Ссылку на каталожную копию нельзя считать стабильной после
пересборки Catalog. Persist означает сохранение изменений мира между камерными сессиями,
не поддержку save/load или сохранность rest после reconstruction.

**Мир — `UDIVESessionSubsystem`.** Один active camera session на Game/PIE world;
Editor/preview worlds не поддерживаются. Подсистема владеет фокусом/стеком, изоляцией,
контекстным меню и одним session gesture: ContinuousAction либо PawnDrive.
Два слота (сессия и Inspectable) имеют разные lifecycle: `EndSession` не должен
обрывать независимый headless-жест. Это не поддержка двух рук на одном action instance.

**Игрок — `UDIVEPlayerComponent`.** Единственный authored DIVE ActorComponent на
локально управляемом Pawn. Владеет input/presentation и instanced UObject-провайдером,
реализует интерфейс pawn drive как фасад. CameraRig, WidgetInteraction и UI создаются
во время работы; один authored root не означает один runtime UObject/component.
Idle polling local control — 0.15 с; во время presentation Player тикает каждый кадр.
Репликация и независимые камерные сессии нескольких локальных игроков не заявлены.

## Граф действий и идентификаторы

Bindings компонента и копии Catalog образуют упорядоченное объединение, а не заменяют
друг друга. Sections задают группировку и Header меню; порядок — компонент, затем Catalog.
`BindingId` — идентификатор слота внутри этого объединения Inspectable. Непустые дубли
ошибочны; это не глобальный ID устройства. K2 Event фильтрует класс Action и опциональный
BindingId на Inspectable своего actor. Action Event означает успешный Execute/Begin,
Value Event — значения жеста; Begin Threaded не означает завершение откручивания.

`FDIVETargetQuery` сопоставляет ComponentTag, ComponentName, PartId или AnyPrimitive.
Теги не наследуются; PartId определяется ближайшим anchor-предком. ComponentName
сравнивается точно либо через BP-нормализацию, а не через поиск стартового фокуса.
`TargetKey` описывает цель вызова, `BindingId` — слот действия: они невзаимозаменяемы.

Меню объединяет все подходящие Bindings. Primary выбирает наиболее специфичный
исполнимый кандидат: Name > PartId > Tag > Any, при равенстве раньше в массиве.
`CanExecute=false` позволяет перейти к следующему кандидату. Без PrimaryActionIndex
неявным primary становится только единственное continuous-действие Binding, не Instant.
`SelectPrimaryBinding` в Core выполняет только ranking; полный путь —
`Inspectable::TryResolvePrimaryAction`.

`DriveTarget` подменяет Context.Target/TargetKey перед CanExecute и исполнением;
PickTarget/PickHit сохраняют исходный хит. Правила однозначного резолва и примеры —
[разборка и многомешевые органы](../../Design_DeviceDisassembly.md). Контекст не является
проверкой полномочий: хост headless API отвечает за корректные Action/SourceComponent/DeviceHost.

## Исполнение и события

Общий исполнитель — `DIVEActionExecution`: world scope, retarget, CanExecute,
Instant Execute либо Continuous Begin/Update/End. Action помечается активным и
подписывается на значения до Begin, чтобы не потерять начальное значение Press/Drive.
End вызывается до снятия подписки: Press должен отдать 0 и при отмене.

Session-обёртка добавляет свой active-kind, подписку HUD и ignore-next-release для
жеста из меню. Inspectable отдельно передаёт события графу устройства; HUD сессии
не должен получать значения независимого headless-жеста. Каналы нельзя сливать
только из-за совпадения payload.

`Presentation=Session/World/Both` фильтрует строки при сборке меню. Это не ACL и не
универсальная гарантия исполнения без камеры. Focus/Isolate относятся к Session.
Admin Simulate/Delete скрываются в Shipping, но в текущем коде их исполнение также
требует активной сессии, хотя World-меню может показать эти Both-строки.

## Камерная сессия

TryBeginSession находит local PlayerController, завершает прежнюю сессию, строит
semantic registry, сохраняет ViewTarget, создаёт transient CameraRig/WidgetInteraction,
выставляет Interact, выбирает начальный фокус и рассылает lifecycle. Player сохраняет
состояние ввода и показывает chrome, outliner, меню/Value HUD по необходимости.

EndSession закрывает меню, очищает hover, отпускает/уничтожает widget pointer,
отменяет session gesture, снимает изоляцию, возвращает ViewTarget, уничтожает rig и
передаёт завершение Player. Tear-down мира, EndPlay локального Player и потеря local
control вызывают завершение. Восстановление FInputMode приближённое: GameAndUI
предполагается, если до сессии одновременно были включены cursor и click events.

Focus явный: камера движется к primitive, anchor или device root. Zoom масштабируется
с расстоянием; focus primitive учитывает bounds и near clearance. Изоляция затрагивает
устройство, не соседние actors уровня. Текущая защита восстановления hidden-state
проверяет `DIVE.Stash`; она не является общим механизмом rollback всех изменений мира.

## Pick, hover и панели

Interact pick ограничен устройством, учитывает Skip/exclusions, видимые primitives
и collision pick-proxies. Shapes не требуют тега; hidden mesh требует `DIVE.PickProxy`
и коллизию. Приоритет proxy действует среди полученных трассой hits; blocking-shell
перед панелью может не позволить получить дальний hit.

Hover сохраняет прежний overlay mesh и восстанавливает его. Cached sample учитывает
курсор и положение/ориентацию камеры. Отсутствие overlay убирает подсветку, но не
обещает отсутствие трассы: pick используется и для мировых панелей.

Для `UWidgetComponent` Interact primary направляется в временный
`UWidgetInteractionComponent` (`Custom` hit). Catalog primary на таком хите не выполняется.
Press/release должны завершаться при смене режима и teardown. Receive Hardware Input
на панели выключается, чтобы engine hit-tester не забирал viewport focus.

## Ввод и интеграция

Физическая клавиша → IA/IMC в Content проекта → событие Pawn/PC → Player `Handle*`.
Таблица настройки — [QUICKSTART](../../QUICKSTART.md). Legacy KBM — отдельный opt-in
RuntimeDev-компонент, активный во время сессии; Player его не создаёт.
Проект сам подавляет конкурирующий gameplay-ввод ACTS/GRIP через свою политику IMC.

Interact использует граф действий; Physical primary выполняет только pawn grab.
Physical trace может выбирать симулирующие тела мира вне текущего device actor:
это отдельный путь, не Interact pick с фильтром устройства. GRIP остаётся в мосте.
Сессия не подаёт ScreenDelta в pawn drive; provider сам ведёт cursor-pull.

ACTS может вызвать `TryRequestSessionFromActionId(OpenDIVE)` через BP устройства;
другие ActionId игнорируются. DIVE не выполняет автоматическое MESS-подключение.
Standing-VR host/world menu не реализованы этим API автоматически; границы —
[два глагола](../../Design_PhysicalControls_OneState_TwoInputs.md).

## Открытые ограничения

- Разборка/Install: [контракт, расхождения и порядок приёмки](../../Design_DeviceDisassembly.md).
- Headless Admin: до World-инструкторского хоста нужно явно выбрать Session-only
  presentation либо реализовать и проверить независимые операции. Решение не принято;
  не считать World-строку доказательством работающего Admin.
- Жизненный цикл каталога: сохранение rest через reconstruction/save-load не реализовано
  как контракт. Не обещать Install после пересоздания экземпляров действий.
- В source `SetInteractionMode` отменяет gesture при переходе в Interact, но не при
  переходе в Physical. Завершение Interact-жеста при такой смене не гарантировано;
  сценарий включён в TESTING. Документация не объявляет это исправленным.
- Поддержка удаления active device/target, смены possession, повторного открытия,
  packaged и GRIP on/off требует отдельных проверок текущей сборки.

Новые сущности Logical/Assemble, Part Graph и дополнительный слой control assets
не вводятся этой документацией. Исторические предложения не становятся backlog
без отдельного основания и критериев.
