> Исторический снимок до упорядочения документации 19.11.2026. Не действующий контракт и не очередь работ.
> Оригинал без правок сохранён в before evidence; здесь исправлены только относительные Markdown-пути.
> Действующие документы: [README](../../../README.md).

# Разборка, сборка и многомешевые органы в DIVE

> **Дата:** 2026-09-22 · **Ревизия 3.4** (outliner = Holders-дерево + секция «Свободные»; не дамп всех примитивов).  
> **Статус:** архитектура, с которой работаем. Runtime 1a/1b/2/3 в плагине (Condition, Demount, Disposition, Drive Target, outliner, Install).  
> **Rev 3** — исход / Disposition / outliner / Drive Target. **3.1** — Holders, independent, Isolate↔Stash, сиблинги Drive Target. **3.2** — агрегат Demount. **3.3** — попытка attach-дампа (отменена). **3.4** — членство independent; дерево = Holders; «Свободные» = несвязанные + Demounted/Stash.  
> **Rev 1** (Part Graph как дом Holds) отвергнута: второй membership рядом с Catalog.  
> **Related:** [`ARCHITECTURE.md`](../../ARCHITECTURE.md), [`QUICKSTART.md`](../../QUICKSTART.md) §1, [`Additional/DeviceInteractionModel.md`](Additional/DeviceInteractionModel.md), [`Design_PhysicalControls_OneState_TwoInputs.md`](Design_PhysicalControls_OneState_TwoInputs.md).

---

## 0. Вердикт

| Делать | Не делать |
|--------|-----------|
| Delete / Isolate ≠ разборка | Режим `Assemble` и подмена Catalog |
| Holds = Condition query, не attach | Наследование тегов / `public`/`protected`/`private` по иерархии |
| Статус из мира (attach parent) | «Снято» = только HiddenInGame (без detach) |
| Catalog = членство жестов | Якорь как группиратор органов |
| Disposition на **инстансе** Threaded и Demount | Глобальная политика сессии / поле на меше |
| Stash (detach + скрыть) для щита на мониторе | Destroy как ученический съём |
| Outliner = independent + Holders + «Свободные» | Копия SM/Components; гейт без узлов |
| Drive Target на действии (кто движется) | ControlGroup / новый Match Mode в фазе 1 |
| Два глагола без изменений | Авто-спавн GRIP-маркера; MESS unplug в Demount |

Гибкости хватает на ТО «все крепежи, потом узел» и на тумблер из гнезда+палки. Не на CSP-пазл и не на наследование Actions как у классов C++.

---

## 1. Зачем это не Delete Mesh и не Isolate

`UDIVEDeleteMeshAction` — админский `DestroyComponent()` в сессии. Shipping прячет строку. Это не разборка.

| Delete Mesh | Isolate | Нужная разборка |
|-------------|---------|-----------------|
| Компонент уничтожен | Жив, `HiddenInGame` | Жив: вернуть / список / Inspect |
| Нет порядка | Мир не меняется | Пока крепеж Seated — узел Blocked |
| Нет агрегата | Временно | Payload едет с узлом, крепеж — нет |
| Некуда сажать | Снятие не произошло | Rest + Install (фаза 3) |

Threaded сегодня ближе: порог витков → `DetachFromComponent` + **хардкод** `SetSimulatePhysics(true)`. Не хватает порядка (Condition), съёма агрегата без Destroy и **выбора исхода** (не всегда физика).

---

## 2. Ядро разборки

Два отношения. Их нельзя склеить в иерархию BP и нельзя вывести из наследования тегов.

| Отношение | Вопрос | Откуда | Пример |
|-----------|--------|--------|--------|
| **Holds / RequiresReleased** | Что снять, прежде чем этот узел можно демонтировать? | Query на Condition инстанса Demount (`FDIVETargetQuery`) | Cover.Demount.Condition.Holders = Tag `DIVE.Bolt` |
| **ComesWith** | Что уезжает вместе с узлом? | **Дефолт:** (1) attach-потомки корня минус independent; (2) прочие матчи **того же** Demount Binding (payload, в т.ч. сиблинги) | Прокладка — ребёнок; второй меш крышки с тем же тегом — payload |

**Independent** (фаза 1) — не флаг на меше и **не** «каждый примитив, который матчит Demount». Иначе два меша одной крышки с одним тегом оба станут корнями и не поедут друг с другом.

Считать independent:

- каждый матч Binding с **Threaded** (и позже Install крепежа);
- каждый матч любого `Holders`-query;
- **один корень на Demount-Binding**: среди матчей этого Binding — примитив с минимальной attach-глубиной от корня устройства (`GetAttachDepthToAncestor` к `DeviceHost->GetRootComponent()`). Остальные матчи того же query — **payload этого корня**, не свои узлы. Ничья на минимальной глубине: один корень (стабильно по имени), остальные payload. Scan warning, если несколько min-depth матчей **не** имеют общего attach-parent (два узла с одним тегом).

Пик / RMB по **любому** матчу Binding резолвится в этот корень. Иначе второй меш крышки не independent → `CanExecute` врёт, строка меню мертва.

Focus / Isolate / Admin / AnyPrimitive / панельные Rotary-Press / Instant-тумблеры **не** входят. Scan: Threaded или Demount на `AnyPrimitive` — ошибка (иначе independent станет всем устройством).

**Drive Target не задаёт агрегат Demount.** Кто отцепляется — §3. Кто крутится у тумблера — отдельное поле (§10).

**Статус — мир.** Не `TSet` «снято в DIVE». Не Simulate = разборка.

| Статус | Вывод |
|--------|--------|
| **Seated** | У корня есть attach-parent, и этот parent ещё в иерархии устройства (`ForEachDeviceActor`) |
| **Demounted** | Parent пуст **или** parent не на устройстве (стол / инвентарь хоста) |
| **Blocked** | Seated, и хотя бы один примитив из Holders этой цели ещё Seated |

Следствия:

- Любой отрыв корня (Threaded, Demount, ручной detach) обновляет статус.
- `EndSession` **не** собирает устройство обратно (Persist).
- Headless читает тот же статус без outliner.
- Holds не блокирует GRIP. На Seated-узле нет grabbable — правило двух глаголов, не новый код DIVE.

**Хранилище на устройстве не аттачить.** Если гайку приаттачить к well-компоненту на том же BP, parent снова «на устройстве» → ложный **Seated**, Holders врут, «Свободные» теряют снятый крепёж. Фаза 1: полка = **пустой parent** + поза ячейки и/или `HiddenInGame`. Аттач к well — только после явного исключения park-слота в правиле Seated (не сейчас).

Инвентарь игрока — хост. Parent не на устройстве → уже Demounted.

---

## 3. Иерархия BP

Attach — удобство художника, не порядок ТО и **не** членство Action. Болты-дети крышки — нормально.

```text
Demount(пик):
  корень = ResolveDemountRoot(Binding.Targets, пик)   // min-depth; пик может быть payload
  отказать, если Holders(корень) содержат Seated
  leftover independent в поддереве корня:
      AttachToComponent(parent корня или root устройства, KeepWorld)
      // только Detach → parent пуст → ложный Demounted, Holders «открыты»
      // без репарента в UE дети едут с крышкой
  агрегат = корень
           + CollectAttachedPrimitives(корень) минус independent
           + прочие матчи того же Binding (payload-сиблинги)
  Disposition на весь агрегат
```

`CollectAttachedPrimitives` уже есть в `DIVEHierarchy.h` — сиблингов крышки он **не** видит. Их забирает тот же Binding query. Не звать `CollectPrimitivesMatchingQuery` (режет Hidden/Skip).

Не вводить наследование тегов вниз по attach и не вводить `public` / `protected` / `private` на мешах. Это второй каталог членства. Дефолт «дети наследуют тег крышки» ломает ТО (пик болта получает Demount крышки). Исключения `private` на каждом крепеже дороже, чем тег на группе.

`UDIVEAnchorComponent` — **точка камеры** (`PartId` + вид). Не группиратор органов, не маркер съёмности. Плодить якоря, чтобы не ставить тег, не надо: реестр PartId и стартовый фокус засорятся. Пустой якорь лучом сессии не бьётся; камера на него едет только от явного Focus/StartFocus по PartId.

Scan:

- Holders query без матчей → ошибка;
- цикл Demount-на-Demount → ошибка;
- Threaded / Demount на `AnyPrimitive` → ошибка;
- не требовать «болт не ребёнок крышки».

---

## 4. Почему не Part Graph и не Assemble-режим

Catalog уже отвечает «какие примитивы / какой жест». Порядок — предикат на том же инстансе Demount. Второй ассет membership — тот же класс ошибки, что Action-Definition DataAsset.

`EDIVESessionInteractionMode` — маршрутизация глагола (**Interact** = Catalog, **Physical** = pawn GRIP). Набор действий разборки — те же Binding + Condition, не третий режим и не смена Catalog. Standing-VR режимов сессии не имеет. Визуалы ТО (outliner, stash) — презентация, не enum режима.

