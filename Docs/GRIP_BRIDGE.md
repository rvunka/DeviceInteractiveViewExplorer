# GRIP-адаптер DIVE — целевая архитектура

Целевой контракт 1.1, 20.11.2026. Владелец общей архитектуры —
[DIVE ARCHITECTURE](ARCHITECTURE.md).
Runtime-протокол реализован проходом 22.11.2026; механизм, проверенные сценарии и
оставшаяся выпускная приёмка — [IMPLEMENTATION](IMPLEMENTATION.md). Исходные
A07/A08/A16/A17 — исторические основания в [аудите](Audits/Audit_DIVE_DIVEGRIPBridge_2026-11-20.md).
API физики принадлежит [GRIP](../../GraspRigidbodyInertialPhysics/Docs/INTEGRATION.md).

## Упаковка и Build/UHT

Адаптер — Runtime-модуль DIVEGRIPBridge **внутри DeviceInteractiveViewExplorer**.
Отдельный plugin descriptor и отдельная поставка отсутствуют. DIVE имеет Optional,
не включающую GRIP ссылку. Typed GRIP implementation и библиотеки подключаются
только при включённом для target GRIP; нейтральный provider shell остаётся доступен
и возвращает MissingBackend, когда backend выключен/отсутствует.

В public/reflected границе нет GRIP UPROPERTY, struct или superclass. Private compile
definition не меняет UHT-схему. Typed cached Rig/Hand state находится в закрытом
implementation storage с weak references. Public DIVERuntime dependency выражена
явно; GRIPCore/GRIPRuntime — private implementation dependencies. DIVECore/Runtime
не линкуют адаптер/GRIP. Все configuration filters проверяет Build resolver.

Имя модуля и /Script/DIVEGRIPBridge сохраняются. Миграция descriptor/source/release
не переименовывает provider class. Build proof и его границы —
[PACKAGING RECHECK](Audits/Audit_Packaging_Recheck_2026-11-20.md).

## Provider и local lifetime

Автор явно назначает instanced UDIVEGRIPPhysicalDriveProvider на DIVE Player.
StartupModule не назначает глобальный default backend и не переопределяет чужую
регистрацию. Provider Outer=Player; Player вызывает acquire local control/shutdown.
На remote Pawn provider не создаёт слоты/Hands и не подписывается на чужую world session.

Provider имеет явный FComponentReference Rig + SlotId на том же Pawn. Весь drive
использует фиксированную связку Rig/Slot/Hand, проверенную при Prepare. Несколько
Rig без явной ссылки, foreign Hand и смена binding во время drive отказывают.
Поиск первой компоненты по классу/единственной произвольной Hand отсутствует.

Если primitive зарегистрирован в DIVE, Bridge разрешает его через weak world index
и получает Part resource claim. Внешний GRIP-host использует интеграционный entry point,
получающий claim **до** TryGrabFromHit. Наблюдение события уже состоявшегося grab
само по себе не обеспечивает исключение. Прямой обход этого entry point —
несогласованная внешняя мутация, не поддержанный протокол владения. Install не получает
право менять тело, пока другим owner удерживается claim. Смена физического owner
передаёт claim согласованно; прекращение DIVE gesture само по себе не объявляет
тело свободным, если grab перешёл другому driver.

Rig — владелец Hands/слотов. Provider запрашивает свой именованный Dive slot через
публичный Rig API идемпотентно; authored слот не перезаписывается. Default Dive slot
не выполняет gameplay aim/input и не показывает proxy. Provider не удаляет чужие
слоты. Его own temporary state/подписки/lease освобождаются симметрично.
Player Hand не подменяется Dive Hand. Tick order Rig → Player/provider → Hand
устанавливается на конкретную связку и снимается при её release.

## DriveHandle и два владения

