# Подключение и проверка DIVEGRIPBridge

Адаптер — внутренний модуль DIVE. Настройка сверена с исходниками 12.12.2026.
GRIP включается проектом явно; отдельный плагин DIVEGRIPBridge не устанавливается.
Runtime-проверки реальных Rig/Hand и границы по версиям UE —
[IMPLEMENTATION](IMPLEMENTATION.md); контракт — [GRIP_BRIDGE](GRIP_BRIDGE.md).

## Настройка Pawn

1. Включить DeviceInteractiveViewExplorer и, для физического backend, GraspRigidbodyInertialPhysics.
2. На local Pawn добавить DIVE Player и настроенный GRIP Rig. Hands создаёт Rig.
3. Явно назначить instanced **DIVE GRIP Physical Drive** в PhysicalDriveProvider.
   Глобальная регистрация/auto-create удалена; старый сериализованный флаг игнорируется.
4. В provider указать **GripRigComponent** на том же Pawn и SlotId (по умолчанию Dive).
   Отсутствующий Dive slot создаётся через публичные AddSlot/EnsureSlots; authored
   slot не перезаписывается. Picker Hand допустим только для той же связки Rig/Slot/Pawn.
5. Несколько Rig требуют явной ссылки. Чужая Hand/Rig, busy Hand и потеря local control
   отказывают до захвата. Proxy visibility затрагивает только выбранный Rig и использует
   ownership leases; чужой Rig не скрывается. Player slot не подменяется произвольной Hand.

Без GRIP нейтральный provider доступен, PrepareDrive/BeginDrive возвращают
MissingBackend до создания slot/Hand/capture. DIVERuntime/Core не линкуют GRIP.
Устройство и input — [QUICKSTART](QUICKSTART.md).

## Проверка захвата

На отдельном тестовом устройстве открыть DIVE session, выбрать Physical, направить
primary на симулирующий primitive, допустимый по GRIP CanGripPrimitive. Удержание
двигает его, zoom-команды меняют hold depth; manual rotate вызывается HandleManualRotate*.
Default Legacy PIE — LMB, колесо и R. Kinematic Rotary/Threaded/Press остаются Interact.

Release после Threaded не создаёт grabbable-маркер. Marker/GRIP policy и collision
авторятся на устройстве. Admin Simulate Physics помогает диагностике, но не заменяет
сценарий разборки или корректную grabbable-конфигурацию.

## Typed API и владение

PrepareDrive(Context) возвращает availability; BeginDrive(Context) выдаёт FDIVEDriveResult
с opaque DriveHandle. UpdateDrive(Handle, Frame) принимает тот же host view/ray;
EndDrive(Handle, Commit) не принимает старый handle после нового Begin/handoff.
Monitorный DIVE Player маршрутизирует эти вызовы, backend не угадывает другой view.
Трансформ записывается только через публичный Rig.FeedSlotDrive с проверкой результата.

До TryGrabFromHit зарегистрированный Part получает reservation executor. При Denied
lease grab не начинается. LeaseLost не даёт старому owner Release чужого grab: claim
держится до подтверждённого OnGrabStateChanged/Release. TransferDrive(Handle, Successor)
передаёт драйв той же Rig/Hand и claim атомарно, возвращая новый handle преемника.
Старый End после handoff отказан. OnDriveEnded закрывает соответствующий monitor gesture.

Cancel сохраняет позу/скорость тела; возврат в seated выполняет отдельный Install.
Manual rotate не меняет FInputMode и восстанавливает точные cursor/capture значения
только своего input token. Tick prerequisites и visibility leases очищаются владельцем.
Прямой вызов GRIP API в обход pre-grab reservation не получает гарантий исключения DIVE.

## Приёмка интеграции

Инструменты и standalone templates находятся в Git DIVE, в
[Tests/Acceptance](../Tests/Acceptance/README.md). В шаблоне с настоящими Rig/Hand
проверяются lease denial/feed/preemption, handoff, защита от старого End, удержание
Part до подтверждённого Release, simulation/Hand loss и чужой Rig. Fake provider
не заменяет проверки реального backend. Шаблон изолирован от UBT потребляющего
проекта через Tests/Acceptance/.ubtignore; marker не переносится в созданный Host.

Результаты полных UE5.8-прогонов и ограниченной UE5.9 Editor/runtime/PIE-проверки,
версии, manifests и остающиеся gates ведутся только в [IMPLEMENTATION](IMPLEMENTATION.md).
Не считать успешный standalone host подтверждением миграции всех пользовательских
Pawn/карт, их input wiring, packaged-сборок другой версии UE или физического VR.
Acceptance fixtures не меняют Content проекта автоматически.

PhysicsActor, игнорирующий Visibility, доступен через object-query fallback только
при отсутствии блокирующей оболочки перед ним. Диагностика — LogDIVE/LogGRIP и
результаты публичного GRIP API; private storage GRIP не читается и не дублируется.
