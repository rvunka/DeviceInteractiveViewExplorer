# Архитектура и код DIVE / DIVEGRIPBridge — 20.11.2026

После этого аудита по поручению владельца введена
[эталонная архитектура](../ARCHITECTURE.md), сейчас версия 1.1. Она определяет целевые решения;
план приведения и текущий статус — [IMPLEMENTATION](../IMPLEMENTATION.md).
Ниже сохранены датированные наблюдения и рассмотренные варианты. Их формулировки
«альтернатива», «к согласованию» и прежние acceptance не являются действующим планом.
В частности, после отдельной [упаковочной перепроверки](Audit_Packaging_Recheck_2026-11-20.md)
Bridge выбран внутренним модулем с нейтральной no-GRIP границей; Install определён
как seated pose + progress=0; Spec/Execution разделены. Текст старых вариантов ниже
не является альтернативным действующим контрактом.

Статус: датированный статический аудит рабочей копии и предложения. Это не принятый
план миграции, не замена действующим контрактам и не отчёт о запуске UE.
Исходники, конфигурация, assets и binaries в ходе аудита не изменялись.

## Вывод

Каркас модулей и граница DIVE–GRIP разумны. Главная проблема — смешение описания
действия, временного исполнения и состояния устройства, а также незавершённые
переходы состояния вокруг синхронных внешних событий. Разборка/сборка не образует
надёжный повторяемый цикл. Мост не обеспечивает исключительное владение приводом
при конфликте lease. Это существеннее косметического сокращения классов.

Рекомендуется целевая перестройка исполнения и хранения состояния при сохранении
Blueprint authoring, semantic input и отдельного Bridge. Полная перепись всех пяти
модулей, переход на ECS/GAS или замена кинематики общей physics-системой не обоснованы.

## Основа и границы доказательств

HEAD не определяет рабочую копию: у DIVE и моста есть унаследованные modified и
untracked исходники; документация также изменена предыдущим этапом.

- DeviceInteractiveViewExplorer: `5d66460e2fae86d1fff93ccba8c1d516e24d33f0`.
- DIVEGRIPBridge: `8110c14c12f8ec98c7578a79ccf0ffe82a264782`.
- GraspRigidbodyInertialPhysics: `5cdf90f99bac079b64480ecabcdca5242c4d6112`.

Локальный [source manifest](../../../../Saved/DIVE-Architecture-2026-11-20-01a1f4c8/source-manifest.json)
фиксирует hashes и Git status; [ZIP исходников](../../../../Saved/DIVE-Architecture-2026-11-20-01a1f4c8/source-snapshot.zip)
содержит Source/Config/descriptors трёх плагинов. ZIP проверен по manifest.
Эти evidence находятся в KDP Saved и не входят в отдельный clone плагина.
Ссылки, сохранность прежних файлов и отсутствие изменений кода повторно проверены:
[статический verification report](../../../../Saved/DIVE-Architecture-2026-11-20-01a1f4c8/static-verification.json).

Прочитаны build/descriptors, Core Action/Query/Binding/Hierarchy/Mapping,
исполнитель, Inspectable, Session и Ops, Player, built-in drives/disassembly,
outliner/widget routing, K2 binding/palette, Scan/shared validation, automation
fixtures, provider Bridge и реализации lease/grab GRIP. Для A09 проверен исходник
WidgetInteractionComponent локального UE 5.8, указанного в KDP.uproject.
Не заявляется построчная проверка каждого UI-style/editor factory или всего GRIP.

Факты ниже установлены по control/data flow. Последствия описывают конкретные
сценарии, которые следует подтвердить runtime-регрессиями. UE/UBT/Automation/PIE,
cook, packaged и HMD в этом аудите не запускались; runtime PASS и измерений времени
нет. 22 объявления Automation не равны 22 выполненным тестам.

P1 — нарушение владения/состояния или основной цепочки разборки в указанном сценарии;
P2 — ограниченный сценарий, UX или неполная политика. P0 не установлен.
После перепроверки: восемь P1 и девять P2 — это пункты анализа, не число независимых
первопричин. A16/A17 добавлены при повторной проверке. Не все пункты являются
нарушениями уже принятого контракта: среди них есть условные риски и вопросы политики.

## Что в архитектуре оправдано

- **Модули.** Core/Runtime/RuntimeDev/Uncooked/Editor изолируют production, Legacy,
  K2 и editor-зависимости. Core с Engine не обязан быть переносимой библиотекой.
  Деление файлов внутри Runtime не требует новых UBT-модулей.
- **Действия.** UObject/BP-полиморфизм, Conditions и per-device Catalog copies дают
  удобный authoring и исключают совместное изменяемое состояние самого asset.
  От этого не следует, что action instance должен хранить всё состояние деталей.
- **Хосты.** Headless и camera slots должны оставаться независимыми по lifetime.
  Общий исполнитель уже есть; проблема в отсутствии корректного протокола владения.
- **Ввод.** Semantic API, Content проекта и opt-in RuntimeDev — удачная граница.
  Player facade над UObject provider нужен текущему interface resolver.
- **Кинематика.** Rotary/Threaded/Linear с геометрическим жестом и fallback уместны
  для малых панельных органов. Реакция физического корпуса не должна возникать
  случайно из-за выбора универсального grab.
- **Мост.** Отдельный sibling plugin сохраняет независимость DIVE при выключенном
  мосте. Conditional link/stub сам по себе не гарантирует Bridge on/GRIP off: A16.
  Вложенный Bridge-модуль тоже может сохранить границу Runtime; см. перепроверку ниже.
- **Диагностика.** Есть shared validation helpers и переиспользование authoring
  validation из Scan. Утверждение, что Scan/IsDataValid полностью продублированы,
  было бы неверным. Риск — разный orchestration и отсутствие fixture parity.

## Замечания к корректности

### A01 · P1 · Переходы Begin/End не защищены от синхронного повторного входа

