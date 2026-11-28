> Исторический снимок перед введением целевой архитектуры 20.11.2026. Не действующий контракт. Точка входа — [README](../../../README.md).

# Разборка, сборка и многомешевые органы DIVE

Статус: действующий контракт разборки, описание текущих механизмов и явно открытые
расхождения реализации. Сверка исходников — 19.11.2026; UE не запускался.
Наличие Runtime-классов не означает приёмку полного сценария.
[Прежние ревизии 1–3.4](../../Archive/Documentation_2026-11-19/Design_DeviceDisassembly.md)
сохранены как история; текущие правила находятся здесь.

## Два отношения и статус

**Holders** на `UDIVEPartsUnblockedCondition` отвечают, что требуется снять перед узлом.
Это query примитивов на Condition действия Demount, а не attach-иерархия BP.
Штатный предикат — «все Holders сняты»; ИЛИ/k-из-n требуют собственного Condition.
Пустой query пропускает действие с предупреждением Scan; непустой query без матчей
ошибочен при authoring validation.

**Агрегат съёма** отвечает, что уезжает вместе с узлом. По умолчанию это корень,
его attach-потомки за исключением independent и прочие матчи того же Demount Binding.
Payload может состоять из нескольких мешей-сиблингов. Drive Target не задаёт агрегат.

Статус выводится из мира (`DIVE::IsPrimitiveSeatedOnDevice`):

- **Seated**: есть attach-parent, owner которого принадлежит дереву actors устройства.
- **Demounted**: parent отсутствует либо принадлежит внешнему actor.
- **Blocked**: узел Seated и хотя бы один Holder остаётся Seated.

Hidden/Simulate сами по себе не определяют снятие. Отдельного session TSet «снято» нет.
Деталь после detach остаётся компонентом device actor. Аттач снятого к полке на том же
устройстве даст ложный Seated; park-slot исключение не реализовано. Поза полки без
parent либо инвентарь внешнего хоста не меняют это правило.

## Independent и корень Demount

Independent определяется Catalog/Bindings:

1. Каждый матч Binding с Threaded.
2. Каждый матч Holders query.
3. Один корень на Demount Binding: минимальная attach-глубина относительно device root,
   при равенстве — стабильный выбор по имени. Остальные матчи — payload.

Focus/Isolate/Admin, обычные Rotary/Press и Instant не делают меш independent.
Threaded/Demount на AnyPrimitive — authoring error. Несколько min-depth матчей без
общего parent дают warning: возможно, автор объединил два независимых узла одним тегом.

Demount по корню или payload разрешается в корень. Перед съёмом leftover independent
из поддерева переаттачиваются к прежнему parent корня (или device root), KeepWorld.
Они не должны уехать с крышкой или стать ложно Demounted. Потом собирается агрегат.
Для Threaded scope другой: ActiveTarget + non-independent attach-потомки, без
payload-сиблингов Demount. Теги не наследуются по attach-дереву.

## Действия и исход съёма

`UDIVEDemountPartAction` — Instant. Проверяет существование Seated-корня и Condition;
Blocked-строка остаётся видимой, но отключённой, с именами удерживающих деталей.
Не задавать PrimaryActionIndex на съём щита, если требуется осознанный выбор через меню.
Один Instant без индекса не становится неявным primary.

`UDIVEThreadedDriveAction` — continuous-жест. На пороге витков публикует значение
завершения и применяет тот же Disposition. Его Action Event означает Begin;
завершение можно наблюдать по Value Absolute >= AbsoluteMax в соответствующем вызове.

Disposition задаётся на экземпляре Demount/Threaded, не глобально в сессии:

- **Release** (default): detach + Simulate Physics. Возможность последующего grab
  определяет GRIP. DIVE не спавнит grabbable-маркер и не гарантирует форму collision.
- **Kinematic**: detach без симуляции, optional world offset всего агрегата.
- **Stash**: detach + HiddenInGame + NoCollision + `DIVE.Stash` на каждом primitive;
  collision сохраняется для Install. Это не Destroy.

Изоляция и EndSession не должны возвращать Stash на экран. Текущая реализация
проверяет stash-тег при восстановлении hidden-state; это более узкая защита, чем
универсальный rollback/защита всех Demounted primitives. Сценарии проверяются в TESTING.

## Rest и Install: текущее устройство

Перед Disposition сохраняются parent и relative transform каждого primitive;
при Stash — collision. Maps находятся на экземпляре Demount/Threaded и имеют weak keys.
Для Install на том же Binding требуется `UDIVEInstallPartAction`. Он ищет rest у
Demount либо Threaded этого Binding, а не у любого другого действия устройства.

ApplyInstall отключает симуляцию, присоединяет parent раньше child, восстанавливает
relative transform/collision, снимает Hidden/Stash и удаляет применённые rest entries.
Rest Threaded фиксируется перед detach на пороге откручивания: это не обещание
автоматического обратного закручивания в исходную authored-позу.

Persist между камерными сессиями — целевое обычное поведение мира. Rest не сериализуется
как save-game и не гарантирован после rebuild Catalog/reconstruction. Автоматическое
RestoreOnEnd не реализовано и этой работой не планируется.

