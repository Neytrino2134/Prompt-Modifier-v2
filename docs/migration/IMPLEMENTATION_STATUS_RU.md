# Выполнение переноса

**Актуальная проверка 2026-10-05:** полный перенос не выполнен. См. [аудит всех нод](node-recovery/AUDIT_RU.md) и [новый план восстановления](node-recovery/NODE_RECOVERY_PLAN.md). Этот документ содержит исторические этапы; их успешные сборки не являются приёмкой функционала/UI всех нод.

Обновлено: 2 октября 2026. Реализованы сборка/документы, подключение к GUI, видимая панель вкладок и нативные форматы `.pmpx/.pmcx`. Актуальное сохранение описано ниже; упоминания PMP/PMC save и одиночного `.pmproj` относятся к предыдущим блокам.

## Состояние этапов

| Этап | Статус | Что подтверждено / что осталось |
|---|---|---|
| M0 Эталон | Частично выполнен | Зафиксированы локальные исходники, ресурсы, npm lock versions и hashes каркаса до изменений. Собраны source-derived fixtures. C++ Release и скрытый D3D11 запуск проверены. Остались запуск React, AST reachability, снимки UI, фиксация CDN/шрифтов и полная матрица действий. |
| M1 Документы | В работе | PMC/PMP подключены к GUI. Есть retained workspace, уникальные render ID для исходных строковых ID, отдельные scenes/cameras/Undo по вкладкам, source-compatible snapshots и простой редактор TEXT_INPUT/NOTE. Остались остальные typed payload views, AssetStore/session persistence, полные commands/graph registry и полный функционал нод. |
| M2 UI prototype | В работе | Один native text overlay над D3D11: geometry/zoom/pan/clipping/occlusion, debounce и IME event smoke при DPI 100%/200%. Exact chrome, fonts/icons, реальные Windows IME и source visual baseline ещё не проверены. |
| M3–M12 | Не начаты как полные этапы | Отдельные foundation-срезы канваса/workspace уже выполнены; полный план и исходные контракты остаются обязательными. |

Ни один полный gate M0/M1 пока не закрыт. Паритет внешнего вида, AI, редактирования нод, вкладок и настроек пока не заявляется.

## Реализованный код

- `src/document/ReactDocument.h/.cpp`: строковый контракт всех 27 типов; `NodeRecord` с типизированным доступом к ID/type/title/value/position; `ReactDocument` с PMC root либо PMP tabs/settings/catalogs. JSON остаётся единственным источником данных, поэтому optional/unknown поля, opaque `value` и cache entries не пересобираются из неполного native DTO.
- `ReactDocumentCodec`: проверяет структуру и идентичность записей, отвергает чужой формат и неподдерживаемую версию, диагностирует неизвестные типы/оборванные ссылки без удаления данных, пишет через `QSaveFile`. Изменение ноды сначала проверяется и только затем попадает в документ. Ошибка чтения не меняет уже имеющийся объект.
- `src/serialization/SceneSerializer.cpp`: native `.pmproj` version 2 сохраняет images, nodes, ports, content, properties, header style, collapsed/expanded state, connections, camera и z-order. ID записываются десятичными строками, включая значения больше `2^53`. Чтение происходит в отдельную staged scene, затем применяется к рабочей.
- `CanvasScene`: импорт продвигает ID counters, clear удаляет связи, удаление связи пересчитывает connected flags с учётом fan-out, восстановление связи снова включает flags. Добавление обычной связи не пересчитывает весь граф. Порты с одинаковым ID на input/output различаются направлением, включая координаты соединений и drag wire.
- `DeleteEntitiesCommand`: Undo возвращает захваченные incident edges один раз и сохраняет порядок слоёв. Повторный execute/undo проверен.
- `MainWindow`: сообщения об ошибках сохранения/чтения показывают причину; File/Open и Save поддерживают PMC/PMP/native scene. Перед заменой проекта и закрытием обрабатываются несохранённые изменения.
- `tools/build-native.ps1`, `build.bat`, `run.bat`: актуальный Release находится в `build-verified`. MSVC/SDK находятся локально, Ninja не зависит от реестрового discovery Visual Studio. Prefix `/showIncludes` определяется реальным запуском компилятора; при изменении prefix требуется автоматическая полная пересборка.
- `--smoke-test`: приложение создаёт скрытое окно, инициализирует D3D11, выполняет render loop и завершается автоматически. Это проверка запуска, не визуальная приёмка и не измерение FPS.

