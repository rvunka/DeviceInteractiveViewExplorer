# Воспроизводимая приёмка DIVE

`python Tests/Acceptance/acceptance.py prepare --output F:/repositories/DIVE-validation/<run> --variant on`
создаёт source-copy host без KDP/Saved. Рабочие плагины не изменяются.
`Tests/Acceptance/.ubtignore` исключает вложенные host templates из discovery UBT
потребляющего проекта. Не переносить marker внутрь `Host`: созданная standalone-копия
должна обнаруживать собственные targets/modules. Это требуется и при копировании
всего Git-репозитория плагина в новый UE-проект.
Варианты GRIP: `on`, `off` (установлен, выключен), `absent` (каталог исключён).
`configure --variant <variant>` переключает уже созданную копию. Перед проверкой
обновлённого DIVE выполнить `sync`; `sync-fixture` обновляет только host,
сохраняя выбранный baseline Source. Sync зеркалит Source/Config/Content/Resources и удаляет
исчезнувшие файлы только в собственной копии, сохраняя Binaries/Intermediate. Public
consumer генерируется из всех публичных headers Core/Runtime/Bridge выбранного snapshot.
Передавать выбранный `--variant` также build/package.

Порядок: `build`, `test --prefix DIVE.+DIVEAcceptance.+DIVEBaseline.UI.`,
`package --configuration Development`, `smoke --configuration Development`;
повторить package/smoke с `Shipping`. `build --game --configuration Shipping`
проверяет Game target отдельно. `editor-smoke` ускоряет диагностику runtime-сценария,
но не заменяет запуск packaged exe.

Editor generator сохраняет runtime-parent Blueprint fixtures в `/Game/DIVEAcceptance`:
настоящие VM hooks, typed submit и legacy event wiring. Smoke загружает их после cook,
проверяет счётчики событий, сессию, доступность outliner, два цикла demount/install;
при GRIP on — реальный захват, handoff, защиту от старого End и внешний Release;
без backend — явный MissingBackend. Engine plugins выключены по умолчанию,
необходимые зависимости включены явно в host descriptor. Это исключает случайную
зависимость Game от установленных Editor/developer plugins движка.

UI-прогоны: `test --prefix DIVE.UI. --resx 1920 --resy 1080 --dpi 1.5`.
VisualFrame проверяет геометрию настоящих player-screen widgets и сохраняет их
Slate-композицию через FWidgetRenderer, поскольку desktop screenshot при
RenderOffscreen может быть чёрным. Композиция не является проверкой 3D-сцены,
физического дисплея или VR. Для исходного HEAD независимые `DIVEBaseline.UI.`
ожидаемо выявляют дефекты; их FAIL — baseline, а не разрешённый результат текущего Source.

Нулевой exit code сборки/Engine не заменяет отчёт: runner требует непустой automation
report без Failed/NotRun и свежий smoke JSON с passed=true. Timestamped logs,
receipts и inputs manifests связывают команды с конкретным содержимым копии.
Отдельные smoke JSON сохраняются до следующего запуска; latest файлы — указатели.
`editor-test --prefix DIVE.Authoring.SharedPipeline+DIVE.Authoring.PIEStartup` запускает отдельный EditorContext набор
без -game (SharedPipeline/PIEStartup). ProjectPIESession требует проектный DefaultPawn
с DIVE root и не входит в standalone host gate. Runtime `test` сохраняет -game.
Editor tests требуют certificate успешной сборки с совпадающими native inputs и DLL;
packaged smoke — certificate соответствующих variant, host inputs и package products.
Изменённый Source или DLL требует новой сборки. Prepare не переиспользует уже
очищенный run, compact не перезаписывает существующий архив: нужен новый каталог.
Filesystem-регрессии инструментов: `python Tests/Acceptance/test_acceptance.py`
(без запуска UE).

Бюджет всех runs в F:/repositories/DIVE-validation — 20 GiB;
компактных evidence — до 1 GiB, срок 14 дней. Матрицу выполнять последовательно.
После проверки сохранения компактных результатов и фиксации инструментов в Git
очистить собственные Host, Package-Development/Shipping и KDP-Cooked операцией `clean`.
Она требует ownership receipt и проверяет границы пути. Исходники инструментов,
рабочие плагины и пользовательский Content очисткой не затрагиваются.

Проверки KDP выполняются тем же каталогом результатов:
`python Tests/Acceptance/kdp.py build|test|pie|audit|cook --output <run>`.
`test` запускает runtime corpus и реальный Blueprint Pawn input-stack;
`pie` — отдельную Editor PIE-сессию с Editor-placed Pawn и проверкой дублирования provider;
`audit` читает и компилирует затронутые assets без сохранения;
`cook` пишет Map_KDP в `<run>/KDP-Cooked`. Проектный Content не мигрируется.
KDP inputs дописываются в receipt отдельно от inputs изолированного host.
`--project-root` выбирает исходную KDP либо KDP5.9; `--engine` должен соответствовать
версии выбранного проекта. `--prefix` с test/pie даёт точное воспроизведение отдельного
сценария и не заменяет весь corpus. После изменения Content выполнить build для нового pin.
Build pins независимы: kdp58-built-inputs.json и kdp59-built-inputs.json, чтобы проверка
одной копии не аннулировала другую. Timestamped receipts сохраняют точную сборку.

`python Tests/Acceptance/compact.py --output <run>` сохраняет reports, receipts,
снимки исходников fixtures/dependencies и проверяет CRC/SHA-256 каждого файла архива.
После сохранения инструмента в Git и успешной проверки архива разрешена явная
`acceptance.py clean`. Операция clean также удаляет KDP-Cooked и требует совпадения архива с проверенным receipt;
запуск compact или clean сам по себе не означает успешную приёмку.

Полная последовательная матрица: `python Tests/Acceptance/matrix.py --output <run>`.
Она фиксирует Source/Config/Content и отклоняет их изменения между шагами.
`--resume` продолжает только при совпадении исходного manifest и пропускает
полностью завершённые конфигурации. Не запускать другие UBT/UAT сборки одновременно,
включая другую версию UE: общий пользовательский UBT Log.txt может конфликтовать до
захвата mutex. Nested -ubtargs=-WaitMutex не защищает внешний процесс UBT в UAT.
Четыре packaged receipts сохраняют SHA-256 исполняемых файлов и результаты smoke
до перезаписи package следующим вариантом. После матрицы повторяются UI DPI 1.5/2.

KDP build пересчитывает граф UBT (`-NoUBTMakefiles`), чтобы учитывать новые .cpp
в рабочих зависимостях, сохраняет проверенный source archive и хеши DLL. Сборка принимается только
при неизменности исходников до/после UBT. Runtime-проверки требуют неизменных DLL,
DIVE Source и project Source/Config/Content, привязаны к сохранённой сборке и не
сертифицируют последующие незасобранные изменения зависимостей. Параллельные правки
GRIP не означают изменения уже загруженного binary. Это различие фиксируется в receipt.
Content pin включает Project, __ExternalActors__/Project и __ExternalObjects__/Project,
чтобы размещённые экземпляры карты участвовали в проверке неизменности.
Cook использует SkipZenStore и отдельный KDP-Cooked.

У UE5.8 SSGI AO есть assert на нескольких view. KDP UI/input и PIE запускаются с
`r.SSGI.Quality=0` только в процессе проверки; Config не сохраняется. Это не приёмка
рендеринга split-screen с SSGI. Host-only `DIVEAcceptance.UI.LiveResize` проверяет
640×360 → исходный размер при открытом меню из 40 длинных строк, outliner и readout
в player/split viewport; production Source этим тестом не изменяется.
