> Исторический целевой контракт 1.0, заменён версией 1.1 после сборочной перепроверки 20.11.2026. Действующий вход — [README](../../../README.md).

# Реализация DIVE и приведение к эталону

Срез по файлам 20.11.2026; UE/UBT/Automation/PIE/cook/packaged в этой работе не запускались.
Введён [целевой контракт 1.0](../../ARCHITECTURE.md). Текущий код ему полностью не соответствует.
Публикация контракта не означает реализацию перечисленных классов или успешные тесты.

## Проверенная основа

Source snapshot/HEAD+dirty и конкретные сценарии —
[аудит 20.11.2026](../../Audits/Audit_DIVE_DIVEGRIPBridge_2026-11-20.md).
Файлы Source/Config/descriptors DIVE, Bridge и GRIP не изменялись при подготовке эталона.
Текущий способ подключения — [QUICKSTART](../../QUICKSTART.md), текущие тесты — [TESTING](../../TESTING.md).
Полные прежние описания сохранены в
[архиве перед целевым контрактом](../../Archive/Before_Target_2026-11-20/ARCHITECTURE.md).

## Расхождения рабочей копии

- Пять модулей и отдельный Bridge существуют. Source уже имеет общий executor и
  headless API, но definitions/executions не разделены: action instance хранит
  active context, target, rest и delegates. Catalog копируется на Inspectable.
- Камерная сессия находится в одном UWorldSubsystem. Player владеет presentation
  напрямую; поиск local Controller и mutable subsystem state не соответствуют
  per-Player session целевого контракта.
- Слоты Session/Inspectable раздельны, но ownership одного instance не защищён;
  Begin/End и lifecycle callbacks допускают повторный вход: A01/A02.
- Part membership/root/state выводятся из текущего attachment. Install rest находится
  на Demount/Threaded, capture очищает прежний набор, Threaded возвращает release-позу;
  inverse Holders отсутствует: A03–A06. Это не целевая модель из DISASSEMBLY.
- Provider auto-create использует глобальный registered class; Bridge содержит
  optional GRIP/conditional Build.cs/stub и reflected GRIP-поле. Цель — явный provider
  и обязательная зависимость включённого Bridge: A16/A17 и раздел 3 эталона.
- Отказ/потеря lease и внешний Release не завершают согласованно drive: A07/A08.
  Public API GRIP не даёт основания считать любой поздний Release безопасным для преемника.
- UI, mode, target lifetime, invalidation, physics conversion и readout имеют
  описанные в A09–A15 расхождения/риски. Readout 220…240 → 230/20 не является целевым.
- Scan использует общие validation helpers, но полного единого pipeline/Preview
  topology с целевыми reason codes ещё нет. Текущие 22 declarations — инвентарь,
  не отчёт о выполнении целевой приёмки.

## Обязательные этапы реализации

Это последовательность достижения контракта, без произвольных сроков и без статуса
«когда-нибудь». Ни один этап ниже не выполнен написанием этого документа.

1. **Execution protocol и определения.** Ввести immutable definitions, transient
   executions, PreparedInvocation/Result, claims/handles и queued notifications.
   Отделить device state. Готово после пунктов 1 и 3 приёмки ARCHITECTURE и миграции
   BP bindings без потери/удвоения событий.
2. **Topology, controls и полный Install.** Скомпилированные parts/aggregates/Holders,
   device-owned records, physics profile, seated Install с zero screw progress.
   Готово после пункта 5 и проверок readout/geometry из пункта 6. Текущая release-rest
   семантика заменяется целевой; совместимость контента проверяется миграцией fixtures.
3. **Player session и представление.** Удалить world singleton camera state,
   выделить session/presenter, явный host/view/input lease и pointer pipeline.
   Готово после пунктов 4 и 6, включая два local users и teardown из callbacks.
4. **Bridge.** Обязательные dependencies без stub/автодетекта, явное назначение
   provider, фиксированная Rig/Slot/Hand связка и ownership-aware завершение.
   Готово после пунктов 2 и 7; заголовки проходят минимальный public API consumer.
5. **Editor и выпуск.** Единый validation/Preview, dev actions/Legacy в RuntimeDev,
   Blueprint compile/cook/packaged и измерения. Готово после пунктов 1, 8 и 9.

Проверки фиксируют source snapshot, local modifications, команду/fixture, среду,
результат и skipped branches. До их прохождения состояние — «не принято по эталону».
Совместимость старых API обеспечивается проверяемыми migration adapters; они не
становятся вторым владельцем состояния и не маршрутизируют к первому local игроку.