[Основной участок кода](<F:/Unreal Engine/Projects/KDP/Saved/DIVE-Implementation-2026-11-20-01a1f4c8/before-source/DeviceInteractiveViewExplorer/Source/DIVERuntime/Private/DIVEActionExecution.cpp:89>)

**По коду.** MarkInteractionActive и Begin вызываются до записи Slot.ActiveAction; NotifyActionExecuted вызывается до установки session active-kind. При завершении EndInteraction вызывается до сброса слота. SessionState становится Inactive только после lifecycle(false). Все эти вызовы могут синхронно вызвать BP/delegate-код.

**Сценарий и следствие.** Обработчик Press Value=1 или Action Event вызывает EndSession: active-kind ещё None, поэтому EndSessionGesture не завершает действие. После возврата Begin дописывает слот уже закрытой сессии. Обратный путь: обработчик Press Value=0 вызывает EndActiveInteraction повторно, пока слот и bInteractionActive ещё установлены; возможна рекурсия. Lifecycle(false) → EndSession аналогично входит в ещё Active-сессию.

**Предложение.** Ввести состояния Starting/Active/Ending, резервирование слота до внешнего кода и generation/handle. Перед End отделять завершаемое исполнение от публичного слота; повторный End должен быть идемпотентным. После каждого внешнего callback проверять актуальность операции. Простого переноса одной строки недостаточно: нужны rollback неуспешного Begin и защита от вложенного нового Begin.

**Приёмка.** BP на Begin закрывает/перезапускает сессию, BP на Released повторно вызывает End, BP на lifecycle(false) вызывает EndSession. Нет рекурсии, воскресшего слота, утечки подписок и оставшегося Press=1.

Связанные участки: [session Begin](<F:/Unreal Engine/Projects/KDP/Saved/DIVE-Implementation-2026-11-20-01a1f4c8/before-source/DeviceInteractiveViewExplorer/Source/DIVERuntime/Private/DIVESessionSubsystem.cpp:612>),
[Press End](<F:/Unreal Engine/Projects/KDP/Saved/DIVE-Implementation-2026-11-20-01a1f4c8/before-source/DeviceInteractiveViewExplorer/Source/DIVERuntime/Private/Actions/DIVEBuiltInActions.cpp:496>).

### A02 · P1 · Два хоста могут занять один экземпляр continuous-действия

[Основной участок кода](<F:/Unreal Engine/Projects/KDP/Saved/DIVE-Implementation-2026-11-20-01a1f4c8/before-source/DeviceInteractiveViewExplorer/Source/DIVECore/Private/DIVEDeviceAction.cpp:100>)

**По коду.** MarkInteractionActive использует ensure(!bInteractionActive), затем без отказа перезаписывает ActiveInteractionContext. Executor проверяет занятость переданного слота, но не владельца самого Action. Session и Inspectable имеют отдельные слоты.

**Сценарий и следствие.** Начать действие через session, затем тот же объект через ExecuteAction headless на том же устройстве. Оба слота считают себя владельцами; контекст, ActiveTarget и сохранённые physics-поля общие. Завершение одним хостом меняет состояние другого. Это не требуется считать поддержкой двух рук: даже неподдерживаемый overlap должен безопасно отказываться.

**Предложение.** Сохранить независимые слоты хостов, но добавить эксклюзивное владение исполнением на уровне Action/ExecutionHandle и проверяемый Busy-result. Для будущего concurrent исполнения выделять отдельный runtime execution, а не снимать ensure.

**Приёмка.** Второй Begin того же instance получает Busy без изменения первого контекста. Разные instances и разные устройства могут работать независимо.

### A03 · P1 · Install теряет корень после штатного detach

[Основной участок кода](<F:/Unreal Engine/Projects/KDP/Saved/DIVE-Implementation-2026-11-20-01a1f4c8/before-source/DeviceInteractiveViewExplorer/Source/DIVERuntime/Private/DIVEDisassembly.cpp:36>)

**По коду.** PickMinDepthRoot отбрасывает Candidates, не имеющие attach-пути к DeviceRoot. ResolveDemountRoot вызывает его и при поиске rest для Install. ApplyDisposition перед этим отсоединяет все primitives агрегата.

**Сценарий и следствие.** Снять единственную крышку через Stash/Kinematic: rest сохранён, но Root больше не находится, Install CanExecute=false и строка может исчезнуть. Если в query остаётся другой присоединённый матч, возможен выбор другого корня. В тесте DIVE.Disassembly.Install есть ожидание возврата крышки, но наличие assertion не доказывает PASS.

**Предложение.** Зафиксировать идентичность узла и состав операции до отсоединения; Install должен разрешаться по записи снятой детали, а не заново угадывать authored root по изменённому attachment.

**Приёмка.** Крышка и каждый payload возвращаются из outliner после Stash/Kinematic/Release; найден тот же узел и тот же rest, включая attached child actor.

### A04 · P1 · Общий Threaded instance теряет rest ранее снятых болтов

[Основной участок кода](<F:/Unreal Engine/Projects/KDP/Saved/DIVE-Implementation-2026-11-20-01a1f4c8/before-source/DeviceInteractiveViewExplorer/Source/DIVERuntime/Private/DIVEDisassembly.cpp:451>)

**По коду.** CaptureInstallRest начинает с OutRest.Reset(). Threaded хранит одну InstallRestByPrimitive map на все цели binding. ResolveInstallRestSource возвращает всю map, ApplyInstall применяет всю map, а не отдельную выбранную операцию.

**Сценарий и следствие.** Binding на тег сорока болтов — штатный способ authoring. Снять болты A и B одним действием: второй Capture удаляет rest A, поэтому вернуть A через Install невозможно. Простое удаление Reset тоже неверно: Install выбранного B тогда начнёт устанавливать весь накопленный набор.

**Предложение.** Хранить записи по логическому Part/операции: root, payload и снимок каждого участника. Install получает одну запись. Состояние возврата должно принадлежать устройству, а не выбранному классу действия.

**Приёмка.** Снять A/B, установить только B, затем A; прежние collision и parents сохранены, остальные снятые узлы не затронуты.