Part Graph оправдан позже, если: один Holds копируют на много Demount; плоский FBX без attach-payload; семейство устройств шарит структуру, Catalog разный. До боли — не заводить.

---

## 5. Данные фазы 1

Никакого нового Data Asset.

```text
UDIVEPartsUnblockedCondition
  Holders : FDIVETargetQuery   // пустой = Scan warning
```

`Evaluate(Context)`: среди **всех** примитивов устройства, матчащих `Holders` (включая `HiddenInGame` и `DIVE.Skip`), ни один не Seated. Обход: `CollectDevicePrimitives` + `DoesTargetQueryMatchPick` (интерактивность не проверяет). **Не** `CollectPrimitivesMatchingQuery` — там `IsPrimitiveInteractive`, после Stash крепеж выпадает из замка. Пик и hover по-прежнему только интерактивное.

Дефолтный `GetDisplayState` **прячет** строку, если Condition false (`bVisible = !Condition || Evaluate`). Demount это **переопределяет**: Blocked → строка видна, `bEnabled = false`. Иначе RMB по крышке молчит, outliner — единственное объяснение.

Rest посадки **не** класть на Inspectable в фазе 1. Install (фаза 3) захватывает relative transform **в момент** Demount/Threaded-complete (как `FDrivenRestStore` на инстансе).

Пустой Condition = текущее поведение устройства.

---

## 6. Действия и Disposition

| Класс | Фаза | Поведение |
|-------|------|-----------|
| `UDIVEPartsUnblockedCondition` | 1 | Holders все Demounted |
| `UDIVEDemountPartAction` | 1 | Instant. CanExecute: есть корень агрегата, он Seated, Super (Condition). Пик = корень **или** payload. Execute: §3. **Не** ставить `PrimaryActionIndex`, если LMB должен остаться пустым (seeded Focus не primary; Instant сам primary не становится). |
| Disposition на `UDIVEThreadedDriveAction` | 1 | Тот же enum, что у Demount; **снять хардкод** Simulate |
| `UDIVEInstallPartAction` | 3 | Посадка по rest, снятому в момент Demount/Threaded Disposition |
| `UDIVERecallToTrayAction` | 2+ | Только если Release улетел за кадр; не дефолт |

**Disposition** — свойство **инстанса** действия (Catalog / Binding), не сессии и не Details меша. **CDO / не задано = Release** — как сегодняшний Threaded (`Detach` + `SetSimulatePhysics`). Старый контент не меняет поведение, пока автор не выставит Kinematic/Stash.

| Значение | Когда | Что в мире |
|----------|--------|------------|
| **Release** | VR; особый инстанс; дефолт | Detach + Simulate. Дальше grab (политика GRIP, маркер DIVE не спавнит) |
| **Kinematic** | Деталь ещё осматривают | Detach, не Simulate; опциональный offset (левитация / взрыв одной детали). Focus/орбита по живому примитиву |
| **Stash** | Щит (крышка): внутрянка, деталь не должна мельтешить | Detach агрегата + `HiddenInGame` на **всех** отцепленных примитивах. Плюс `NoCollision` (сохранить/вернуть на Install): DIVE-пик Hidden-меш и так пропускает (`LineTraceMulti` + `IsPrimitiveInteractive`), но Hidden **pick-proxy** с коллизией остаётся кликабельным, и крышка продолжает блокировать физику. Компонент(ы) живы на акторе. Альтернатива: поза ячейки, parent пустой |

`HiddenInGame` **после** detach — картинка, не определение «снято». Только спрятать, оставив attach — статус остаётся Seated, Holders врут.

**Isolate / EndSession не снимают Stash.** `ClearIsolation` (и `EndSession`, который его зовёт) делает `SetHiddenInGame(bWasHiddenInGame)`. `ApplyIsolationForTarget` при смене цели тоже восстанавливает запись, если примитив больше не в `ShouldHide`. Сценарий: Isolate → Demount/Stash крышки (в записи ещё `bWas=false`) → снять Isolate / закрыть сессию → крышка на экране. Инвариант: не восстанавливать видимость и коллизию примитивов в статусе Demounted. Install (фаза 3) сам снимает Hidden, включает коллизию и реаттачит.

Threaded `ReleaseTarget` сегодня трогает только `ActiveTarget`. Disposition на Threaded — этот примитив + его attach-потомки минус independent. Не путать с агрегатом Demount.