## Эталон и fixtures

`source-baseline.json` фиксирует 412 файлов статического аудита, 8 записей resource manifest, версии пакетов npm lock и 54 исходных файла каркаса до изменений. Файл не следует автоматически перезаписывать при дальнейшем переносе. Проверка `tools/migration/verify-source-baseline.ps1` сравнивает 420 source/resource hashes; изменения C++ ожидаются и не считаются изменением эталона.

`tools/migration/build-react-fixtures.mjs` использует встроенное преобразование TypeScript в Node 24 и выполняет оригинальные чистые функции `nodeUtils.ts` в отдельном VM context. Он получает empty defaults, duplicate-empty defaults, minimum sizes и proxy handles всех 27 типов. Это не AST reachability-анализ. На этом этапе функции React не переводились вручную в C++; их результаты служат эталоном.

Fixtures `tests/fixtures/react/all-node-types.PMC` и `multi-tab.PMP` синтетические, с оригинальными defaults, кириллицей, неизвестными вложенными полями, группами и связями. После второго блока PMP содержит три вкладки. Cache содержит тестовые строки, а не полноразмерные изображения; качество и декодирование изображений этим тестом не проверяются. Sizes взяты из `getMinNodeSize`, а не из `onAddNode`: расхождения двух функций нужно сохранить согласно плану.

## Проверки

Итог: **9/9 CTest passed**, Release x64; MSVC 19.51, Windows SDK 10.0.19041.0, Qt 6.8.2, CMake 4.4.3. Запуск выполнен также через Windows PowerShell 5, используемый `build.bat`. D3D11 smoke подтвердил инициализацию и 151 render ticks; ticks не являются доказательством показанных кадров или производительности.

| Тест | Проверяемое поведение |
|---|---|
| `react_roundtrip` | Семантическое равенство PMC всех 27 типов и двухвкладочного PMP после decode/encode/file save/load; defaults сравниваются с source-derived contracts. |
| `react_mutation` | Правка одной ноды активной вкладки не меняет остальные вкладки, settings/catalogs, cache и unknown fields; невалидная правка отклоняется. |
| `react_validation` | Invalid JSON, чужой marker, будущая версия, duplicate ID, invalid geometry, unknown node type и dangling reference. |
| `native_roundtrip` | Ноды/изображение/связь, Unicode, ID >2^53, свойства, свёрнутая нода, expanded height, same-ID input/output sockets, layer order и ID counters. |
| `native_validation` | Неподдерживаемый файл, duplicate entity ID, неверный zoom/edge/size, чрезмерная геометрия и невозможность записи; рабочая сцена и предыдущий файл сохраняются при отказе. |
| `scene_lifecycle` | Fan-out flags, удаление связи/ноды, clear и повторное использование ноды. |
| `undo_delete` | Три цикла удаления/восстановления пары нод со связью без дублей и изменения z-order. |
| `legacy_scene` | Native v1 images импортируются; неполные/неподдерживаемые v1 node records не молча исчезают. |
| `native_d3d11_smoke` | Скрытый запуск D3D11 и render loop, штатное завершение процесса. |

Evidence: [CTEST_LAST_RUN.txt](evidence/CTEST_LAST_RUN.txt), [BUILD_LAST_RUN.txt](evidence/BUILD_LAST_RUN.txt), [SOURCE_BASELINE_CHECK.txt](evidence/SOURCE_BASELINE_CHECK.txt).

Первый блок покрывал приёмку частично: DAT001 — JSON сохранение 27 типов; DAT002 — две вкладки; DAT006 — document/native validation; DAT007 — сохранение unknown type; CAN016 — native graph Undo. Дополнительное покрытие второго блока приведено ниже. Полные acceptance IDs ещё не закрыты.

В процессе baseline запуска выявилось повреждение памяти из-за старых объектов с прежними размерами классов: локализованный MSVC include prefix был неверно декодирован и Ninja не отслеживал заголовки. После исправления prefix и полной пересборки smoke проходит. Старая папка `build` с чужим CMake cache не используется.

Остаются warnings существующего каркаса: устаревшие Qt overloads и unused parameters. Optional Vulkan headers для D3D11 не требуются. Clean Windows deployment и CRT distribution ещё не проверены.

