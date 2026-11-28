# Перепроверка упаковки и целевых решений DIVE — 20.11.2026

Статус: эксперимент с изолированной копией и пересмотр целевого контракта 1.0 → 1.1.
Действующая архитектура — [ARCHITECTURE](../ARCHITECTURE.md), состояние реализации —
[IMPLEMENTATION](../IMPLEMENTATION.md). Рабочие Source/descriptors плагинов KDP
не изменялись. Прототип не является развёрнутой новой реализацией.

## Исправленное суждение

Я выбрал отдельный plugin, придав управлению optional UHT больше веса, чем cohesion
и стоимости подключения/выпуска. Доказательства, что вложенный модуль непрактичен,
не было. Простого наличия отдельного descriptor недостаточно для вывода о качестве
границы. Это была ошибка обоснования, а не требование self-contained DIVERuntime.

**Целевой выбор 1.1: DIVEGRIPBridge — внутренний Runtime-модуль DIVE.** GRIP остаётся
отдельным plugin. DIVECore/DIVERuntime сохраняют отсутствие GRIP dependencies;
нейтральный reflected shell адаптера существует без GRIP, typed implementation и
линковка GRIP условны. Один DIVE не включает GRIP автоматически. Physical без backend
возвращает MissingBackend до создания рук/захватов; Interact остаётся самостоятельным.

Адаптер содержит один provider, module entry и build rules, обслуживает Physical
путь DIVE Player и не поставляет самостоятельный Content/host. Отдельная поставка
добавляла version/configuration boundary, тогда как явное назначение provider уже
управляет использованием backend. Небольшой always-present shell — реальная цена
вложенного модуля, а не «бесплатная» изоляция. Изменение упаковки не заявляется как
ускорение runtime и не устраняет A01–A15 само по себе.

## Метод

В KDP Saved создан самостоятельный host с копиями DIVE и SharedPluginUtils; модуль
из DIVEGRIPBridge помещён в Source DIVE и добавлен в его descriptor. Ссылка DIVE на
GRIP — Optional, Enabled=false; включение backend задаётся проектом отдельно.
Затем туда скопирован и включён GRIP, после чего выключен без удаления файлов.

Только в копии устранена отражаемая GRIP UPROPERTY (weak cached field без UPROPERTY),
исправлены соответствующие проверки weak pointer и public DIVERuntime dependency.
Функциональные lifecycle/разборка/lease рефакторинги в прототип не добавлялись.
Game fixture имеет минимальный engine-only game module; DeveloperTool modules
удалены из descriptor копий, чтобы проверить сборку без RuntimeDev. UE рабочей KDP
не запускался и его plugin DLL не заменялись.

Source основа — рабочие HEAD+dirty из
[исходного аудита](Audit_DIVE_DIVEGRIPBridge_2026-11-20.md). Прототипные изменения —
[точный patch](../../../../Saved/DIVE-Packaging-Recheck-2026-11-20-01a1f4c8/isolated-source-changes.patch),
скрипты создания/переключения/сбора evidence находятся рядом.
Patch охватывает три изменённых исходных файла адаптера. Перемещение module и
descriptor/host fixtures воспроизводятся create_probe.py, probe_phase.py и prepare_game.py;
их результат фиксируют phase manifests. [Полный source прототипа последнего Game phase](../../../../Saved/DIVE-Packaging-Recheck-2026-11-20-01a1f4c8/prototype-source.zip)
сохранён отдельно; это исходники копии, не новый deployment KDP.
Для каждого editor phase сохранены hashes source/descriptors, generated file и DLL.

## Выполненные проверки

Среда: UE 5.8, Win64, MSVC 14.50.35739, Windows SDK 10.0.22621.0.
UBT запущен через bundled .NET 10 с отдельным Project и Log, NoHotReloadFromIDE;
сборки последовательны. Первый sandbox-запуск остановился до сборки из-за доступа
к штатному UBT trace cache. Он не считается результатом компиляции; четыре прогона
ниже выполнены затем с разрешённым доступом к служебным кэшам.

Команда Editor: `dotnet UnrealBuildTool.dll UnrealEditor Win64 Development -Project=<EmbeddedProbe.uproject> -NoHotReloadFromIDE -NoUBA -NoUBTMakefiles -Log=<phase-build.log>`.
Для Game target name — `EmbeddedProbe`, остальная конфигурация — Win64 Development.