### A05 · P1 · Повторный цикл Threaded → Install не согласован с screw progress

[Основной участок кода](<F:/Unreal Engine/Projects/KDP/Saved/DIVE-Implementation-2026-11-20-01a1f4c8/before-source/DeviceInteractiveViewExplorer/Source/DIVERuntime/Private/Actions/DIVEBuiltInActions.cpp:1218>)

**По коду.** Threaded применяет накопленное вращение/смещение, затем на пороге вызывает ReleaseTarget и CaptureInstallRest. Поэтому Install сохраняет release-позу, а не seated rest из RestStore. При новом Begin SeedPolarFromRest вычисляет turns из смещения и может сразу вызвать ReleaseTarget. Уточнение перепроверки: capture в момент съёма прямо предусмотрен прежним контрактом; release-поза сама по себе не является отклонением от него.

**Сценарий и следствие.** Для defaults Pitch=0.25 см и TurnsToRelease=4 после Install крепёж остаётся на 1 см выдвинутым. При следующем Begin turns снова равны порогу — повторное снятие происходит без нового откручивания. Install smoke использует Pitch=0 и один полный оборот: такая геометрия скрывает смещение; повторный реальный цикл Threaded там заменён прямым Capture/ApplyDisposition.

**Предложение.** Выбрать семантику Install явно: посадить в исходную позу либо вернуть в позу наживления и разрешить обратное закручивание. В первом случае нужен seated rest и сброс screw progress; во втором Begin на пороге не должен немедленно снимать деталь снова. Замена release rest на authored rest — предложение изменения контракта, не единственно правильный bugfix.

**Приёмка.** Ненулевой Pitch, дробный и целый TurnsToRelease, два полных цикла открутить → Install → открутить. После посадки положение и прогресс согласованы.

### A06 · P1 · Обратные зависимости сборки не входят в stock Install

[Основной участок кода](<F:/Unreal Engine/Projects/KDP/Saved/DIVE-Implementation-2026-11-20-01a1f4c8/before-source/DeviceInteractiveViewExplorer/Source/DIVERuntime/Private/Actions/DIVEBuiltInActions.cpp:415>)

**По коду.** CanExecute Install проверяет пользовательский Condition, наличие rest и Demounted; обратного обхода отношения Holds нет. Это открытый разрыв с действующим контрактом разборки, а не обнаруженная новая реализация.

**Сценарий и следствие.** Снять болт, затем крышку; у болта parent может оставаться DeviceRoot. Stock Install разрешает крепёж при снятом удерживаемом узле. Пользовательский Condition способен обойти проблему конкретного устройства, но не реализует общий контракт.

**Предложение.** Компилировать forward/reverse отношения Holders в topology устройства и использовать одну оценку доступности для исполнения, меню и outliner. Исключения вроде наживления одного винта задавать отдельной политикой.

**Приёмка.** Болт нельзя установить в пустоту; после установки требуемого узла разрешено. Проверить несколько удерживаемых узлов и отсутствие ложных блокировок у независимых частей.

### A07 · P1 · Отказ и потеря GRIP lease не останавливают drive

[Основной участок кода](<F:/Unreal Engine/Projects/KDP/Saved/DIVE-Implementation-2026-11-20-01a1f4c8/before-source/DIVEGRIPBridge/Source/DIVEGRIPBridge/Private/DIVEGRIPPhysicalDriveProvider.cpp:505>)

**По коду.** Acquire failure только логируется; Begin продолжает через ApplyHandWorldTransform. При отсутствии token используется прямой Hand setter. При наличии token результат FeedSlotDrive игнорируется. В GRIP Acquire действительно возвращает DeniedByPriority, а Feed — InvalidLease после preemption.

**Сценарий и следствие.** Другой driver владеет Dive slot с достаточным приоритетом: DIVE всё равно может захватить тело и писать трансформ в обход Rig. После higher-priority preemption DIVE продолжает считать grab активным, хотя Feed отклоняется. Нарушение относится к арбитражу и UX, не к сетевой безопасности.

**Предложение.** Begin только после успешного Acquire; Feed failure прекращает запись drive с причиной LeaseLost. Допуск direct Hand без Rig оформлять отдельным явным external mode, а не fallback после отказа арбитража. Lease управляет трансформом Hand, не идентичностью grab: нельзя безусловно вызывать ReleaseGrab при потере token, если successor уже использует ту же руку. Нужны проверяемое владение grab/поколение либо согласованный протокол handoff.

**Приёмка.** DeniedByPriority не меняет руку/тело. Preemption останавливает запись DIVE и освобождает его capture, не освобождает чужой token или захват преемника. Проверить cancel/teardown, смену driver и повторный grab той же Hand.

Контракт проверен также по [реализации GRIP lease](<F:/Unreal Engine/Projects/KDP/Plugins/GraspRigidbodyInertialPhysics/Source/GRIPRuntime/Private/Hand/GRIPRigComponent.cpp:748>).

### A08 · P2 · Внешний Release оставляет незавершённый session gesture

[Основной участок кода](<F:/Unreal Engine/Projects/KDP/Saved/DIVE-Implementation-2026-11-20-01a1f4c8/before-source/DIVEGRIPBridge/Source/DIVEGRIPBridge/Private/DIVEGRIPPhysicalDriveProvider.cpp:47>)

**По коду.** TickDrive при !Hand или !Hand->IsGrabbing() просто возвращает. Session для PawnDrive проверяет существование интерфейсного объекта, но не фактическое состояние grab. У GRIP есть OnGrabStateChanged, который здесь не используется для завершения.

**Сценарий и следствие.** Тело уничтожено, потеряло simulation или отпущено другим путём: GRIP снимает grab, а bDriving, lease/capture и session active-kind ждут нового primary release/exit. Внешне рука уже свободна, но DIVE ещё в режиме жеста.

**Предложение.** Зафиксировать выбранные Rig/Hand/target на Begin; подписаться на окончание grab либо возвращать из TickDrive явный status. Единый End(reason) согласует обе стороны. Не резолвить новую руку для завершения старого захвата.

