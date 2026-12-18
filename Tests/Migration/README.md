# Миграция старых штатных Admin actions

Editor-only инструмент `LegacyDefaults` загружается отдельно через `-PLUGIN` /
`-EnablePlugins=LegacyDefaults`. Он не линкует DIVE и не поставляется с production
плагином. Сначала выполнить миграцию на **старых DIVE binaries**, в которых ещё
существуют `DIVESimulatePhysicsAction`/`DIVEDeleteMeshAction`; затем обновить DIVE.
При отсутствии старых типов инструмент отказывается работать. Каждый проект
открывать его собственной версией UE; ассеты UE5.8 не пересохранять через UE5.9.

Собрать через RunUAT BuildPlugin с `-Plugin=<.../LegacyDefaults.uplugin>` и
`-Package=<owned validation output>` для нужного движка. Результаты находятся вне Git.

Предварительный просмотр:

```text
UnrealEditor-Cmd.exe <Project.uproject> -PLUGIN=<Package/LegacyDefaults.uplugin> -EnablePlugins=LegacyDefaults -run=DIVELegacyDefaultsMigration -Output=<plan.json> -unattended -nop4
```

После проверки плана добавить `-Apply -BackupRoot=<new backup directory>` и новое
имя Output. Сохранение разрешено только после успешной проверки всех ссылок и
создания неперезаписываемых резервных копий. BackupRoot должен находиться внутри
F:/repositories/DIVE-validation. Проверить SHA256 backups против исходных пакетов.
Удаляются только именованные старые native defaults у DIVEInspectable и их
отключенные записи BuiltIn.Admin; другие ссылки блокируют операцию.

После применения повторить dry-run в новом процессе (0 exports/0 errors), затем
собрать актуальный DIVE и выполнить Content Audit/Blueprint compile/PIE/cook.
Полный backup сохранять до приёмки владельцем. Копии KDP и KDP5.9 мигрируются отдельно.

Срез18.12: инструмент собран UE5.8; dry-run исходной KDP нашёл14exports в7packages,
8disabled binding entries,0blocking references. Результат Apply — в IMPLEMENTATION.

## Исправление primary Canceled

После установки актуального DIVE, где есть HandlePrimaryActionCanceled, тем же
Editor tool выполнить `-run=DIVECancelInputMigration -Blueprint=<Pawn BP path>`.
Сначала dry-run с Output: он перенаправляет только провод Canceled от Enhanced Input
из HandlePrimaryActionReleased в новый Cancel, сохраняя Completed и target/continuation.
Граф компилируется в памяти. Apply требует нового BackupRoot и создаёт отдельную
резервную копию Pawn BP до сохранения. Повторный dry-run после reload должен дать
0изменений/0compile errors. KDP audit runner отдельно проверяет реальную разводку.
Инструмент по-прежнему не линкует DIVE; BlueprintGraph/UnrealEd нужны только Editor.

Предыдущие пакеты восстанавливать только вместе с совместимой версией DIVE.
Нельзя загружать backup со старыми классами после их удаления или граф Cancel на
версии без этого метода. Сохранённые backups каждой копии проверяются SHA256.