## Команды воспроизведения

Из корня проекта:

```powershell
./tools/migration/verify-source-baseline.ps1
node tools/migration/build-react-fixtures.mjs
./tools/build-native.ps1 -Test
./run.bat
```

Для удаления устаревших объектных файлов без изменения исходников: `./tools/build-native.ps1 -Test -Clean`.

## Следующий блок без уточняющих промптов

1. Продолжить M0: AST/action reachability и полный source action → native action → evidence backlog, затем React runtime/screenshot baseline на изолированном профиле. Не изменять reference source.
2. Продолжить M1: typed payload views для остальных нод, AssetStore originals/thumbnails и долговременная session persistence. Реализованный workspace/string-ID mapping использовать как основу.
3. Дополнить GUI полной семантикой Open/External Open, созданием/закрытием/rename/reorder tabs, registry всех handles/types и групповыми операциями. Текущая проекция сохраняет поля/handles, но ещё не исполняет граф.
4. Выполнить M2 text-node prototype: точные tokens/метрики/fonts, D3D/D2D text/clipping, editable text overlay, IME, clipboard, DPI/popup. Затем переносить shell и остальные ноды по плану.

Приоритет по-прежнему — точная копия функционала и интерфейса. Новый native формат является страховкой имеющегося каркаса, а совместимые PMC/PMP должны оставаться основным пользовательским контрактом миграции.

## Второй блок: рабочий PMC/PMP workspace

`src/document/ProjectWorkspace.h/.cpp` содержит retained scenes/cameras/history для всех вкладок и source-to-render mapping. `CanvasWidget` переключает shared state при сохранении одного D3D11 device/renderer. Новые render ID уникальны также между вкладками с одинаковыми source ID. Node records несут весь исходный JSON; snapshot переносит изменения положения, размеров/свёрнутости, title и value, сохраняя остальные поля, порядок нод/связей, omitted handles, groups metadata, originals cache, settings/catalogs и дополнительные root/tab/state fields.

Неизменённые координаты/dimensions остаются исходными JSON doubles, даже если GPU projection использует float. Native center camera согласована с React `scale/translate`; изменение размера viewport не меняет сохранённое состояние. Undo каждой вкладки сохраняется при переключении. TEXT_INPUT и NOTE имеют простой боковой редактор; note text правится внутри JSON с сохранением references и прочих полей, Undo возвращает исходную строку payload целиком. Неприменённый ввод коммитится перед сохранением, переключением/сменой выбора, потерей фокуса и закрытием.

Удаление нод очищает связанные projected edges и group membership в snapshot; Undo восстанавливает исходный документ. Очистка импортированного холста удаляет ноды, группы и связи одной отменяемой командой. Известные dangling/self edges сохраняются без render projection и показываются в диагностике. Неразумная для текущего renderer геометрия отклоняется до замены проекта, без изменения исходного файла.

Группы отображаются как фоновые рамки; управление группами пока не перенесено. Поддерживаемые text/note редактируются, остальные типы отображаются как предварительная проекция с исходным типом и сохранёнными данными. Порты в этой проекции создаются по существующим ссылкам; их layout/type используют временный renderer, а не полный source registry. Создание новых нод/связей, импорт изображений в source nodes и AI execution пока отключены в импортированном документе, чтобы не записывать несовместимые native records. Native standalone canvas сохраняет прежние возможности.

Загрузка/переключение workspace меняет image-load generation: результаты старых worker tasks не применяются к новой сцене. Правка текста/selection освобождает прежнюю GPU node texture вместо накопления каждой версии. При открытии другого проекта очищается render cache без пересоздания устройства; переключение вкладок сохраняет cache. Session autosave, общий VRAM budget и AssetStore остаются следующими задачами.

Итог второго блока: **15/15 CTest passed**. Добавлены:

| Тест | Дополнительное подтверждение |
|---|---|
| `workspace_roundtrip` | PMC 27 типов/PMP 3 вкладок проходят projection→snapshot→file round-trip; selection не меняет JSON; string/render IDs не пересекаются между вкладками. |
| `workspace_edit` | Text/note Unicode edits, отдельные Undo по вкладкам, сохранение вложенного note payload/settings/catalogs, markSaved и отказ правки неподдерживаемого типа. |
| `workspace_camera` | React/native transform, viewport resize без dirty state, pan и сохранение исходной точности неизменённой оси/unknown position metadata. |
| `workspace_delete` | Delete/Undo/Redo и Clear/Undo возвращают исходные nodes/edges/groups, не теряя cache. |
| `workspace_validation` | Unknown nodes и dangling edges сохраняются; неотображаемая геометрия отклоняется без замены рабочего workspace. |
| `workspace_ui_smoke` | Реальное скрытое окно: загрузка 3 вкладок, binding scene/history, правка через QPlainTextEdit, сохранение PMP, Undo и отказ invalid JSON. 8 последовательных правок с render loop не увеличивают число GPU node textures. |

Evidence второго блока: [WORKSPACE_CTEST_LAST_RUN.txt](evidence/WORKSPACE_CTEST_LAST_RUN.txt), [WORKSPACE_BUILD_LAST_RUN.txt](evidence/WORKSPACE_BUILD_LAST_RUN.txt). Первый результат 9/9 оставлен как исторический evidence. Это функциональные проверки, не screenshots/visual diff и не performance benchmark.

DAT002 расширен до трёх вкладок с GUI load/save; DAT006 — до транзакционного GUI open; DAT007 — до безопасной проекции unknown type; CAN016 — до source-compatible delete/restore. Полная приёмка этих IDs зависит от остальных сценариев/настоящих assets и ещё не закрыта. M0/M1 gates остаются открыты, M2 пока не выполнялся. Точная копия React UI и функции остальных нод не заявляются.

## Панель вкладок при запуске

Панель теперь видна сразу, включая native canvas без загруженного PMC/PMP. Кнопка «+» и Ctrl+T создают и активируют пустую вкладку. Меню «Вкладки» содержит создание, переход вперёд/назад (Ctrl+Tab / Ctrl+Shift+Tab) и список вкладок. Длинные названия сокращаются, доступны кнопки прокрутки. Все вкладки используют один CanvasWidget и один D3D11 device/renderer.

Native вкладки удерживают отдельные scene/camera/history, пути сохранения и признаки изменений. Переключение сохраняет содержимое и Undo/Redo; незавершённая загрузка изображений возобновляется при возврате. Перед заменой проекта или закрытием проверяются изменения во всех native вкладках. Native `.pmproj` по-прежнему сохраняет текущую вкладку отдельным файлом; сохранение всех native вкладок одним проектом и восстановление сессии ещё не перенесены.

В PMP новая вкладка добавляется в общий документ и сохраняется вместе со всеми существующими вкладками, settings/catalogs и unknown metadata. Добавление второй вкладки к PMC переводит рабочий документ в PMP; полный исходный PMC остаётся state первой вкладки. Новые source вкладки имеют defaults из `hooks/useTabs.ts:createNewTab`: пустые nodes/connections/groups/cache, counter=0, scale=1, translate=(0,0). Их нодовые редакторы остаются ограничены текущим состоянием переноса.

Release пересобран: **16/16 тестов прошли**. `workspace_add_tab` проверяет PMC→PMP, неизменность существующих записей и file round-trip. Native GUI smoke нажимает «+», вызывает menu actions и проверяет независимые scenes/cameras/history и сохранение native вкладки. Workspace GUI smoke добавляет четвёртую вкладку кнопкой, сохраняет PMP и возвращается к прежнему канвасу. Evidence: [TAB_PANEL_BUILD_LAST_RUN.txt](evidence/TAB_PANEL_BUILD_LAST_RUN.txt), [TAB_PANEL_CTEST_LAST_RUN.txt](evidence/TAB_PANEL_CTEST_LAST_RUN.txt). Визуальное совпадение с React этой проверкой не подтверждается.

## Нативные форматы

По запросу пользователя GUI сохраняет `.pmpx` (все вкладки, порядок, названия, activeTabId) и `.pmcx` (текущий канвас). Старые PMP/PMC и ранний `.pmproj` остаются только для импорта. NativeFormat v1 содержит собственный type/version и явное представление импортированных records; исходные React payloads сохраняются полностью. SceneSerializer поддерживает JSON encode/decode без промежуточных файлов. Загрузка всех вкладок проходит staging до замены рабочего проекта. Схема: [NATIVE_FILE_FORMATS_RU.md](NATIVE_FILE_FORMATS_RU.md).