Destroy — Admin Delete, не ученический съём.

Threaded **не** заменять Demount. Порог витков — жест; статус видит пустой parent. Value Event на пороге — «гайка открутилась»; Action Event Threaded — по-прежнему Begin.

Demount / Threaded execute **без** камеры (граф действий). Outliner — Session.

---

## 7. Outliner (фаза 2)

Индекс и **второй пик**, не диспетчер и не копия Components. Список — **узлы сборки/разборки** (independent), дерево — **Holders**.

Зачем: деталь заслонена, слишком мелкая, или Stash — в сцене луч не попадает, RMB в мире не вызвать.

Панель **«Детали»** появляется, когда на устройстве есть меш или independent-узел. Пустой список прячет виджет.

Список **обязан** собирать Seated и Demounted без фильтра `IsPrimitiveInteractive` (Stash скрыт — иначе «Свободные» пустеют). Сборку меню по строке делать синтетическим `FDIVEFocusTarget::FromPrimitive`: `DoesTargetQueryMatchPick` интерактивность не проверяет, `AppendConfiguredContextMenuEntries` сработает.

```text
Клик по Seated в дереве Holders → Focus
Клик по Stash / Demounted в «Свободные» → не Focus и не Install
RMB → AppendConfiguredContextMenuEntries(тот же Pick, Session)
```

Дерево **выводится** из Catalog + мира:

- членство: `CollectIndependentPrimitives` (Threaded, Holders, один корень Demount на биндинг);
- сидящий корень Demount с непустым Holders-query — корень; дети — сидящие Holders (даже если в BP они не attach-дети);
- секция **«Свободные»**: меши устройства, которые не стоят в дереве Holders, плюс independent без Holders-родителя и уже Demounted / Stash;
- коллизия без меша и без своего Threaded/Demount/Holders строки не получает.

Индикаторы:

- Seated — обычный;
- Blocked — акцент + кто из Holders ещё Seated;
- Demounted / Stash — серый, в «Свободные».

Связь «крышка на 4 болтах»: тег болтов + Threaded; тег крышки + Demount + Parts Unblocked, Holders = тег болтов. Attach в BP эту связь не задаёт.

VR: Slate-иерархию в HMD не тащить. Хост может взять те же строки.

Посадка из списка — Install через контекстное меню строки (ПКМ), не «клик = Show / Install».

---

## 8. Куда уходит деталь

Компонент после detach **остаётся на акторе** устройства, пока его не Destroy (админ) или не заберёт хост.

| Исход | Дефолт |
|-------|--------|
| Крышка-щит на мониторе | **Stash** |
| Деталь, которую хотят крутить орбитой | **Kinematic** + offset |
| Гайка в VR | **Release** |
| Полка на префабе | Поза без attach (фаза 2+); не session-tray-актор |
| Инвентарь | Хост |

Цепочка монитора: скрутил → Stash или Kinematic → по желанию RMB «на полку» (позa, parent пустой) → Install возвращает.

Полная взрыв-схема всего изделия (созвездие узлов) — не фаза 1. Один offset на инстансе. Раскладка десяти деталей — отдельный helper, когда Kinematic начнут пересекаться.

---

## 9. Сборка и порядок

v1 разборки **не** обязана собирать.

Install (фаза 3): «крепеж нельзя в пустоту» выводится инверсией Holds. Второй граф не нужен.

Порядок «не зеркало Holds» (сначала один винт для прихватки) — чеклист хоста, не DIVE.

- Unblocked = **все** Holders Demounted. ИЛИ / k-из-n — свой Condition.
- Несколько мешей **одной крышки** (съём): один Query на всех; корень = минимальная attach-глубина среди матчей, остальные payload **того же query** (даже если они сиблинги, не дети). Это согласовано с independent в §2. Явный ComesWith не нужен, пока payload покрыт query или attach-детьми.
- Плоский FBX, payload-сиблинг без тега: чинить иерархию в BUE или тогда ComesWith.

---

## 10. Многомешевый орган (тумблер) — не разборка

Гнездо и палка — один орган **управления**, не узел ТО. Ручки без Threaded/Demount **не** independent.

Две разные дыры:

| Вопрос | Сейчас в коде | Решение |
|--------|----------------|---------|
| Кто получает действие? | Binding: тег / имя (`MatchValues` — массив) / PartId якоря | Общий тег или два имени. Не якорь, не наследование тегов |
| **Какой меш двигать?** | Всегда `Context.Target` = хит (`MakeActionContext`) | **Drive Target** на инстансе действия |

