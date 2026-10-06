# План рефакторинга нативного C++ приложения

Дата: 6 октября 2026 года. Рабочая копия: `D:\Projects\Prompt-Modifier-v2`.

Цель: упростить чтение и дальнейшее редактирование кода с сохранением текущего функционала, форматов документов, UI и сетевых контрактов.

## 1. Область и ограничения анализа

Проверены структура проекта, CMake, объявления классов, крупные обработчики событий, ветви исполнения узлов, renderer, сохранение документов и существующие тесты. Это статический архитектурный аудит; сборка, тесты, профилирование и ручная проверка UI в рамках подготовки этого плана не запускались. Наличие теста не означает, что текущая рабочая копия проходит его.

Инвентаризация включает 194 C++ файла в `src`, `tests`, `tools`: 48 382 физических строки, включая комментарии и пустые строки. Каталоги сборок, dist, шрифты и эталон React исключены. Полный список с количеством строк, размером, временем изменения, SHA256 и количеством строк длиннее 180 символов: `CPP_SOURCE_INVENTORY_2026-10-06.json` рядом с этим документом. Размер файла характеризует сложность сопровождения; фактическая стоимость CPU/GPU требует отдельного измерения.

Рабочая копия содержит существующие незакоммиченные изменения, включая MainWindow, SettingsDialog, CanvasTextController, tray и ресурсы. Во время аудита извне изменились NodeUiRenderer и NodeLayout: renderer вырос с 4289 до 4442 строк. Числа ниже относятся к сохранённой инвентаризации, которая не является атомарным снимком всех файлов. Перед реализацией сверить SHA256 затрагиваемых файлов и повторно прочитать отличия. Не откатывать и не включать чужие изменения в рефакторинг без отдельной проверки.

Существующие README и миграционные документы могут описывать более раннее состояние. Например, актуальный SceneSerializer уже содержит `importReactCanvas`, а MainWindow — `loadReactProject`; нельзя строить план только по описанию ограничений в README.

## 2. Кандидаты и приоритеты

P1 — основные кандидаты; P2 — следующий этап; P3 — локальное улучшение по необходимости. Приоритет отражает пользу, а порядок реализации учитывает риск.

| Файл | Строки | Приоритет | Причина и предлагаемая граница |
| --- | ---: | --- | --- |
| `src/canvas/CanvasWidget.cpp` | 7616 | P1 | Один QWidget объединяет D3D lifecycle, жесты, hit testing, UI узлов, вызовы сервисов, clipboard и экспорт. Выделить взаимодействие canvas, обработчики семейств узлов, действия и передачу данных. |
| `src/rendering/NodeUiRenderer.cpp` | 4442 | P1 | Общая рамка, текст, изображения, 3D/Batch и почти вся отрисовка узлов внутри одной функции. Выделить painters семейств и общий render context; оставить cache/texture orchestration в фасаде. |
| `src/app/ImageEditorModal.cpp` + `.h` | 1791 + 360 | P2 | В двух файлах три QWidget-класса: ColorPickerWidget, MaskPaintCanvas, ImageEditorModal. Сначала отдельные файлы классов; затем документы, жесты и композиция raster canvas. |
| `src/app/MainWindow.cpp` | 1547 | P2 | setupUI, меню, вкладки/JSON snapshots, результаты генерации, autosave, оконные Win32 события. Выделить workspace/session, маршрутизацию результатов, UI composition. |
| `tests/ImageContractTests.cpp` | 1350 | P1, инфраструктура | Один main объединяет много независимых контрактов; 98 строк длиннее 180 символов. Разделить по контрактам, сохранив каждую проверку и диагностику. |
| `src/services/GraphExecutionEngine.cpp` | 849 | P1 | processNextNode содержит большую цепочку типов узлов, сбор входов и async callbacks. Разделить планирование, разрешение входов и исполнителей, сохранив snapshot и run guards. |
| `src/core/text/TextNodeStates.cpp` | 767 | P3 | Семь моделей состояния и JSON/legacy адаптация. Разнести по типам; общие helpers только для действительно одинаковых правил. |
| `src/app/NodeInspectorDialog.cpp` | 764 | P2 | Инспектор разных типов узлов. Выделить панели семейств, сохранить apply/accept и текущий путь записи состояния. |
| `src/app/ComfyWorkflowModal.cpp` | 697 | P3 | Кандидат на выделение editing/validation/presentation после стабилизации основных файлов. Не менять протокол Comfy в рамках UI-разделения. |
| `src/canvas/NodeEntity.cpp` + `.h` | 696 + 572 | P2, поздний | Общая модель содержит специфичные свойства многих узлов. Вводить типизированные адаптеры постепенно, сохраняя public API, dirty/version и serialization. |
| `src/canvas/CanvasTextController.cpp` | 695 | P2, осторожно | Управляет editing session, вводом и историей. Проверить клавиатуру, IME, focus и commit boundaries до выделения блоков. Уже есть незакоммиченные изменения. |
| `src/app/AppHeader.cpp` | 679 | P3 | UI composition и многочисленные действия. Разделять после MainWindow, не дублировать слой управления вкладками. |
| `src/serialization/SceneSerializer.cpp` | 642 | P1 по риску, P2 по порядку | Native serialization, React import, restore и clipboard/paste в одном классе. 28 строк длиннее 180 символов, максимальная — 905 символов. Нужны codecs/adapters с неизменной схемой. |
| `src/canvas/NodeFactory.cpp` | 624 | P2 | Defaults/ports разных типов узлов. Семейства factory functions или явные descriptors, без смены enum/defaults/port IDs. |
| `src/services/GeminiClient.cpp` | 611 | P2 | Выделять builders и response decoding отдельно от транспорта; payload сравнивать на fixtures. |
| `src/canvas/NodeLayout.cpp` | 506 | P1 как зависимость | Общий источник геометрии нужен для painters и hit testing. Расширять существующий модуль постепенно. |
| `src/services/BatchImageService.cpp` | 246 | P2 | Небольшой, но плотный: 35 строк длиннее 180 символов; submit/upload/poll/cancel/results/journal. Сначала форматирование, потом transport/journal/decoder при реальной пользе. |