**Приёмка.** Уничтожение цели, внешний Release и потеря simulation завершают жест без дополнительного клика. Новая цель сразу доступна, lease и input capture освобождены.

### A09 · P2 · Свежий custom hit не гарантирует свежий адресат клика

[Основной участок кода](<F:/Unreal Engine/Projects/KDP/Saved/DIVE-Implementation-2026-11-20-01a1f4c8/before-source/DeviceInteractiveViewExplorer/Source/DIVERuntime/Private/Session/DIVESessionWidgetPointerOps.cpp:114>)

**По коду.** TryPress вызывает SetCustomHitResult и сразу PressPointerKey. В локальном UE 5.8 SetCustomHitResult лишь присваивает поле; PressPointerKey заново определяет widget path только если LastWidgetPath невалиден. Валидный путь и LocalHitLocation могут относиться к предыдущему tick.

**Сценарий и следствие.** Перевести курсор с кнопки/панели A на B и нажать до следующего widget-pointer tick: DIVE трассирует B, но Slate press может уйти по кэшированному пути A. Это условный порядок кадров, а не утверждение, что каждый клик неверен.

**Предложение.** После записи актуального hit синхронно обновить движение/путь pointer перед press, используя публичный API UE; задать согласованный tick-order для обычного hover/drag. Внешний UI callback также учитывать в защите A01.

**Приёмка.** Две реальные кнопки со счётчиками: движение A→B и press в том же кадре вызывает только B; drag/release, смена режима и teardown дают симметричные события.

Основание за пределами плагина: [UE 5.8 PressPointerKey](<F:/Unreal Engine/UE_5.8/Engine/Source/Runtime/UMG/Private/Components/WidgetInteractionComponent.cpp:465>)
и SetCustomHitResult в том же файле, строка 108. Это сверка локального engine source,
а не результат UI-прогона.

### A10 · P2 · Смена Interact → Physical сохраняет Interact-жест

[Основной участок кода](<F:/Unreal Engine/Projects/KDP/Saved/DIVE-Implementation-2026-11-20-01a1f4c8/before-source/DeviceInteractiveViewExplorer/Source/DIVERuntime/Private/DIVESessionSubsystem.cpp:247>)

**По коду.** SetInteractionMode завершает gesture только если NewMode != Physical. При переходе в Physical уже активное continuous-действие остаётся active-kind; Player продолжает его Update, а новый primary сперва завершает прежний жест.

**Сценарий и следствие.** Удерживать Press/Rotary и сменить режим через Tab/chrome: UI уже сообщает Physical, но орган продолжает нажатие/движение. У mode и фактического владельца ввода расходится смысл.

**Предложение.** Любая смена режима завершает несовместимый gesture по явной commit/cancel policy до публикации нового режима. Не оставлять это следствием названия Physical.

**Приёмка.** Обе стороны переключения, menu-latch и held press: Released/End ровно один раз, нет продолжения старого действия в новом режиме.

### A11 · P2 · Уничтожение активного устройства не завершает камерную сессию

[Основной участок кода](<F:/Unreal Engine/Projects/KDP/Saved/DIVE-Implementation-2026-11-20-01a1f4c8/before-source/DeviceInteractiveViewExplorer/Source/DIVERuntime/Private/DIVEInspectableComponent.cpp:74>)

**По коду.** Inspectable EndPlay завершает только свой headless-slot. Session не подписан на окончание lifetime active device/Inspectable; IsSessionActive основан на enum, а Player tick не завершает session при недействительном host. World teardown обработан отдельно и не равен DestroyActor одного устройства.

**Сценарий и следствие.** Удалить/выгрузить активный device actor при продолжающемся мире: камера/chrome и блокировка ввода сохраняются до ручного Exit. При continuous удаление цели также не превращено в однозначный termination result.

**Предложение.** Сессия должна владеть подпиской на lifetime конкретного устройства и завершаться с DeviceLost; дополнительно проверять валидность target/host в исполнении. Не заставлять Inspectable завершать чужую сессию без проверки идентичности.

**Приёмка.** DestroyActor/DestroyComponent/выгрузка устройства завершают только его session; вид, ввод и захваты восстановлены, headless и другие устройства не затронуты.

### A12 · P2 · Кэши hover и outliner не имеют полного договора invalidation

[Основной участок кода](<F:/Unreal Engine/Projects/KDP/Saved/DIVE-Implementation-2026-11-20-01a1f4c8/before-source/DeviceInteractiveViewExplorer/Source/DIVERuntime/Private/Session/DIVESessionPickOps.cpp:61>)

**По коду.** Hover sample включает курсор и camera pose, но не движение цели, viewport/projection или scene revision. Outliner пересобирается по revision Inspectable; внешний detach, изменение tags/bindings и внешние world mutations сами его не увеличивают.

**Сценарий и следствие.** При неподвижных камере/мыши движущаяся панель может сохранить старый hover/custom hit. Внешне снятая деталь остаётся Seated в outliner до другого действия. Клик может пересчитать hit, но это не исправляет stale hover/строки.

**Предложение.** Определить явный DeviceState/Topology invalidation API и вызывать его из всех управляемых изменений. Для внешней динамики — bounded polling или host notification; для pointer учитывать изменения view projection и актуальность цели. Не обещать бесплатное обнаружение любых внешних изменений.

**Приёмка.** Движущаяся панель, смена FOV/viewport, внешний detach/retag обновляют соответствующее представление без движения мыши и без повторного открытия session.

### A13 · P2 · Кинематический Begin необратимо меняет physics-конфигурацию

[Основной участок кода](<F:/Unreal Engine/Projects/KDP/Saved/DIVE-Implementation-2026-11-20-01a1f4c8/before-source/DeviceInteractiveViewExplorer/Source/DIVERuntime/Private/Actions/DIVEBuiltInActions.cpp:527>)

**По коду.** IsolateDrivenPrimitive делает Movable, снимает weld, выключает simulation и ставит QueryOnly. Restore возвращает только bAutoWeld и collision. Mobility, simulating-state и прежний weld не восстанавливаются; bRestoreOnCancel возвращает transform, не весь захваченный state.

