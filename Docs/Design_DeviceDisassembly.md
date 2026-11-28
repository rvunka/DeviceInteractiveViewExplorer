# Разборка и сборка DIVE — целевой контракт

Контракт 1.1 от 20.11.2026. Владелец общей модели — [ARCHITECTURE](ARCHITECTURE.md).
Текущие расхождения и этап реализации — [IMPLEMENTATION](IMPLEMENTATION.md).
Этот документ не описывает нынешний код как соответствующий эталону.

## 1. Узлы и topology

Part — зарегистрированный узел устройства со своим PartId, root, payload и исходной
seated-позой/parents. Membership определяется один раз согласованной компиляцией
Catalog/Bindings, не повторным угадыванием текущей attach-иерархии после detach.
Threaded binding на много болтов создаёт запись на каждый болт. Demount binding
описывает один агрегат; при нескольких target meshes root задаётся явно и уникально.

Independent parts — отдельные Threaded/ Demount узлы и узлы Holders. Payload не
является вторым самостоятельным владельцем того же primitive. Включение/исключение
вложенных независимых частей проверяет compiler; произвольный первый mesh не выбирается.
Root query, payload и фактические члены показаны в authoring Preview.

Topology хранит authored relations и обратные Holders. Scene attachment отображает
physical placement, а не определяет логическое членство/Seated. Отцепленная деталь
сохраняет PartId и запись возврата; перенос в полку не превращает её в установленную.
BindingId, Anchor PartId и имена mesh не подменяют PartId этой записи.

## 2. Holders и доступность

`Part.Holders` задаёт, какие узлы требуется снять перед Demount. Условие штатного
узла — все Holders Demounted. Непустой query без матчей, циклы, самозависимости и
неоднозначное отображение на parts являются validation errors.

Install проверяет обратное отношение: крепёж не устанавливается, пока снят узел,
который он удерживает. Это часть общего availability pipeline и исполнения;
меню/outliner не содержат собственную копию предиката. Дополнительный Condition
устройства добавляет доменные ограничения, но не отключает structural invariants.
Наживление одного винта/учебная оценка не моделируются обходом structural graph.

## 3. Агрегат и операция снятия

Demount aggregate = зарегистрированный root + payload и принадлежащие этому узлу
потомки. Независимые детали не захватываются транзитивно вместе с крышкой.
Threaded release aggregate = узел крепежа со своими зависимыми визуальными meshes,
без остальных болтов того же binding.

До мутации операция резервирует affected parts/resources и создаёт per-Part
installation record: исходные parents/transforms, collision/visibility и control
state. Уже снятые другие parts не удаляются из таблицы. Если любой обязательный
участник невалиден, Prepare отказывает до мутаций. Частичный успех не выдаётся за
снятие/установку всего агрегата; apply failure откатывает собственные изменения.

## 4. Disposition

- **Release**: узел переходит в Demounted и отдаётся физическому backend как
  свободное тело/сборка. Payload сохраняет взаимное положение; он не рассыпается
  в случайный набор независимых тел. Требуемые body/constraint настройки проверяет
  профиль узла, а не скрытые операции на первом попавшемся mesh.
- **Kinematic**: Demounted без simulation, с заданным world offset агрегата.
- **Stash**: Demounted, hidden, no collision; полная запись узла остаётся в state
  и outliner. Это не Destroy и не удаление данных возврата.

Disposition коммитится executor и увеличивает state revision. EndSession, isolation
и hover не отменяют снятие. Cancel до commit возвращает pre-operation snapshot;
после commit действие закончено, отдельный Install выполняет обратную операцию.

## 5. Install — однозначная семантика

**Install дискретно возвращает выбранный Part целиком в исходную seated-позу.**
Threaded progress после установки равен 0. Release-поза крепежа не является rest
посадки; сохранение этой позы для отдельного обратного закручивания в контракт не входит.

Операция адресуется PartId/installation record. Она не ищет корень по текущей
attach-глубине и не устанавливает остальные снятые parts из того же binding.
Проверяются inverse Holders, наличие всех обязательных members/parents и отсутствие
чужого resource owner. Rest/state принадлежит устройству, не объекту действия.

Parent восстанавливается раньше child; collision/visibility и кинематический профиль
восстанавливаются из record, simulation свободной детали выключается. Hidden/Stash
снимаются только с членов этой операции. После полного успеха Part становится Seated,
progress сбрасывается, record закрывается и публикуется один commit/event/revision.

Повторный цикл снять→Install→снять имеет ту же seated-позу, диапазон и Holders, что
и первый. Повторный Install установленного узла даёт AlreadySeated без мутаций.
Отсутствующий parent/member не даёт частичного «установлено».

## 6. Drive Target и представление

Pick определяет место попадания, DriveTarget — изменяемый control/part. Resolve
однозначен и выполняется в Prepare до availability. Сохраняется исходный hit для
Focus/Isolate; эти presentation commands не двигают retargeted part.

Outliner получает PartId/status/availability из device state. Seated/Blocked строки
фокусируют, Demounted/Stash только выбирают; Install вызывается явной командой.
Дерево показывает Holders, а не выдаёт текущее Components attachment за topology.
Несвязанные узлы доступны отдельной группой; Stash не зависит от viewport collision.

Скрытие при isolation владеет только presentation token. Оно не возвращает Stash,
не меняет Seated и не подменяет Demount. Delete/Simulate — debug operations RuntimeDev;
MESS unplug, инвентарь и учебный чеклист остаются у своих систем/хоста.

## 7. Приёмка

Обязательны два цикла с крышкой/payload и минимум двумя болтами одного binding,
ненулевой Pitch, fractional TurnsToRelease, все Dispositions, inverse Holders,
Stash→isolation→EndSession→Install, явный root, отсутствие parent, Catalog replacement
и callback/device loss. Проверяется точное состояние всех участников и событий;
исторический smoke не закрывает эту приёмку.