Итого **два отдельных C++ файла ≥2000 строк**. Пара ImageEditorModal `.cpp/.h` превышает 2000 строк суммарно, но ни один файл отдельно не пересекает порог.

## 3. Главные архитектурные проблемы

### CanvasWidget

Точки входа текущего снимка: `mousePressEvent` — строка 918, `mouseMoveEvent` — 2776, `mouseReleaseEvent` — 3480, `mouseDoubleClickEvent` — 3723. Участок от начала mousePress до следующего определения занимает 1858 строк; mouseMove — 704 строки. Это размеры участков между определениями, а не точный подсчёт строк тела через C++ parser.

Внутри mousePress смешаны завершение текстового ввода, правый клик, pan, dolly zoom, cutter, marquee, header/ports и действия конкретных узлов. Есть ранние return и несколько пересекающихся состояний. Простое изменение порядка handlers может менять поведение даже при одинаковом коде каждого блока.

Предлагаемые части:

- `CanvasInteractionContext`: координаты, кнопки/modifiers, доступ к существующим scene/camera/history, запрос перерисовки и сообщений. Ограниченный API вместо передачи всего CanvasWidget всем новым классам.
- `CanvasInteractionController`: маршрутизация существующих press/move/release и жизненный цикл жестов. Сначала сохранить существующие flags; переход на явный enum/variant состояния — отдельный этап после проверок.
- `CanvasSelectionActions`, `CanvasClipboardActions`, `CanvasExport`: выделение/align, copy/paste/duplicate, импорт/экспорт. Qt dialogs остаются в UI слое, чистые преобразования могут уйти в services.
- `ImageInputInteraction`, `ImageEditorInteraction`, `ImageOutputInteraction`; отдельно `TextNodeInteraction`, `SequenceNodeInteraction`, `ThreeDNodeInteraction`, `BatchPrepareInteraction`, `ComfyNodeInteraction` по мере извлечения.
- `NodeActionController`: UI запуск через существующие services/plans. Не вводить второй движок генерации и не подменять ImageExecutionService/GenerationQueue.