## Незакрытые требования и приёмка

**Обратный порядок сборки.** Прежний контракт требует не устанавливать крепёж
«в пустоту», используя инверсию Holds. Это требование сохраняется, но текущий
Install CanExecute автоматически его не реализует: проверяет Condition, rest и
состояние цели. Нельзя объявлять порядок сборки выполненным или молча отменять его.
Реализация — отдельная задача по коду; критерий: fastener нельзя установить, пока
зависимый узел снят, после посадки узла установка разрешена. Особый порядок
«прихватить одним винтом» — сценарная политика хоста.

**Поиск снятого Demount-корня.** ResolveDemountRoot выбирает по текущей attach-глубине
к device root. После detach этот путь может не найти корень, хотя rest сохранён;
Install и меню снятой крышки требуют исправления/подтверждения, а не общего PASS
по наличию класса. Критерий: крышка и любой payload после Stash/Kinematic доступны
из списка, Install использует нужный rest и возвращает агрегат.

**Несколько снятых крепежей одного Threaded instance.** Maps InstallRest/StashedCollision
принадлежат действию, а CaptureInstallRest сбрасывает rest map. Снятие следующей цели
того же Binding может потерять rest предыдущей. Критерий будущей реализации: снять
два болта одним action instance, затем независимо установить оба, не перепутав rest.

Это разрывы текущей реализации и требуемого сценария; документационные правки их
не исправляют. Перед code-stage воспроизвести на live world и согласовать изменение
хранения/резолва. Правильная приёмка — новый прогон, не исторический smoke.

## Outliner

Outliner — второй способ выбора и контекстного меню. Членство выводится из independent
и meshes устройства; дерево строится по Seated Holders, не копирует Components BP.
Несвязанные meshes и Demounted/Stash попадают в «Свободные». Collision без mesh или
разборочной роли отдельной строки не получает.

LMB по Seated/Blocked фокусирует; по Demounted/Stash только выбирает строку, не
выполняет Install автоматически. RMB строит обычные строки действий для синтетического
Pick. Список не должен отбрасывать hidden/Skip детали: они нужны для возврата.
Blocked-строка показывает Holders; Stash помечается скрытым.

Widget кэширует строки по revision Inspectable. Disposition/Install увеличивают revision;
произвольный внешний detach/изменение bindings сам по себе не обещает обновление кэша.
Такое изменение нужно отдельно проверять, не считать outliner live-снимком любого world mutation.
Slate outliner камерной сессии не является VR-интерфейсом.

## Drive Target: многомешевый орган

Binding определяет, куда можно попасть, Action DriveTarget — какой primitive двигается.
Пустой query оставляет хит. Непустой резолвится без фильтра интерактивности, поэтому
допускает driven primitive с Skip. 0 матчей — отказ; несколько матчей разрешаются
по hit itself, единственному ancestor/descendant, sibling либо ближайшему общему
предку. Неоднозначность даёт отказ, а не первый элемент массива.

Retarget меняет только Context.Target/TargetKey до CanExecute/Execute/Begin и в
primary resolver. Focus/Isolate/Delete продолжают пользоваться PickTarget.
DisplayState меню строится для исходного pick; он не гарантирует успешный retarget
при Execute. Scan проверяет authoring; при нескольких drive-матчах текущая проверка
требует хотя бы один разрешимый интерактивный hit, не все варианты хита.

Рецепт гнездо + палка: общий hit-тег на обоих, Instant/Rotary на Binding,
DriveTarget — имя/тег палки. Не создавать anchor ради группировки; PartId обычно
матчит всех потомков и не заменяет driven-target query. Hover остаётся на hit mesh.

## Рецепт крышки с болтами

1. Теги `DIVE.Bolt` на крепеже и общий `DIVE.Cover` на meshes крышки.
   Прокладка может быть attach-child без разборочного Binding.
2. Bolt Binding: Threaded + Install; выбрать Disposition под сценарий.
   При нескольких actions явно выставить PrimaryActionIndex на Threaded.
3. Cover Binding: Demount + Install; Condition Parts Unblocked, Holders=`DIVE.Bolt`.
   На мониторе Stash открывает внутренности без уничтожения крышки.
4. Проверить blocked/unblocked, payload, leftover independent, Stash/Isolate и возврат
   по [TESTING](../../TESTING.md). Учитывать открытые ограничения Install выше.

## Границы и отвергнутые варианты

MESS unplug, кабели, инвентарь, чеклист курсанта и оценка — обязанности хоста/соответствующих
систем; Demount их не выполняет. Delete/Isolate не заменяют разборку. GRIP остаётся
физическим backend, отдельные режимы Assemble/Logical и смена Catalog не вводятся.

Part Graph/явный ComesWith/ControlGroup/общая explode-раскладка не реализуются заранее.
Повод пересмотра — доказанная потребность в альтернативных Holders, повторяемом графе
семейства устройств, payload без подходящей иерархии/query или пересечении раскладки.
Это условные варианты, не обязательства следующего этапа.