- **Editor Development, GRIP отсутствует физически — Succeeded.** UHT/compile/link
  DIVE вместе с внутренним Bridge завершены. В generated provider нет GRIP class
  references, dumpbin не показывает GRIPCore/GRIPRuntime imports.
- **Editor Development, GRIP включён — Succeeded.** Полная ветка provider с реальными
  GRIP headers/types компилируется и линкуется. DLL импортирует GRIPCore/GRIPRuntime.
- **Editor Development, GRIP установлен, но выключен — Succeeded.** Обратное переключение
  без удаления GRIP source перекомпилировало адаптер в no-GRIP ветку. Imports GRIP
  отсутствуют. Это проверяет enabled state, а не Directory.Exists.
- **Game Development, без RuntimeDev, GRIP выключен — Succeeded.** Monolithic exe
  слинкован. Game UHT manifest не содержит GRIP и RuntimeDev modules.

Машиночитаемый [результат и paths к логам](../../../../Saved/DIVE-Packaging-Recheck-2026-11-20-01a1f4c8/results.json).
Локальные evidence в Saved не входят в отдельный clone плагина.

**Не проверено запуском:** gameplay, новые execution/state/session роли эталона,
Shipping, cook/staging/packaged, HMD, другие платформы, все platform/configuration
filters и runtime handoff. Успех четырёх сборок не закрывает эти критерии и не
подтверждает перенос рабочего plugin. Editor может собирать дополнительные installed
modules; отсутствие GRIP backend dependency проверялось по UHT/imports и отдельному Game target.

## Повторная проверка остальных суждений

- **Modules:** Core/Runtime/Dev/Uncooked/Editor разделяют реальные compile/runtime
  требования; шестой adapter module сохраняет границу GRIP. Gameplay-код в game module
  не требуется. Исправляется упаковка, а не назначение этих слоёв.
- **Definitions/executions:** два lifetime нужны из-за общего ActiveContext, world,
  callbacks и пересечения хостов (A01/A02). Два обязательных авторских BP assets не
  следуют из двух runtime ролей и исключены из эталона. Объект на операцию не равен
  объекту на кадр; выигрыш CPU/GC не заявлен без замера.
- **Device state/topology:** A03/A04 подтверждают, что scene attachment и action-local
  rest теряют необходимую идентичность. Состояние принадлежит устройству; отдельный
  authored Part Graph не вводится. GDSKCore/SMDSCore и их build/API проверены как
  инфраструктурные альтернативы; для immutable local adjacency и непереиспользуемых
  execution sequences не нужен новый общий graph/slot framework.
- **Session scope:** view/input/Controller принадлежат Player. Перенос их из singleton
  мира имеет ownership-основание даже без предположения о числе пользователей.
  World index имеет только reverse lookup, не бизнес-состояние или вторую сессию.
- **Транзакции:** rollback покрывает собственный state/claimed participants. Нельзя
  обещать откат произвольных эффектов проекта из BP callbacks. Cancel публикует
  восстановленное значение; доменные эффекты принадлежат хосту.
- **Physics/claims:** наблюдение OnGrabStateChanged после стороннего grab не заменяет
  reservation до мутации. Эталон уточнён: интегрированный внешний host проходит через
  reservation entry point; прямой bypass — unsupported external mutation, а не
  скрыто гарантированная взаимная блокировка.
- **Install/controls:** discrete seated Install + progress=0 остаётся выбранной
  семантикой команды, а не утверждением о физической симуляции закручивания.
  Кинематический профиль и domain Current/Min/Max устраняют неявные conversions/readout.
- **UI/validation/performance:** свежий pointer path, explicit invalidation и per-view
  presentation следуют конкретным рискам A09/A12. Shared validation не объявляется
  отсутствующим: он уже частично существует. Operation snapshots уменьшают повторные
  обходы по структуре кода; проценты ускорения не выдумываются.

Меняется одно основное целевое решение — упаковка адаптера; дополнительно уточнены
границы authoring, atomicity и внешних claims. Существование нескольких допустимых
способов не оставлено вместо выбора: текущий контракт 1.1 однозначен.