На переходном этапе допустимы несколько `.cpp` с методами того же CanvasWidget, если это уменьшает размер review. Это промежуточная организация; окончательная задача — уменьшить число обязанностей класса. Не использовать включение `.cpp`, повсеместный friend или универсальный context с полным доступом к private state.

### NodeUiRenderer и общая геометрия

`renderNodeImage` начинается на строке 311 и почти доходит до конца файла: более 4000 строк. Switch содержит ветви ImageInput, ImageEditor, ImageOutput, GeminiChat, text/sequence, 3D и BatchPrepare. Это главный кандидат на механическое извлечение функций.

Предлагаемые части: `NodeChromePainter` (body/header/ports/border/grip), `NodeTextFieldPainter`, `ImageInputNodePainter`, `ImageEditorNodePainter`, `ImageOutputNodePainter`, `TextNodePainter`, `SequenceNodePainter`, `ThreeDNodePainter`, `BatchPrepareNodePainter`, `ComfyNodePainter`. Фасад NodeUiRenderer сохраняет public API, content hash, invalidation и загрузку D3D texture. Для первоначальной диспетчеризации достаточно явного switch с короткими вызовами; динамический plugin registry здесь необязателен.

`NodePaintContext` передаёт QPainter, геометрию, шрифты/цвета, selected/hovered и текстовую сессию. Каждый painter обязан сохранить `save/restore`, clipping, масштабы, порядок слоёв и ранние выходы. Сначала извлечь функции с прежними координатами; затем объединять геометрию с hit testing через NodeLayout. Не совмещать перенос и новый UI design.

Renderer сейчас создаёт QImage с масштабом 4× и кэширует текстуры по состоянию. Изменение scale, hashing, mipmap behavior или cache policy — отдельная оптимизация после профилирования. Меньше строк не гарантирует более быстрый renderer.

### GraphExecutionEngine

`processNextNode` начинается на строке 139; файл заканчивается на 849. Он одновременно собирает PortValue/roles, выбирает исполнителя, отправляет запрос, пишет outputs и продолжает pipeline.

Предлагаемые части: `GraphExecutionPlanBuilder` (dependency closure/topological order и cycle/dangling checks), `NodeInputResolver` (порты, роли A/B/mask, relay, multi outputs), `GraphRunContext` (snapshot/configurations, origins, scene lifetime, runVersion, cancellation и completion), исполнители семейств узлов. Facade сохраняет executeGraph/cancelExecution и существующие signals.

Извлекать сначала синхронные простые узлы, затем текстовые async, затем image/editor/Comfy/3D. Не менять последовательный порядок исполнения или модель параллелизма одновременно с разделением. Общий completion helper допускается только после фиксации текущего порядка signals/callbacks и проверки однократного завершения.

### MainWindow, документы и модель

`setupUI` начинается на строке 115; следующий метод createMenus — 577. Кроме assembly UI здесь сохраняются snapshots неактивных вкладок, а applyImageResult обновляет активную scene либо JSON неактивной вкладки. Это два разных пути одного контракта; их надо проверять вместе.

Выделить `WorkspaceSessionController` для вкладок/состояния, `WorkspaceCodec` для project wrapper, `GenerationResultRouter` для document/node/frame/token, `MainWindowUiBuilder` для composition, `WindowFrameController` для Win32 frame interactions при необходимости. QObject ownership/parent, connection context и порядок уничтожения сохранить.

SceneSerializer разделить на `NativeCanvasCodec`, `ReactCanvasImporter`, `NodeStateCodec`, `ClipboardSceneCodec`. Сохранить facade и текущие return/error semantics. Atomic save остаётся через QSaveFile. Изменение схемы, repair policy при повреждённом JSON и перенос assets требуют отдельных задач.

NodeEntity пока остаётся общим носителем данных. Существующие ChatNodeState/TextNodeStates/SequenceNodeStates/BatchPrepareNodeState служат образцом адаптеров. Не начинать с переписывания всех properties или замены наследования: это затронет UI, renderer, сервисы, импорт и документы одновременно.

ImageEditorModal — отдельный raster/mask редактор. Его разделение не заменяет рефакторинг основного AI Image Editor узла в CanvasWidget и NodeUiRenderer.

## 4. Порядок выполнения и критерии завершения