**Сценарий и следствие.** Назначить Rotary/Linear на simulating primitive и отменить жест: объект может остаться кинематическим/разваренным. Для заведомо кинематических controls это не проблема; для поддерживаемого simulating host конфигурацию нужно явно ограничить.

**Предложение.** Ввести документированный поддержанный профиль: кинематический дочерний control или явная physics-transition policy. Неподдержанный simulating target отклонять/валидировать; если переход поддерживается, snapshot/restore должен учитывать физические побочные эффекты и порядок reweld.

**Приёмка.** Commit/cancel на kinematic child, welded child и simulating root: либо корректный результат по политике, либо ранний диагностируемый отказ без мутации.

### A14 · P2 · Object-query fallback может захватывать сквозь статическую преграду

[Основной участок кода](<F:/Unreal Engine/Projects/KDP/Saved/DIVE-Implementation-2026-11-20-01a1f4c8/before-source/DeviceInteractiveViewExplorer/Source/DIVERuntime/Private/Session/DIVESessionPhysicalDriveOps.cpp:104>)

**По коду.** После channel trace без simulating hit выполняется object trace по PhysicsBody/WorldDynamic на полную дальность. Статическая WorldStatic-преграда в object query не входит, расстояние её blocking hit не ограничивает fallback.

**Сценарий и следствие.** Стена/корпус блокирует Visibility, за ним симулирующее тело игнорирует Visibility. Первый trace останавливается на стене, второй может выбрать тело за ней. Это конкретная UX-политика occlusion, не универсальное доказательство поведения любой collision-сцены.

**Предложение.** Отдельно определить occlusion policy: ограничить fallback ближайшей допустимой преградой либо применять единый candidate query с явной проверкой видимости. Диагностика должна показывать канал и причину отказа.

**Приёмка.** Тело, игнорирующее Visibility, доступно без преграды и недоступно за блокирующей стеной; разрешённые прозрачные/proxy поверхности обрабатываются по заданной политике.

### A15 · P2 · Domain readout смешивает абсолютное значение и ширину диапазона

[Основной участок кода](<F:/Unreal Engine/Projects/KDP/Saved/DIVE-Implementation-2026-11-20-01a1f4c8/before-source/DeviceInteractiveViewExplorer/Source/DIVERuntime/Private/Actions/DIVEBuiltInActions.cpp:28>)

**По коду.** ApplyDomainReadout пишет Absolute=Lerp(DomainMin,DomainMax,Normalized), а AbsoluteMax=Abs(DomainMax-DomainMin). Formatter выводит Absolute / AbsoluteMax. В payload нет отдельного DomainMin.

**Сценарий и следствие.** Диапазон 220…240 V при середине даёт 230 / 20 V; для отрицательных и обратных диапазонов смысл ещё менее очевиден. Это неверное представление общей настройки readout, даже если нулевой минимум выглядит нормально.

**Предложение.** Разделить current/min/max и вариант отображения либо показывать только current+unit. Normalized оставить координатой механического диапазона. Вынести форматирование из неявных эвристик Unit/Suffix/AbsoluteMax.

**Приёмка.** Нулевой, ненулевой, отрицательный и обратный диапазоны дают однозначное значение и подписи; доменный потребитель не трактует span как верхнюю границу.

## Предлагаемое устройство и цена перехода

### 1. Устройство владеет состоянием, действие описывает операцию

Под Inspectable выделить DeviceRuntimeState: стабильные внутри устройства Part IDs,
исходные attachment/poses, состав агрегатов, Holds/held-by, Disposition/installation
records и state revision. Это может быть один managed UObject/C++ service; не нужен
ActorComponent на каждый mesh. Стабильность runtime-ID не означает готовый save-game:
для сохранений понадобится отдельная схема устойчивых authored IDs и версия данных.

Уточнение перепроверки: отдельный UObject/service и новые authored IDs не обязательны
для первых исправлений. Достаточен per-device набор записей по weak component/root
на текущий lifetime. Альтернатива — корректные per-part records на действии; она тоже
может закрыть несколько ошибок, но сохраняет связь состояния мира с rebuild Catalog.
Перенос владения на устройство рекомендуется ради этого lifetime, а не потому, что
каждую ошибку невозможно исправить локально.

Первый шаг — компилировать существующие query/bindings в snapshot до мутаций мира.
Предлагается отделить authored topology от фактического attachment, но не заставлять
автора сразу создавать новый Part Graph asset вручную. Query остаются authoring API;
ошибки/неоднозначность видны в Scan. Runtime меняет scene graph как результат операции,
а не использует изменённый graph как единственную память о прошлом.

Альтернатива — локальные patches Root/Reset/Install pose. Они быстрее для одного
fixture, но сохраняют зависимость возврата от action instance и конфликты нескольких
частей. Для полного цикла сборки рекомендуется DeviceRuntimeState. Цена — перенос
rest/state, совместимость BP/Catalog, правила динамических частей и invalidation;
выгода проверяется A03–A06 и rebuild/reconstruction, а не числом новых классов.

### 2. Один протокол исполнения, разные владельцы сессий

Исполнитель получает PreparedInvocation: device/part/action, исходный pick, resolved
target, view/ray, binding и revision. Prepare один раз формирует тот же target для
availability, primary/menu и Execute; сейчас menu DisplayState и retarget используют
разные стадии и могут показывать доступность не той цели. Изменение состояния между
меню и кликом всё равно требует повторной проверки revision/условий.

Gesture runtime хранит handle/generation, owner, фазу, last value и причину завершения.
Начало резервирует владение, внешние callbacks не могут воскресить закрытый handle;
End отцепляет ownership до уведомлений и выполняется ровно один раз. Две host slots
не сливаются; executor обеспечивает взаимное исключение одного instance/ресурса.
bool результата заменить на небольшой Result/Reason: Busy, ConditionFailed,
TargetLost, AmbiguousTarget, MissingRest, LeaseDenied/Lost. Меню, лог и host получают
одну причину, а не угадывают false по нескольким логам. Это внутренний DIVE result,
без утечки типов GRIP в Core/Runtime.

