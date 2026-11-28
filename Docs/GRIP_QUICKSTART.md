# Подключение и проверка DIVEGRIPBridge

Адаптер — внутренний модуль DIVE. GRIP включается проектом явно; исходники GRIP
этим проходом не менялись. Runtime-проверки реальных Rig/Hand и границы —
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

Saved host с настоящими Rig/Hand проверяет Acquire denial, feed/preemption, handoff на
той же Hand, старый End, удержание Part до внешнего Release, simulation/Hand loss,
manual rotate/capture, proxy ownership и чужой Rig. Fake provider не выдаётся за эти gates.
На KDP выполнены общие DIVE runtime tests; пользовательский Pawn/карты и их wiring
не мигрированы этим тестовым host. Полная optional Game matrix, cook/packaged, реальные
VR и Content compatibility остаются пакетом 5. Точные snapshot/report hashes — IMPLEMENTATION.

PhysicsActor, игнорирующий Visibility, доступен через object-query fallback только
при отсутствии блокирующей оболочки перед ним. Диагностика — LogDIVE/LogGRIP и
результаты публичного GRIP API; private storage GRIP не читается и не дублируется.