| Этап | Работа | Проверка/условие завершения |
| --- | --- | --- |
| R0 | Сверить inventory и рабочие изменения, зафиксировать исходное поведение, открыть копии representative проектов, снять UI baseline и performance measurements. | Свежая сборка и перечень фактически пройденных/упавших checks; существующие проблемы записаны отдельно. Изменения извне согласованы с новым snapshot. |
| R1 | Организовать ImageContractTests по сценариям; убрать плотные compound statements локально в затрагиваемом коде. | Все исходные проверки сохранены и исполняются; количество assertions само по себе не критерий. Диагностика указывает сценарий. |
| R2 | Извлечь общие drawing helpers и painters, начиная с простых TextInput/Note, затем ImageInput/ImageEditor. | Одинаковое отображение всех извлечённых типов; сравнение baseline, hit testing и cache invalidation. После каждого семейства приложение собирается. |
| R3 | Выделить действия clipboard/export/selection и обработчики семейств из CanvasWidget. AI Image Editor первым среди сложных узлов. | Сохраняются click precedence, жесты, focus, Undo/Redo, frame indices и сигналы UI. |
| R4 | Свести совпадающую геометрию painters/hit testing в NodeLayout; затем выделить interaction controller и состояние жестов. | Нажатия совпадают с отрисованными контролами на разных zoom/DPI; resize и crop не меняют смысл координат. |
| R5 | Выделить план/входы/исполнителей GraphExecutionEngine. | Порядок узлов, outputs, cancel, late callbacks и completion совпадают; циклы не отправляют запросы. |
| R6 | Выделить workspace/result routing MainWindow и codecs SceneSerializer. | Active/inactive tabs, project/canvas/React import, clipboard и restore проходят fixtures и smoke. |
| R7 | Разделить классы ImageEditorModal, panels инспектора, семейства factory/state; упорядочить Batch/Gemini helpers. | У каждого блока локальные contract checks; UI и payload/journal schema сохранены. |
| R8 | Упорядочить CMake targets и удалить подтверждённо недостижимое дублирование. | App, runner и каждый test target собираются из корректного набора sources; старые fixtures не потеряны. |

Каждый этап разбивать на маленькие reviewable изменения: одно семейство/ответственность, сборка, targeted checks, затем запись результата. При авторизованном ведении Git — отдельный checkpoint каждого завершённого блока; в текущем аудите commits не создавались. Массовое форматирование всего дерева и функциональные исправления выносить из механического переноса.

Ориентиры, а не формальные запреты: orchestration функции примерно до 80–150 строк, handlers обычно до 100–200; специализированные `.cpp` преимущественно до 400–1000 строк; CanvasWidget facade порядка 800–1500 строк; NodeUiRenderer facade порядка 150–400 строк. Если разделение создаёт бессмысленные wrappers, ориентир пересмотреть. Метрика успеха — локальность следующего изменения, понятные зависимости и проверенная совместимость.

## 5. Контракты, которые должны сохраниться

1. **Документы:** version/format, NodeKind значения, port IDs и типы, properties/legacy keys, collections, sparse frame indices, camera, size/collapse/pin; project содержит все вкладки, canvas — одну; persisted и transient task state сохраняются по текущим правилам.
2. **AI Image Editor:** отдельные A/B, маска, selected/checked frames, страницы, prompts, модель/resolution/quality/format, output order, metadata и оригинальные изображения. Preview не становится источником export/API.
3. **Взаимодействие:** порядок early return и hit testing, modifiers, focus/IME/caret/selection/scroll, flush при смене вкладки/сохранении, pan/zoom/selection/cutter/reroute/resize/crop/orbit, clipboard и Undo/Redo по существующим операциям.
4. **Асинхронность:** document/node identity, generation_token/originToken, scene lifetime, weak pointers/QPointer, runVersion, QObject context и отмена. Результат старого запуска не изменяет новый узел с совпавшим ID. Completion/signals не удваиваются.
5. **Сервисы:** payload, timeouts, HTTP request count, порядок polling/cancel, remote IDs, journal и восстановление. Автоматически не повторять оплачиваемый POST при потерянном acknowledgement; это правило уже явно присутствует в BatchImageService.
6. **Отдельные настройки:** не объединять server download, auto-insert и autosave при выделении нового controller; сохранять существующую независимость доступных действий/настроек.
7. **Ресурсы:** D3D initialization/resize/cleanup order, texture keys/hash/invalidation, QPainter state, timer и signal connections. Повторный connect или второй timer не возникает из-за нового слоя.