Более радикальная альтернатива — immutable Action Spec + отдельный Execution UObject
на жест. Это чисто разделяет настройки и mutable state, упрощает два хоста/две руки,
но меняет BP inheritance/events/Outer и требует миграции. Рекомендация сейчас —
владение handle и перенос долговечного state прежде полного Spec/Execution split.
Полный split имеет смысл при принятом concurrent/VR-сценарии либо если регрессии
не удаётся закрыть без конфликтов mutable BP state. Не создавать UObject на каждый tick.

### 3. Player — фасад, монитор — адаптер представления

Player может оставаться единственным authored root, но UI/input capture/restore
выделить в managed monitor presenter. Session хранит camera/navigation, не детали
электрической модели или rest крепежа. Ops-файлы полезны для навигации, но friend-доступ
ко всем полям не создаёт независимых инвариантов; выделять службы по владению,
а не по количеству строк.

View/ray и input-policy передаёт host. Это убирает скрытое чтение session camera из
headless context и согласует menu/execute/gesture. Restore FInputMode сейчас эвристический;
точную политику корректнее возвращать token/callback хосту, который её устанавливал,
чем угадывать UIOnly/GameAndUI по cursor/click flags. Цена — небольшой host contract
и миграция wiring. Проверка — вложенный project menu, cancel, possession и teardown.

WorldSubsystem с одной сессией допустим для текущего monitor deployment. Перенос
в LocalPlayerSubsystem нужен только при принятом split-screen/нескольких local users;
это не предлагается как обязательная переделка сегодня. Сетевой authority/save-game
также требуют отдельных требований, а не автоматически добавленного replication слоя.

### 4. Мост — связанное владение Rig/Hand/lease/grab

Resolve выполняется при начале и возвращает проверенную связку Rig/Slot/Hand/owner.
N>1 Rig без явного выбора — отказ. FComponentReference одной руки не выбирает Rig;
сейчас auto-create и lease берут первый Rig по классу. Связку хранить на время жеста,
завершать именно её. Любые Acquire/Feed/target-loss failures ведут в единый End(reason).
OnGrabStateChanged либо polling status согласуют завершение с DIVE.

Initialize провайдера сейчас выполняется до local-control guards Player: создаёт
слот/подписки на всех Pawn и реагирует на world session. Наличие неиспользуемого
IsLocallyControlledOwner не является защитой. Нужны явные local acquire/release
hooks с симметричным cleanup; remote/multi-Pawn приёмка отдельно.

Глобальный provider class registry приемлем при одном статически загружаемом bridge.
Для нескольких backend/hot unload нужен registration handle, type/lifetime validation
и запрет удаления чужой регистрации. Альтернатива — явный provider class в настройках
хоста. Сейчас не требуется строить универсальный plugin registry ради одного backend.

## Эффективность без выдуманных измерений

CollectPrimitivesMatchingQuery[Unfiltered] каждый раз перестраивает semantic registry
и обходит device primitives; ResolveSemanticPartId сравнивает anchors/attach depth.
CollectIndependent, Holders, root resolution и BuildOutlinerRows вызывают эти пути
повторно. Условно Q запросов по P primitives, A anchors и depth H дают часть работы
порядка O(Q·P·A·H), плюс обходы actor tree, сортировки и AddUnique. Это оценка по циклам,
не timing и не утверждение, что весь алгоритм всегда имеет такую сложность.

Первый безопасный выигрыш — один operation snapshot с готовыми query matches,
component→PartId и independent set для menu/disassembly/Scan. Он устраняет повторные
обходы внутри операции и не требует постоянного cache invalidation. Следующий вариант —
compiled indexes name/tag/part + revision; применять при измеренном повторении работы.
Invalidation: OnRegister/reconstruction, catalog/binding/query/tag/anchor/hierarchy
changes и явно заявленные external world mutations. Physics-позы не должны каждый
кадр перекомпилировать неизменную authored topology.

Уже есть полезные ограничения стоимости: CameraRig tick включается для blend,
Player idle polling 0.15 с, outliner revision cache и общий pick cache для панелей.
Не заменять их безусловным every-frame rebuild. Sync proxy flags моста при активной
сессии перечисляет руки каждый tick ради поздних изменений: event-driven обновление
возможно, но при двух руках выигрыш не доказан и ниже по приоритету, чем корректность.

Замерять отдельно: menu-open latency, outliner rebuild, query counts/allocations,
active/idle CPU и pointer trace. Workload: 10/100/1000 primitives, разные A/Q/depth,
частота мутаций, одна и несколько активных систем. Фиксировать машину, UE/target,
frame time и p95 события. Ни допустимый масштаб, ни ускорение в процентах не заявлены.

## Удобство authoring и API

- Сохранить Catalog/Bindings и K2 events. Вместо скрытой геометрической эвристики
  показывать Preview: resolved target, root/payload, holders/held-by, effective primary,
  reason unavailable. Это уменьшает пробные клики и ошибки при десятках деталей.
- Query ComponentName по всему дереву child actors может быть неоднозначен, имена
  components не глобальны. Для persistent part identity нужен ID scope устройства;
  не подменять его FName меша, world pointer либо BindingId.
- Fallback specificity и order разумны, если валидатор показывает конфликты.
  Overlap разных operations не исправляется бездумным объединением каталогов.
- GetDisplayState может повторно вызывать Condition через CanExecute/Evaluate.
  Требовать side-effect-free predicates; вычислять Availability один раз на
  PreparedInvocation, не кэшировать доменные условия между изменениями устройства.
- Поля одного огромного Context смешивают hit/view/device/slot. Typed prepared context
  и отдельные Begin/Update/End payloads должны уменьшить число невалидных сочетаний;
  нельзя просто убрать PickTarget: Focus/Isolate и retarget имеют разный смысл.