`UDIVEPolarDriveAction` / Linear кладут `ActiveTarget = Context.Target`. Клик по гнезду крутит гнездо. Общий тег это **не** чинит.

**Drive Target** (`FDIVETargetQuery` на `UDIVEDeviceAction`; пусто = как сейчас, крутить хит):

- Резолв в `DIVEActionExecution` **до** `CanExecute` / `Begin` / `Execute` и в `TryResolvePrimaryAction`. Headless `ExecuteAction` тоже, даже если хост собрал контекст с хитом.
- Подменить только `Context.Target` (и TargetKey). `PickTarget` / `PickHit` не трогать: Focus/Isolate/Delete смотрят пик (`FocusTarget(Context.PickTarget)` и т.д.).
- Сборка **меню** (`GetDisplayState`) ретаргет не обязана: строка про хит. Condition тумблера читает устройство, не угол гнезда.
- `CollectPrimitivesMatchingQuery` фильтрует неинтерактивное — **не** использовать как есть, если палка в `DIVE.Skip`. Резолв drive: полный `CollectDevicePrimitives` + `DoesTargetQueryMatchPick` без `IsPrimitiveInteractive`, либо оба меша пикабельны.
- 0 матчей → `CanExecute` false, Scan ошибка.
- >1 матч: (1) хит сам в множестве → он; (2) потомок/предок хита; (3) сиблинг (общий attach-parent) — типичные гнездо+палка; (4) иначе уникальный матч в поддереве ближайшего общего предка. `GetAttachDepthToAncestor(хит, палка)` для сиблингов даёт `INDEX_NONE` — **нельзя** им одним. Не «первый в массиве».
- Scan: 0 матчей — ошибка; >1 — ошибка только если иерархия **ни для одного** интерактивного хита из Binding не сходится к одному drive. Не ругать тумблер гнездо+палка.
- **Не** ставить Drive Target в режим PartId якоря: `DoesTargetQueryMatchPick(PartId)` матчит всех наследников PartId — почти всегда >1 и не про сиблинг-резолв.
- Не пикер компонента на Catalog (`DuplicateObject` с каталога на Inspectable, делегаты чистятся). Query — как у Binding.
- Не вешать ретаргет на весь Binding.

Авторинг тумблера:

1. **Клик** (обычно): тег на гнездо и палку; Instant; Drive Target = палка (или BP сам крутит палку и не вертит `Target`).
2. **Жест** без Drive Target: пикабельна только палка; гнездо Skip / exclusions.
3. **Жест + клик по гнезду:** Binding на оба + Drive Target = палка.

Proxy-box без Drive Target: `Target` = shape. Instant/`Execute` по `Target` крутит коллизию. Не рецепт, пока нет ретаргета.

`UDIVEControlGroup` (папка без камеры) — не фаза 1. Без Drive Target он только дублирует membership. Имеет смысл позже как сахар в дереве BP, не как наследник якоря. Крышку с болтами в группу органа не класть.

Hover остаётся на кликнутом `UMeshComponent`. Подсветка всей группы — позже.

---

## 11. Сессия

**Persist** — дефолт.

**RestoreOnEnd** — не делать, пока нет Install+rest.

Headless Demount / Threaded / Drive Target всегда без камеры, тот же граф.

---

## 12. Границы

| Тема | Решение |
|------|---------|
| MESS / кабели | Не Demount. Не `DetachFromActor` «на всякий случай» |
| Панельные ручки | Не independent, пока нет разборочного Binding |
| GRIP-маркер | DIVE не спавнит. Release + Simulate; `CanGripPrimitive` как сейчас |
| Две руки | Без изменений |
| Репликация | Non-goal |
| `Logical` / Assemble | Не вводить |

Фраза в `Design_PhysicalControls_OneState_TwoInputs.md` про «появляется grabbable-маркер» после Threaded — **устарела**. Канон — этот документ + текущий C++ (Simulate без спавна маркера).

---

## 13. Слои

```text
DIVECore     FDIVETargetQuery; статус-хелпер Seated/Demounted (без UMG);
             Drive Target — поле на действии (пусто = хит)
DIVERuntime  UnblockedCondition, DemountPartAction, InstallPartAction, Disposition на Threaded;
             ExecuteResolvedAction резолвит Drive Target; session outliner; rest при detach
Editor       Scan: пустой Holders; 0 Holders-матчей; Threaded/Demount на AnyPrimitive;
             Drive Target: 0 матчей / нерезолвабельные >1; два min-depth Demount без общего parent
RuntimeDev   smoke: Holders блокируют Demount; клик по payload-мешу крышки снимает агрегат;
             leftover болт не уезжает с крышкой; Isolate→Stash→EndSession не возвращает крышку;
             Threaded detach снимает блок; Stash не Destroy; Drive Target: хит гнезда крутит палку
```

