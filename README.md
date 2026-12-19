# DIVE — Device Interactive View Explorer

DIVE предоставляет модальный осмотр устройств, граф действий и кинематические жесты
органов управления. Камерная сессия предназначена для монитора; граф действий также
имеет API без камеры для внешнего хоста. KDP — площадка испытаний плагина.

## Документация

- [Рабочая версия и точка продолжения](Docs/WORKING_BASELINE.md) — main, включённые
  изменения, границы проверки и отложенные задачи.

- [Эталонная архитектура 1.1](Docs/ARCHITECTURE.md) — единый целевой контракт:
  модули, ownership, definitions/executions, device state, Player session и мост.
- [Текущая реализация](Docs/IMPLEMENTATION.md) — расхождения с эталоном,
  обязательные этапы приведения и критерии завершения.
- [Быстрый старт](Docs/QUICKSTART.md) — настройка устройства и игрока, рецепты
  авторинга, Enhanced Input и диагностика.
- [Разборка и сборка](Docs/Design_DeviceDisassembly.md) — целевой контракт Holders,
  агрегатов, Disposition и дискретного Install в seated-позу.
- [Два глагола: монитор и VR](Docs/Design_PhysicalControls_OneState_TwoInputs.md) —
  разделение interact/grab и ответственность внешнего VR-хоста.
- [Проверки](Docs/TESTING.md) — сценарии, условия пропуска, границы доказательств.
- [Аудит архитектуры и кода 20.11.2026](Docs/Audits/Audit_DIVE_DIVEGRIPBridge_2026-11-20.md) —
  датированные основания изменений; целевые решения закреплены в ARCHITECTURE.
- [GRIP-адаптер](Docs/GRIP_BRIDGE.md) — внутренний модуль DIVEGRIPBridge; [подключение](Docs/GRIP_QUICKSTART.md).
- [Сборочная перепроверка](Docs/Audits/Audit_Packaging_Recheck_2026-11-20.md) —
  четыре изолированных UHT/compile/link прогона, основания пересмотра упаковки.
- [Исторические аудиты](Docs/Audits/) и [прежние описания](Docs/Archive/README.md) —
  датированные источники, не действующая очередь реализации.

## Границы

Версия дескриптора — `0.8-dev`. DIVERuntime не линкует ACTS, GRIP или MESS.
Проект владеет вводом, Content и стыковкой систем. Плагин не поставляет Input Actions,
IMC и демонстрационные устройства. Контракт проекта —
[принципы gameplay-плагинов](../../Docs/Plugin_Architecture_Principles.md).

Runtime-проход 22.11.2026 реализовал compiled execution/topology/claims, local-frame
controls и aggregate Install, LocalPlayer session/presenter и внутренний GRIP ownership.
Чистка 23.11.2026 закрыла callback reentry в provider/input lease/Slate path и убрала
неиспользуемое внутреннее состояние. Выполненные сборки/Automation связаны со source snapshot в IMPLEMENTATION/TESTING.
Код UI/invalidation этапа 09.12 и сохраняемый acceptance harness находятся в Source и
Tests/Acceptance. Выполненные проверки и незакрытая приёмка — только в
[IMPLEMENTATION](Docs/IMPLEMENTATION.md). Наличие кода или procedural fixtures не
сертифицирует все assets KDP; окончательная приёмка удобства и физического VR остаётся
за владельцем.