- Принципы §8 требуют единого маршрута deployment и semantic IA mapping; README,
  ARCHITECTURE/QUICKSTART/TESTING уже дают его. Готовность runtime не следует из
  соответствия структуры документации. Bridge picker ToolTip о «required при N>1 Hands»
  стоит согласовать со slot-first настройкой; это отдельная маленькая UX-правка.

## Предлагаемый порядок работ и критерии

Это предложение к согласованию, не поручение другим агентам и не утверждённые сроки.

1. **Жизненный цикл.** Закрыть A01/A02/A10/A11; добавить регрессии со синхронными
   callbacks, двойным Begin, повторным End, device loss и сменой режима.
2. **Детали/сборка.** Ввести device-owned records и compiled initial topology;
   закрыть A03–A06 одной согласованной моделью. Приёмка — несколько болтов, крышка
   с payload, два цикла, ненулевой pitch, обратные Holds и явная политика rebuild.
3. **Мост.** Strict lease, фиксированная связка, external release и local-control;
   закрыть A07/A08 и multi-Rig resolve. Проверить реальный GRIP, не fake implementor.
4. **Представление/контракты.** A09/A12–A15, единый prepared context, result reasons,
   согласованный input restore. Реальные widgets и collision fixtures обязательны.
5. **Сборка/замеры.** Последовательно isolated Editor, Game Development/Shipping
   без RuntimeDev, GRIP on/off, cook/packaged smoke. Только затем performance work
   по измеренному bottleneck. При изменениях BP API — compile/reload/redirect checks.

Тесты должны проверять поведение: состояние мира/события/владение, не повторять код.
Live-fixtures обязаны различать Executed/Skipped: true после skip не может закрыть
приёмку. Для A09 нужны две кнопки и фактический OnClicked, а не только проверка,
что catalog primary не исполнился. Для A05 — defaults с pitch, не только полный
оборот без перемещения. Для lease — конкурирующий реальный Rig driver.

## Отклонённые для текущего объёма радикальные варианты

- **Полная перепись на ECS/GAS.** Не установлена проблема, которую они решат лучше
  device state + execution protocol. Цена BP/asset migration значительна, а ошибки
  ownership/порядка callbacks могут остаться при любом framework.
- **Один физический grab для всех органов.** Меняет semantics и устойчивость панелей;
  допустим как отдельная политика физического прибора, не универсальная замена.
- **Один mega-plugin DIVE+GRIP+ACTS.** Ухудшает самостоятельное подключение и нарушает
  принятый контракт композиции. Узкий bridge уже решает границу зависимостей.
- **Новый authored Part Asset на каждую деталь немедленно.** Увеличивает authoring cost
  до подтверждения потребности. Сначала transient topology из существующих bindings;
  отдельный graph asset — при повторяемых семействах/альтернативных зависимостях,
  которые query authoring не выражает удобно.

Радикальность полезна в смене владельца состояния и протокола исполнения.
Количество удалённых строк и смена framework сами по себе критериями качества не служат.

## Повторная проверка суждений и размещения моста — 20.11.2026

Повторно проверены все A01–A15 с поиском существующей защиты/контрпримеров.
Ветка исходников не менялась относительно source snapshot. Новые clean UHT/build/PIE
не запускались. Существующий generated code рассматривается как дополнительное
свидетельство формы reflection, а не как новая успешно/неуспешно собранная конфигурация.

Сохранены выводы A01–A04, A07–A09, A11, A15 по конкретным цепочкам вызовов.
Уточнения к прежнему обобщению:

- **A05:** захват rest в момент съёма соответствует исходному контракту. Разрыв —
  повторный цикл с ненулевым Pitch и немедленным re-release. Seated-rest — один
  вариант решения; возвращение в позу наживления с обратным ходом тоже возможно.
- **A06:** неполнота требуемого порядка сборки, а не доказательство, что любые
  приложения обязаны использовать одну автоматическую политику.
- **A10/A12–A14:** подтверждены механизмы и условные последствия. Универсальные
  правила отмены при mode switch, внешних world mutations, physics restore и
  occlusion ещё требуют явного договора. При ограниченном кинематическом/static
  deployment часть этих рисков не проявляется. Называть все 15 пунктов безусловными
  воспроизведёнными дефектами было бы неверно.
- **A07:** остановить запись после потери lease необходимо; автоматически отпустить
  Hand без проверки владения grab опасно для преемника. Lease и grab — разные ресурсы.
- **Предлагаемая архитектура:** device-owned records оправданы lifetime состояния,
  но отдельный новый UObject, authored Part IDs и полное Spec/Execution-разделение
  не являются обязательными условиями первых исправлений. Статический анализ не
  доказал, что аккуратное локальное исправление невозможно.

При перепроверке добавлены два пропущенных вопроса сборочной границы:

### A16 · P1 · Отражаемое GRIP-поле обходит условный stub

[Основной участок кода](<F:/Unreal Engine/Projects/KDP/Saved/DIVE-Implementation-2026-11-20-01a1f4c8/before-source/DIVEGRIPBridge/Source/DIVEGRIPBridge/Public/DIVEGRIPPhysicalDriveProvider.h:88>)

**По коду.** CachedRigComponent объявлен UPROPERTY TObjectPtr<UGRIPRigComponent> вне условной компиляции. В имеющемся UHT gen.cpp есть безусловные GRIPRUNTIME_API Z_Construct_UClass_UGRIPRigComponent и ссылка из FObjectPropertyParams. Условный Build.cs/.cpp не устраняют эту reflection-зависимость.

**Сценарий и следствие.** Bridge включён, GRIP отсутствует/исключён из target: публичное reflected описание по-прежнему требует тип GRIP. Это статически установленная скрытая зависимость и вероятный блокер UHT/link, а не результат нового failed build. DIVE с полностью выключенным Bridge этим не затрагивается.

**Предложение.** Убрать GRIP-тип из всегда отражаемой границы: нейтральный/weak UObject handle с typed resolve только внутри GRIP-реализации либо отдельное действительно исключаемое implementation module. Не оборачивать UPROPERTY произвольным #if без проверки ограничений UHT. Проверить macros, generated code и линковку.