## 6. Проверки и пробелы текущей инфраструктуры

Текущий CMake регистрирует восемь CTest checks:

- `shared_image_execution`
- `comfy_http_protocol`
- `generation_queue_lifecycle`
- `image_and_document_contracts`
- `batch_http_protocol`
- `in_node_text_editor`
- `tripo_http_protocol`
- `native_workspace_smoke`

`tests/MigrationTests.cpp`, `src/document/ReactDocument.*`, `src/document/ProjectWorkspace.*` и `src/ui/*` существуют, но не перечислены в текущем CMake. Это кандидаты на аудит legacy/alternate implementation, а не основание сразу удалить их. MigrationTests не участвует в текущих восьми CTest checks; прежде чем подключать, выяснить применимость контрактов к действующему документному пути и наличие fixtures.

`InNodeTextEditorTests` использует assert; CMake для MSVC уже задаёт `/UNDEBUG`. При реорганизации сохранить исполняемость этих проверок в Release. В ImageContractTests используется check с исключением, поэтому отключение NDEBUG не превращает его проверки в no-op.

Практический baseline перед реализацией:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools/build-native.ps1 -BuildDirectory build-refactor-baseline -Test
```

Отдельная build directory помогает проверить исходное состояние независимо от ранее собранных binaries. Не принимать зелёный запуск старого exe за подтверждение текущего исходника. Скрипт собирает Release с MSVC/Qt; наличие компилятора и актуальную конфигурацию проверить при запуске.

Необходимые новые проверки по мере изменения:

| Область | Сценарии | Уровень |
| --- | --- | --- |
| Layout/render/input | Все извлечённые типы, hover/selected/collapsed, текстовая сессия, страницы A/B/outputs, разные размеры/zoom/DPI. | Geometry checks + baseline изображения при фиксированных fonts/DPI; допустимый pixel tolerance задаётся явно. |
| Canvas gestures | Click precedence, порты/провод/header, move/resize/crop, modifiers, отмена/focus loss, Undo/Redo, drag/drop originals. | UI integration/manual, чистые операции — unit tests. |
| Graph | Цикл, dangling dependency, target ancestors, несколько входов, image roles, multi-output Comfy, cancel/restart, удаление/замена origin. | Fake providers/network, deterministic callback tests. |
| Workspace | Active/inactive tab result, закрытие вкладки во время задания, autosave, save/reopen, IDs, unknown properties, clipboard remap. | Fixtures + integration, сравнение semantic JSON вместо byte order. |
| Batch | Inline/upload, dropped create acknowledgement, poll backoff, cancel, journal restore и outputs. | Существующие protocol tests + недостающие сценарии. Без реальных платных запросов. |
| Raster modal | Brush/eraser/rectangle/transform, zoom anchors, undo/redo, mask polarity, alpha/composite, apply/cancel. | Pixel/gesture checks + manual. |
| Performance | Idle canvas, drag/zoom, cache hit/miss, крупный граф и AI Editor с многостраничными кадрами. | До/после на одинаковом fixture и конфигурации: frame time, allocations/texture uploads, memory. |

Порог допустимой performance регрессии определить по реальному baseline, а не придумать без измерений. UI smoke и unit tests не заменяют проверку видимого совпадения; paid providers отдельно от структурного рефакторинга.

## 7. Готовность результата

Рефакторинг завершён, когда выделенные модули имеют ясные обязанности и ограниченные зависимости, существующие API/форматы сохранены, все согласованные сценарии пройдены на свежей сборке, baseline/performance сравнение приложено, а оставшиеся ограничения указаны явно. Не обещать полное сохранение функционала исключительно на основании уменьшения файлов или успешной компиляции.

Первый реализационный шаг: R0/R1, затем небольшое извлечение renderer helper и простого painter; после успешного сравнения — AI Image Editor painter и handler. Это даст проверяемый образец для остальных семейств до изменения больших input/async state machines.
