# Исторические описания DIVE

Эта папка хранит прежние описания, которые больше не являются действующим контрактом
или backlog. Действующий маршрут — [README](../../README.md).

## Снимок перед упорядочением 19.11.2026

- [Разборка, ревизии 1–3.4](Documentation_2026-11-19/Design_DeviceDisassembly.md) —
  первоначальные аргументы, варианты и фазы. Текущий контракт —
  [разборка](../Design_DeviceDisassembly.md).
- [Прежний дизайн органов](Documentation_2026-11-19/Design_PhysicalControls_OneState_TwoInputs.md) —
  история отказа от default physics-grab панели. Действующее разделение —
  [два глагола](../Design_PhysicalControls_OneState_TwoInputs.md).
- [Прежняя общая модель](Documentation_2026-11-19/Additional/DeviceInteractionModel.md) —
  объединяла несколько контрактов, теперь распределённых по документам владельцев.

Исходный текст снимков сохранён; в архивных копиях добавлен этот статус и пересчитаны
Markdown-пути. Оригиналы без правок и hashes — в KDP Saved/DIVE-Documentation-2026-11-19-01a1f4c8.
Исторические обещания/«сделано» не подтверждают текущий код или binaries.

## Перед эталонной архитектурой 1.0 — 20.11.2026

- [Прежняя архитектура/реализация](Before_Target_2026-11-20/ARCHITECTURE.md).
- [Прежний контракт разборки с расхождениями](Before_Target_2026-11-20/Design_DeviceDisassembly.md).
- [Прежнее описание органов и standing-VR](Before_Target_2026-11-20/Design_PhysicalControls_OneState_TwoInputs.md).

Это полные датированные снимки. Действующий эталон — ARCHITECTURE, состояние
кода и обязательная последовательность приведения — IMPLEMENTATION.

## Эталон 1.0, заменённый версией 1.1

- [Архитектура 1.0](Target_1_0_2026-11-20/ARCHITECTURE.md).
- [Статус/этапы версии 1.0](Target_1_0_2026-11-20/IMPLEMENTATION.md).

Причина пересмотра — [сборочная перепроверка упаковки](../Audits/Audit_Packaging_Recheck_2026-11-20.md).
Самостоятельный Bridge plugin из прежней цели не является текущим решением.