Не sibling-плагин. Статус — helper namespace, не раздувать Inspectable.

---

## 14. Авторинг

**Крышка, четыре болта**

1. Теги `DIVE.Bolt` / `DIVE.Cover`. Прокладка — attach-ребёнок крышки, без разборочного Binding.
2. Catalog: Bolt → Threaded, Disposition по месту (монитор: Stash или Kinematic; VR: Release). Cover → Demount + Parts Unblocked, Holders = Tag `DIVE.Bolt`, Disposition **Stash**. `PrimaryActionIndex` на Demount не ставить (RMB, не случайный LMB-Stash).
3. Не BP-Evaluate обходом компонентов. Не Delete Mesh в ученическом Catalog.
4. Part Graph не создавать. Два меша крышки — один тег / одни `MatchValues`, не два Demount.

**Тумблер гнездо+палка**

1. Общий тег (или два имени в `MatchValues`). Якорь не ставить ради группы.
2. Instant или Rotary + Drive Target = палка.
3. Не класть в independent разборки.

---

## 15. Фазы реализации

| Фаза | Что | Готово когда |
|------|-----|----------------|
| **1a** | Unblocked Condition + Demount + **Disposition** (Release / Kinematic / Stash) на Demount **и** Threaded. Scan. Smoke | Cover-after-bolts без уникального Evaluate; крышка уходит с глаз без Destroy; шуруп не обязан падать |
| **1b** | Drive Target в execution + Scan/smoke | Клик по гнезду двигает палку |
| **2** | Outliner из independent+Holders, Focus/RMB, «Свободные» | Связь крышка↔болты видна; открученное в Free |
| **3** | Rest в момент съёма, Install (реаттач + снять Hidden), меню Seated↔Demounted | Обратный ход из меню списка |
| **4** | Хост: чеклист; инвентарь | Вне DIVE |
| **позже** | Part Graph / ComesWith / ControlGroup / explode-раскладка / park-слот в Seated | Боль доказана |

Порядок внутри 1: сначала 1a (разборка видна на устройстве), 1b можно параллельно, если тумблер блокирует авторинг панели.

---

## 16. Что не делать

- Delete / Isolate как разборка.
- Holds или Action из attach-дерева; наследование тегов; модификаторы доступа на мешах.
- «Снято» = Hidden без detach или флаг сессии.
- Destroy / только Hide как ученический съём крышки.
- Типы крепежа в Core.
- Второй ассет membership; смена Catalog от режима сессии.
- Session-owned tray actor; аттач снятого к well на том же акторе (фаза 1).
- MESS unplug в Demount.
- Второй viewport; VR-outliner в Runtime; GRIP-маркер из DIVE.
- k-из-n и ИЛИ в штатном Unblocked.
- Drive Target через `MakeActionContext` на все строки меню.
- Считать independent каждый матч Demount (ломает многомешевую крышку).
- Holders / outliner «Свободные» через `IsPrimitiveInteractive`.
- `ClearIsolation` / смена Isolate / `EndSession` без защиты Demounted/Stash.
- Якорь как группа; ControlGroup в фазе 1; Drive Target = PartId якоря.
- Demount `CanExecute` только если пик == корень; `GetDisplayState` по дефолту прячет Blocked.
- `Detach` корня без репарента leftover independent (болты уедут с крышкой или станут ложно Demounted).
- `PrimaryActionIndex` на Demount щита «чтобы работало».

---

## 17. Честно про гибкость

Хватает, если: «снять все X, потом Y»; крепеж взаимозаменяем внутри тега; payload — дети; курсант идёт через Catalog; тумблер — один Binding + Drive Target.

Мало, если: альтернативные ветки крепежа, частичная затяжка, горячая замена MESS, разборка как физпазл без меню. Это **границы слоя**.

---

## 18. Одной строкой

**Порядок — Condition с Holders на Demount; агрегат — attach минус independent плюс payload того же query; статус — пустой parent; исход — Disposition на инстансе (щит = Stash, Isolate/EndSession не откатывают); outliner — independent + Holders-дерево + «Свободные»; орган — Binding на хиты + Drive Target на палку, не якорь и не наследование тегов.**