Текущий результат: **17/17 тестов прошли**, включая новые native format tests и GUI save/open/export для native и импортированных проектов. Evidence: [NATIVE_FORMATS_BUILD_LAST_RUN.txt](evidence/NATIVE_FORMATS_BUILD_LAST_RUN.txt), [NATIVE_FORMATS_CTEST_LAST_RUN.txt](evidence/NATIVE_FORMATS_CTEST_LAST_RUN.txt). Полный UI/functional parity и упаковка assets ещё не заявляются.

## Рабочие текстовые ноды

Следующий блок продолжает M1 (данные/команды) и готовит M2 (точный UI-прототип). В верхней панели появились «+ Текст» и «+ Заметка». Нода создаётся в центре видимой области и выбирается для редактирования. Правый редактор доступен и в native вкладках, и в импортированных проектах. Ввод коммитится перед сохранением, переключением вкладки, сменой выбора и потерей фокуса; Undo/Redo синхронизирует редактор с нодой.

Native текст правится командой EditNodeTextCommand. Native фабрика создаёт пустые TEXT_INPUT 460×300 и NOTE 460×660 с header=40; убраны демонстрационные строки и неверный prefix input TEXT_INPUT. Native text имеет обычный output с пустым handle ID. Остальные виды/динамические порты пока не унифицированы с registry.

ProjectWorkspace создаёт исходные TEXT_INPUT/NOTE records со строковыми UUID, точными размерами и NOTE JSON defaults `{text:"",references:[],activeTab:"note"}`. Создание и текстовые правки входят в историю вкладки. Undo создания восстанавливает исходные records/counter; Redo возвращает ту же ноду. Команда держит weak reference на вкладку, чтобы history не образовывала цикл владения. Новые records сохраняются в retained payload `.pmpx/.pmcx` вместе с существующими metadata/settings/catalogs/cache.

**18/18 проверок прошли**. `workspace_create_text` проверяет defaults/размеры, create/edit/Undo/Redo, сохранность чужих данных, отсутствие цикла владения и native текстовый round-trip. GUI smoke проверяет toolbar, ввод Unicode, flush перед tab switch, Undo/Redo и `.pmcx` save/open; импортированный GUI — создание обеих нод, правку и `.pmpx` save. Evidence: [TEXT_NODES_BUILD_LAST_RUN.txt](evidence/TEXT_NODES_BUILD_LAST_RUN.txt), [TEXT_NODES_CTEST_LAST_RUN.txt](evidence/TEXT_NODES_CTEST_LAST_RUN.txt).

Это рабочий редактор, а не закрытие M2/N01/N19. Далее: точная геометрия и chrome TEXT_INPUT, редактор в карточке, clipping/focus/IME/DPI и source visual baseline. Библиотека промптов, диктовка, NOTE references/style, полный registry портов и остальных 25 типов остаются по общему плану. M0/M1 gates пока не закрыты.

## M2: нативный ввод внутри карточки

`src/ui/NodeTextOverlay.h/.cpp` реализует один живой QPlainTextEdit с native child HWND поверх CanvasWidget/D3D11. Он прикрепляется к выбранной редактируемой TEXT_INPUT/NOTE; остальные ноды продолжают отображаться retained GPU textures. Размер/позиция вычисляются в логических координатах камеры и обновляются после frame. Стиль меняется при zoom, geometry/mask — только при отличиях, окно не поднимается в z-order на каждом кадре.

Overlay обрезается границами viewport и вычитает прямоугольники перекрывающих entities с большим z-order. Полностью скрытые, свёрнутые, удалённые ноды и zoom<35% не держат видимый редактор. Режим far zoom пока упрощённый, не весь source LOD contract. Карточку можно перемещать за header; middle/Alt+left pan пересылается канвасу. Wheel внутри поля прокручивает текст без перехода к canvas zoom на границе scroll; Ctrl+wheel пересылается канвасу.

Inline и боковой редактор синхронизированы с одним pending buffer. Debounce=300ms взят из `components/DebouncedTextarea.tsx`; blur/save/tab switch/selection flush остаются немедленными. Ctrl+Z / Ctrl+Shift+Z / Ctrl+Y внутри inline поля работают через историю вкладки. Новый текстовый узел фокусирует inline control. Renderer TEXT_INPUT и overlay используют согласованный body rectangle, bg-input=#18202f, 14px текст и padding=8; исходные toolbar/header/fonts пока не полностью перенесены.