Prepare валидирует local owner, Rig/Hand, simulating target, исходный hit/view/ray,
свободность Hand и доступность slot. Begin сначала получает lease; без успеха нет
изменений Hand, grab/capture и тела. Начальная цель вычисляется из переданного host
ray и hold depth, не из повторно угаданной camera.

Opaque DriveHandle адресует provider-bound generation. Соответствующая закрытая
runtime-запись содержит weak Rig/Hand/target, полный opaque FGRIPDriveLease, grab
generation и terminal state; наружу GRIP-типы не выходят. Lease хранится только в
закрытом CPP backend state и передаётся в Feed/Release без реконструкции из SlotId/Token. Трансформ передаётся только через FeedSlotDrive.
Результат проверяется каждый раз. Прямой SetHandWorldTransform как fallback запрещён.
Прежний handle не используется для заново найденной Hand.

**Lease и grab — разные ресурсы.** Provider отслеживает OnGrabStateChanged и свою
generation захвата. Normal End с действующим ownership освобождает только созданный
им grab и свой lease. Commit применяет согласованную throw policy; cancel сохраняет
позу/скорость тела. Cancel не телепортирует физический объект в исходное положение.

При LeaseLost provider прекращает Feed, закрывает DIVE gesture и свои input tokens.
Если slot принадлежит другому driver, Hand/grab не изменяются: передача transform
lease сама по себе не передаёт физический grab. Part reservation удерживается до
подтверждённого внешнего Release либо явного TransferDrive с передачей reservation
и grab generation преемнику. Если lease отсутствует и подтверждено, что Hand всё ещё держит созданный
этим handle grab той же generation/цели, provider освобождает только этот grab.
Неизвестное владение не даёт права вызывать чужой Release/EndManualRotate.
Это обязательная политика handoff, не безусловный поздний EndPawnPhysicalDrive.

Внешний Release, потеря simulation/цели/Rig/Hand публикуют terminal status в host;
session не ждёт дополнительного клика. Повторный End идемпотентен. Подписки и
callback-команды используют тот же защищённый переходный протокол, что executor DIVE.

## Ввод и представление

Host передаёт view/ray/cursor и semantic zoom/manual-rotate команды. Bridge не
биндит клавиши и не подавляет gameplay IMC. Mouse capture/restore согласованы с
presentation lease конкретного Player. Manual rotate не меняет чужую Hand после
потери lease; выход не прыгает на старую screen position нового gesture.

Подавление proxy visuals действует по presentation token только на связанный local
Rig. Восстанавливаются изменения данного owner, без перезаписи более нового владельца.
Teardown не создаёт proxy заново. Скрытие visuals не является способом отменить
ввод или физический grab.

## Приёмка

DIVE с внутренним адаптером проходит clean Editor/Game Development/Shipping
при GRIP absent/on/installed-but-disabled, public API consumer и packaged smoke.
No-GRIP generated code/imports не содержат GRIP references; Physical отказывает
с MissingBackend до побочных эффектов, Interact остаётся рабочим.
Реальные fixtures проверяют local/remote lifetime, повторное подключение слота,
несколько Rig, Acquire refusal, Feed invalidation, successor grab той же Hand,
внешний Release, target loss, possession, mode switch, rotate/capture и teardown.
Fake pawn-drive test не закрывает эту интеграцию.

Проверенный API: PrepareDrive/BeginDrive/UpdateDrive/EndDrive и TransferDrive.
Player использует только typed BeginPhysicalDrive/EndPhysicalDrive и явно назначенный
provider; bool forwarding и поиск произвольного implementor удалены. IDIVEPawnPhysicalDrive
остаётся внутренним reflected SPI provider, а не интерфейсом Player/Pawn. Root удерживает provider активного drive и его handle до terminal result; повторный
Begin отказывает Busy без потери владения. Изменение настроенного provider не
перенаправляет Update/End уже начатого drive. Hosts используют opaque handles. Полная optional/cook/packaged/
VR приёмка выше остаётся требованием, а не утверждением о всех пользовательских assets.