**Приёмка.** Чистый isolated target с Bridge on/GRIP absent и с GRIP installed-but-disabled проходит UHT/compile/link и запускает stub; GRIP on работает. В no-GRIP generated code нет ссылок на GRIP classes.


### A17 · P2 · Public header моста раскрывает private dependency DIVERuntime

[Основной участок кода](<F:/Unreal Engine/Projects/KDP/Saved/DIVE-Implementation-2026-11-20-01a1f4c8/before-source/DIVEGRIPBridge/Source/DIVEGRIPBridge/DIVEGRIPBridge.Build.cs:22>)

**По коду.** DIVEGRIPPhysicalDriveProvider.h в Public включает DIVEPawnPhysicalDriveProvider.h и наследуется от класса DIVERuntime, но DIVERuntime указан только в PrivateDependencyModuleNames.

**Сценарий и следствие.** Внешний модуль включает публичный provider header, объявив зависимость на Bridge: необходимая публичная compile/include-зависимость не выражена транзитивно. Текущие потребители с собственной зависимостью на DIVERuntime могут скрывать дефект; отказ конкретной внешней сборки не воспроизведён.

**Предложение.** Либо объявить DIVERuntime Public dependency, либо сделать provider implementation private и оставить наружу нейтральную регистрацию/factory. Выбор зависит от обещания авторить C++ subclasses провайдера.

**Приёмка.** Минимальный consumer с Bridge dependency компилирует его public API без дополнительных неописанных include/dependency; собственная сборка моста и GRIP on/off остаются корректными.

Для A16 сохранена [копия существующего UHT gen.cpp](../../../../Saved/DIVE-Architecture-2026-11-20-01a1f4c8/existing-uht-gen.cpp.txt),
строки 22/240. Источник, hashes и статус «не регенерировалось» —
[recheck evidence](../../../../Saved/DIVE-Architecture-2026-11-20-01a1f4c8/recheck-evidence.json).
Это исправляет прежнее недостаточно полное рассмотрение optional boundary.

### Должен ли DIVEGRIPBridge находиться внутри DIVE

Нужно различать объединение репозитория/релиза, включение отдельного модуля в один
.uplugin и перенос GRIP-зависимостей прямо в DIVERuntime. Это три разных решения.
Моё прежнее отрицание mega-plugin DIVE+GRIP+ACTS не является доводом против
вложенного Bridge-модуля: его граница может остаться такой же самостоятельной.

**Отдельный плагин — рекомендуемая упаковка при текущем контракте.** DIVE нужен
сам по себе; GRIP backend явно подключается/отключается независимо. UE предоставляет
для этого обычный plugin boundary; отдельный Bridge можно целиком исключить из
target вместе с его UHT-описанием. Это целевой выбор для такого контракта, а не
обещание неопределённой будущей переделки. A16 показывает, что отдельно включённый
Bridge со stub всё равно нуждается в исправлении; само число .uplugin не гарантирует
чистую optionality.

**Вложенный Runtime-модуль DIVEGRIPBridge — допустимая альтернатива.** Он сокращает
число устанавливаемых/включаемых plugins и позволяет выпускать DIVE+адаптер атомарно.
На UObject/tick/runtime-алгоритмах простое перемещение файлов ничего не улучшает.
Цена — доказанная условная сборка/reflection/staging/load и управление provider при
отсутствующем GRIP; сохранять GRIP-free DIVECore/DIVERuntime обязательно.

Нельзя ограничиться переносом папки Source и Optional=true. В локальном UE 5.8
ModuleDescriptor не имеет PluginAllowList/WhitelistPlugins: он фильтрует platforms,
targets/configurations и host type. Термин из принципов проекта — не готовый JSON
ключ, который можно просто добавить. Нужен конкретный проверенный UBT-механизм
либо GRIP-free reflected shell со stub и conditional implementation/link.
Последний вариант компилирует shell и без GRIP, поэтому буквальное требование §7
«модуль компилируется только при включённом целевом плагине» потребует согласованного
уточнения. Правила автоматически этим аудитом не изменяются.

Основание: [ModuleDescriptor UE 5.8](<F:/Unreal Engine/UE_5.8/Engine/Source/Programs/UnrealBuildTool/Configuration/Descriptors/ModuleDescriptor.cs:677>)
и [принципы проекта, §7](../../../../Docs/Plugin_Architecture_Principles.md).
Копия прочитанного engine descriptor находится рядом с recheck evidence.

**GRIP напрямую в DIVERuntime — не рекомендуется.** Это делает независимый модальный
осмотр зависимым от физического backend и меняет принятый контракт. Основание для
такого изменения возникнет, только если владелец прямо откажется от standalone DIVE
и выберет единый обязательный продукт с GRIP. Просто уменьшить число plugins —
недостаточная причина.

**Провайдер в game module проекта — не рекомендуется.** Текущие принципы запрещают
делать game module точкой C++-интеграции gameplay plugins. Отдельный project integration
plugin допустим для специфичной политики хоста, но для общего адаптера повторяет
нынешнюю роль Bridge и не улучшает переиспользование.

**Репозиторий/поставка.** Если текущая боль — два Git-репозитория и рассинхрон версий,
можно объединить source/release management, сохранив два .uplugin. Это даёт атомарные
изменения без усложнения optional UHT. Перенос истории/локальных правок — отдельная
работа, этим анализом он не выполняется. Удалять старую script identity также не нужно:
при сохранённом module/class name перенос .uplugin сам по себе не переименовывает
/Script/DIVEGRIPBridge; совместимость и staging всё равно проверяются отдельно.

**Повод пересмотреть выбор в пользу вложенного модуля:** принято требование поставлять
DIVE с единой точкой включения, а независимое отключение Bridge не нужно; при этом
GRIP-free сборка всего DIVE подтверждена. До такого требования выигрыш одного toggle
не перевешивает простой явный optional boundary. Это не ограничение на совместную
разработку и выпуск двух plugins.