**20/20 проверок прошли**. Два новых GUI теста запускаются с QT_SCALE_FACTOR=1 и 2. Они проверяют отдельный native child HWND, camera mapping, zoom, pan, mask у края viewport, перекрытие другой нодой, collapse/far zoom, wheel routing, QInputMethodEvent preedit/commit, Unicode, фактический debounce, клавиатурный Undo/Redo, save/tab flush и delete/restore. Настоящий ввод через установленный Windows IME, clipboard/context popup поверх реального окна и полноэкранные D3D screenshots ещё требуют ручной/visual приёмки. Эти smoke-тесты не заменяют source visual diff или FPS benchmark.

Снимки самого поля при 1×/2× просмотрены; кириллица, китайские символы и emoji отображаются. Evidence: [INLINE_EDITOR_BUILD_LAST_RUN.txt](evidence/INLINE_EDITOR_BUILD_LAST_RUN.txt), [INLINE_EDITOR_CTEST_LAST_RUN.txt](evidence/INLINE_EDITOR_CTEST_LAST_RUN.txt), [inline-editor-1x.png](evidence/inline-editor-1x.png), [inline-editor-2x.png](evidence/inline-editor-2x.png).

Следующий срез M2: общий header с rename/collapse/delete и точные tokens/fonts/icons, далее функциональные TextInput toolbar/library actions. Полный M2 gate и N01/N19 пока открыты.

## M2: интерактивный header

`NodeHeaderOverlay` добавляет один native header к выбранной карточке, включая импортированные и пока не редактируемые типы. Слева находится collapse/expand, справа — rename и delete. Rename открывает inline QLineEdit: Enter/blur применяет trimmed непустое имя, Escape отменяет; пустое имя не создаёт команду. Двойной щелчок по header сворачивает/разворачивает, как `useNodeGestures.ts`; кнопки не начинают drag. Перемещение за title/header пересылается существующей обработке канваса с учётом pinned state. REROUTE_DOT сохраняет отдельное компактное представление.

Нативные vector icons рисуются QPainter с devicePixelRatio; font/geometry/icon size следуют zoom. Header использует viewport/occlusion mask и остаётся доступным у свёрнутой карточки; inline body в этом случае скрывается. Renderer прекращает рисовать content свёрнутой ноды. Пока реализованы три действия, не полный набор NodeHeader React; темы/fonts/icons и visual diff остаются открытыми.

`RenameNodeCommand` и `CollapseNodeCommand` работают с native/source projection через общий NodeEntity. Collapse обновляет spatial index и layout портов, сохраняет expandedHeight, Undo/Redo возвращает состояние. Source projection теперь разделяет HEADER_HEIGHT=40 и COLLAPSED_NODE_HEIGHT=44, как исходный nodeUtils; неизменённые source JSON records остаются прежними. Delete использует существующий DeleteEntitiesCommand, возвращающий incident edges и слои.

Pending body коммитится перед header action, pending title — перед сохранением, сменой вкладки/выбора и закрытием. `.pmpx/.pmcx` сохраняют title/collapsed state/expandedHeight; settings/catalogs/cache/unknown fields imported records сохраняются.

**21/21 тест прошёл**. `node_header_commands` проверяет rename/collapse/delete Undo, incident edges, точное восстановление native JSON, spatial index и source snapshot round-trip. GUI при DPI=1/2 нажимает кнопки, проверяет Enter/Escape/пустое имя, body/title flush, collapsed save, double-click и Undo/Redo в native и imported workspace. Снимки header просмотрены; это не полный screenshot comparison с React.

Evidence: [NODE_HEADER_BUILD_LAST_RUN.txt](evidence/NODE_HEADER_BUILD_LAST_RUN.txt), [NODE_HEADER_CTEST_LAST_RUN.txt](evidence/NODE_HEADER_CTEST_LAST_RUN.txt), [node-header-native-1x.png](evidence/node-header-native-1x.png), [node-header-source-2x.png](evidence/node-header-source-2x.png).

Далее: функциональные local header actions copy/paste/clear/duplicate, полный registry текстовых портов и toolbar/library для TEXT_INPUT. M2 gate и N01/N19 пока не закрыты.
