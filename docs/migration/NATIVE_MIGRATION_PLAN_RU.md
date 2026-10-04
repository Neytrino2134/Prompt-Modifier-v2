# Полный план переноса Prompt Modifier 0.2.9 в C++ / Windows / Direct3D 11

Дата: 1 октября 2026. Исходник: D:/Projects/Prompt-Modifier-v2-Codex/prompt-modifier-0.2.9-electron-css-vite.
Целевой проект: D:/Projects/Prompt-Modifier-v2-Codex.

Уточнение пользователя от 2 октября 2026: новые нативные документы сохраняются в `.pmpx` (все вкладки проекта) и `.pmcx` (отдельный канвас). Старые `.PMP/.PMC` служат для импорта. Это уточнение заменяет прежние требования о сохранении старых форматов из native GUI; контракты чтения и сохранения импортированных данных остаются обязательными. Схема и проверки: [NATIVE_FILE_FORMATS_RU.md](NATIVE_FILE_FORMATS_RU.md).

## 1. Что является результатом и как пользоваться этим ТЗ

Цель: нативное Windows x64 приложение на C++20, сохраняющее пользовательский интерфейс, данные и достижимый функционал локального React/Electron исходника, с оптимизированным канвасом на D3D11. Не считать перенос завершённым после создания похожих карточек нод.

Это единый пакет требований:

- Этот файл: архитектура, общие требования, этапы, зависимости и критерии завершения.
- NODE_PARITY_RU.md: спецификация каждого из 27 типов нод.
- ACCEPTANCE_RU.md: сценарии проверки поведения, данных, внешнего вида и производительности.
- SOURCE_CONTRACTS.md: исходные типы, порты, начальные значения, размеры, hotkeys, конфигурации и IPC.
- SOURCE_INDEX.md: полный статический реестр текстовых исходников с SHA-256.
- SOURCE_SYMBOLS.md: найденные символы, JSX-обработчики, ключи переводов, настройки и события со строками исходника.
- source-audit.json: тот же реестр в машинном формате; его можно использовать для матрицы покрытия.
- resource-manifest.json: размеры/хэши локальных изображений, locks/manifests и лицензии.
- build-source-audit.ps1: воспроизводимая генерация реестра и снимка контрактов.

Проведён статический разбор архитектуры и ключевых путей выполнения React и C++. Реестр охватывает 412 текстовых файлов исходника, 117 626 строк, 54 C++ файла и 17 025 найденных записей. Это не означает ручное построчное прочтение каждой строки или проверку каждой функции запуском. Числа относятся к фильтру скрипта: без lock-файла npm, бинарных ресурсов и сборочных каталогов; записи — не число уникальных функций.

В рамках этой задачи приложения не запускались, скриншоты не снимались, API-запросы и сборка C++ не выполнялись. Поэтому пиксельное совпадение и работоспособность внешних API не объявляются подтверждёнными. В плане предусмотрены обязательные этапы получения эталонов и выполнения проверок.

Все найденные пользовательские возможности входят в объём переноса. Отсутствие отдельного пункта для анонимного обработчика или динамического ключа в regex-реестре не исключает эту возможность из ТЗ. Перед реализацией каждого модуля прочитать соответствующие JSX, hooks, utils и сервисы по цепочке вызовов. Для проверки полноты собрать AST-реестр достижимых обработчиков, схем и импортов на первом этапе.

## 2. Правила точной копии

1. Локальный исходник этой папки — источник истины, а не README другой версии или представления о типичном node editor.
2. Переносятся layout, подписи, иконки, состояния, значения по умолчанию, hover, tooltip, disabled, loading, error, пустые состояния, прокрутка, сочетания клавиш, данные портов, форматы файлов и последствия действий.
3. Нельзя автоматически заменить кастомные панели стандартными Qt меню, редакторами или диалогами, если это меняет вид и сценарий. Системные диалоги файлов, папок и разрешений допускаются там, где Electron уже обращается к ОС.
4. Сначала сохранить поведение, затем оптимизировать внутреннюю реализацию. Не переносить React render/effect буквально в C++.
5. Все 27 нод включить в реестр; ни одна не должна завершаться generic Any-input/Any-output заглушкой.
6. Несовпадение helper, комментария, интерфейса и фактического JSX разрешать трассировкой рабочего пути. Пример: DATA_READER имеет специальный generic input в UI, хотя getInputHandleType возвращает null.
7. Ошибки потери данных, зависания, бесконечные циклы и гонки исправлять; видимый результат исправления записывать в журнал отклонений. Не воспроизводить ошибку ради формального совпадения.
8. Не добавлять новую функциональность под видом переноса. Например, финальный видеорендер не считать существующей функцией только из-за названия VIDEO_EDITOR.
9. Внешние генерации не дают побайтово одинаковых результатов. Проверять сформированный запрос, обработку ответа и дальнейшие действия; для детерминированного сравнения применять записанные ответы.
10. Не менять модель автоматически на «самую новую». Сохранить настройки и алиасы из исходника, а доступность моделей проверять отдельным адаптером при реализации.
11. Дополнительный масштаб C++ канваса допускается как сохранённая возможность каркаса, но диапазон, шаг и поведение исходника должны быть доступны как режим совместимости.
12. До фиксации эталонов нельзя обещать буквальную пиксельную идентичность: Chromium и нативная отрисовка текста различаются. Обязателен согласованный измеримый критерий сравнения из раздела 14.

## 3. Что реально уже есть в C++

| Область | Фактическое состояние | Что делать |
|---|---|---|
| Сборка | C++20, Qt6 Core/Gui/Widgets, d3d11/dxgi/d3dcompiler, CMake | Сохранить; зафиксировать toolchain и зависимости |
| Окно | QMainWindow, стандартный menubar/statusbar, dark palette | Заменить рабочий chrome аналогом AppHeader; debug-меню оставить отдельно |
| Камера | CanvasCamera, pan/zoom/frame, диапазон каркаса существенно шире React | Перевести React translate/scale правильно; разделить совместимость и расширенный диапазон |
| Сцена | CanvasEntity/ImageEntity/NodeEntity, SpatialIndex, выделение | Сохранить геометрию и индекс; добавить документы, группы, стабильные IDs |
| Ноды | NodeKind: 10 конкретных типов + Custom; специализированные фабрики для 6 | Реализовать все 27 с точными схемами; текущие карточки не равны функциональным нодам |
| Порты | Собственные in_prompt/out_prompt и типы Prompt/Modifier/Any | Не совпадают с React text/image/character_data/video/audio и handleId; нужен адаптер |
| Связи | ConnectionEntity, команды добавления/удаления, ConnectionRenderer | Дополнить reconnect/cutter/reroute/динамическими портами и семантикой данных |
| Карточки | NodeUiRenderer рисует QPainter в QImage, затем GPU texture | Временный snapshot-renderer; отделить интерактивный UI, заменить постоянную растеризацию |
| История | CommandHistory, EntityCommands/ConnectionCommands | Расширить на контент, группы, вкладки и составные операции; не ломать существующий undo |
| Изображения | Async ImageLoader, ThumbnailCache, ClipboardService, TextureManager | Развить в AssetStore с версиями, лимитами и жизненным циклом |
| Сохранение | SceneSerializer version=1, camera и entities | Критический пробел: load создаёт только ImageEntity; содержимое нод и связи не сериализуются |
| Производительность | HUD/benchmark, периодический QTimer 8 ms | Не считать заявленные FPS измеренными; убрать лишние кадры, добавить реальные метрики |
| AI/медиа/облако | Соответствующих полноценных подсистем в списке src нет | Реализовать отдельными сервисами, не в CanvasWidget |

Точные файлы: src/app/MainWindow.cpp, src/canvas/NodeFactory.cpp, src/canvas/NodeEntity.h,
src/serialization/SceneSerializer.cpp, src/rendering/NodeUiRenderer.cpp,
src/rendering/TextureManager.h, src/rendering/D3D11Device.cpp, src/canvas/CanvasWidget.cpp.

Обнаруженные технические риски каркаса:

- Ключ node texture включает размер, selection, hover и content hash: новые состояния создают новые ресурсы. В TextureManager есть lastUsedFrame и removeTexture, но автоматический LRU в просмотренном интерфейсе/пути не реализован. Нужны ограничение памяти и замена устаревших вариантов.
- NodeUiRenderer пересчитывает hash из строк и properties при запросе texture. Для больших JSON и множества видимых нод заменить это на явные revision counters.
- QPainter snapshot выполняется на пути подготовки отображения ноды. Большие редакторы и частое редактирование могут вызвать CPU spikes.
- renderNodeImage использует фиксированный supersampling 2x. Масштаб/DPI/зум должны определять нужный уровень детализации, а не один огромный bitmap для всех случаев.
- ConnectionRenderer перебирает связи; добавить spatial culling связей и dirty geometry.
- D3D11Device::endFrame не обрабатывает результат Present. Нужны device-lost, occlusion и восстановление ресурсов.
- resize должен освобождать также привязки к back buffer перед ResizeBuffers и обрабатывать неуспех без утраты сцены.
- Включён SRC_ALPHA blend; при добавлении D2D/premultiplied alpha разделить режимы смешивания, иначе появятся ореолы.
- ID числовые в каркасе и строковые в React. Нельзя преобразовывать строки напрямую в числа и терять ссылки.

## 4. Архитектура целевого приложения

Базовое решение: продолжить существующий C++20 + Qt6 проект. «Нативное» здесь означает без Electron, Chromium, React, WebView и JS runtime в конечном приложении. Qt используется как C++ инфраструктура окон, событий, редакторов, файлов, сети и мультимедиа. Не заменять каркас чистым Win32 без отдельного требования.

Разделить приложение:

| Слой / каталог | Назначение |
|---|---|
| src/domain | Document, Tab, Node, Group, Edge, Port, node payloads, настройки и схемы |
| src/state | DocumentStore, SettingsStore, AssetStore, операции, selection, редакционные транзакции |
| src/commands | Изменения документа с undo/redo и composite commands |
| src/graph | PortRegistry, ValueResolver, ProcessorRegistry, ChainExecutor, DependencyIndex |
| src/ui | Рабочие панели, retained UI, layout, controls, focus, popup stack, input routing |
| src/ui/nodes | Отдельные представления и контроллеры 27 типов |
| src/rendering | D3D11, GPU примитивы, текст, иконки, изображения, connection FX, cache |
| src/media | AudioCapture, playback, waveform, timeline, image operations, 3D preview |
| src/services/providers | GeminiProvider, OpenAiImageProvider, TripoProvider и HTTP transport |
| src/services | TaskScheduler, BatchManager, notifications, clipboard, downloads, DriveSync |
| src/persistence | Совместимость PMC/PMP/CHAR/JSON, SessionStore, миграции и backups |
| src/resources | Шрифты, иконки, локали, темы, prompts, model catalog, sound presets |
| tests | Контрактные fixtures, replay, UI сценарии, image diff и benchmarks |

Не переносить AppContext.tsx в один огромный singleton. Разделить глобальные настройки, состояние конкретного документа, временные UI состояния и длительные операции.

Предлагаемые зависимости:

- Оставить Qt Core/Gui/Widgets; добавить Network, Sql, Multimedia, Svg по используемым модулям.
- D3D11 для канваса и 3D previews; D2D1/DirectWrite для векторного UI и текста на совместимых DXGI surfaces.
- SQLite через QtSql для каталога, сессий, очередей, истории и статистики.
- ZIP-библиотека с потоковой записью, zlib для PNG metadata при необходимости.
- glTF/GLB loader и D3D11 preview renderer; покрыть материалы и текстуры model-viewer, не только геометрию.
- Проверить лицензии Qt, шрифтов, иконок, ZIP/glTF библиотек и исходника до выпуска.

Связь D2D device context с D3D11 на современных Windows подтверждается документацией Microsoft: [Surface sharing](https://learn.microsoft.com/en-us/windows/win32/direct3darticles/surface-sharing-between-windows-graphics-apis). Детали порядка passes, форматов и alpha нужно доказать локальным prototype, это архитектурное предложение, а не измеренный результат.

### 4.1. Решение для UI на канвасе

Не создавать QWidget/ HWND на каждую ноду и каждый её элемент. Не использовать Dear ImGui как готовую замену React UI: один его стандартный стиль не обеспечит точную копию.

Целевой путь:

1. Retained UiElement дерево в логических координатах: rect, clipping, scroll, z-order, style, control state, event handlers.
2. Общие controls: Button, IconButton, CheckBox, Select, Slider, TextField/TextArea, ScrollArea, Splitter, TabStrip, Tree/List/Grid, Popup, Tooltip, Toast.
3. Панели и элементы карточек выводить как display lists на D3D11/D2D, обновлять по revision.
4. Для активного редактирования текста использовать Qt text editing backend либо специально позиционируемый editor host. Геометрия caret, selection, IME и hit-test должны совпадать с отрисовкой.
5. Редакторская модель отделена от bitmap ноды. Перемещение ноды не перерисовывает текст и не пересоздаёт GPU texture.
6. Свернутые/невидимые карточки не имеют активных тяжёлых controls и таймеров. Длительные сервисные операции остаются живы.
7. Docked panel и detached window показывают тот же NodeModel; перенос UI не создаёт дубликат данных.

Первый технический gate: рабочий prototype с текстом, выделением, буфером, кириллицей, emoji, китайским IME, dropdown и floating panel поверх D3D11, на DPI 100/150/200%. Не размножать подход на все ноды до прохождения gate.

Qt документирует ограничения stacking/focus/performance у встроенных native windows: [QWidget::createWindowContainer](https://doc.qt.io/qt-6/qwidget.html#createWindowContainer). Это ограничение конкретного механизма; не считать его доказательством невозможности любого overlay. Проверить текущий CanvasWidget HWND и выбранную композицию. При провале editor-host prototype сохранить GPU surface единым, реализовать text input backend с QInputMethod, а не переходить на WebView.

### 4.2. Данные, потоки и безопасность состояния

- Все пользовательские IDs — стабильные QString/UUID или совместимые строковые IDs. Renderer может использовать внутренний uint64 mapping.
- Persisted NodeRecord сохраняет type, title, position, size, все флаги и settings; payload — типизированный variant + unknown JSON fields.
- Node.value в React — смесь обычного текста, JSON, array, data URL. Не считать все значения объектами.
- Импорт имеет normalize/validate/convert/commit шаги; до commit старый документ не меняется.
- Geometry revision, content revision, style revision, port revision, asset revision — раздельные.
- GUI thread меняет DocumentStore. Worker threads делают decode, image operations, ZIP, parsing и расчёты; результаты применяются через queued events.
- D3D immediate context принадлежит одному render owner; worker передаёт staging/upload requests, а не делает произвольные вызовы context.
- Каждая операция несёт operationId, documentId, tabId, nodeId, frameId, исходную revision и cancellation token.
- Ответ фонового запроса после переключения вкладки применяется к исходной вкладке. После удаления/закрытия target действует явная политика, без записи в «активную ноду».
- Снимок prompt/config/refs делается при запуске. Последующее редактирование не меняет уже отправленный запрос.
- Для отмены отличать локальную отмену ожидания и отмену remote job. Нельзя обещать отмену списания только потому, что abort сетевого запроса сработал.
- Не сериализовать callback, thread, SRV, HWND, AbortController или временный blob URL.

## 5. Полная спецификация общего интерфейса

Источники: App.tsx, AppHeader.tsx, CanvasLayer.tsx, DialogLayer.tsx, Toolbar.tsx, ControlsToolbar.tsx, ViewControlsToolbar.tsx, TopRightPanel.tsx, TabsBar.tsx и все соответствующие hooks.

### UI-01. Окно и начало работы

- Собственный titlebar, название/версия, minimize/maximize/restore/close, double-click titlebar, drag.
- Always-on-top и отражение его состояния; fullscreen приложения отличается от fullscreen ноды.
- Welcome screen: старт, новый документ, восстановление сохранённого, выбор языка, информация/ссылки, анимационный фон.
- Задержки и fade-in startup из App.tsx; no-white-flash фон при старте и переключении.
- Exit/reload/home сценарии, save-before-exit, предупреждения о текущих операциях.
- Tray: close/minimize preferences, показать окно, batch status/counts, действия сохранения и выхода.
- Сохранить пользовательские подписи и credits; web hosting ссылки не превращать в системную зависимость нативного приложения.

### UI-02. Панели инструментов

- Classic/modern panel style, adaptive animation, auto-hide, compact state, расположение, отделение и drag панели согласно исходнику.
- ToolbarViewMode: full, simple, analysis, video, characters, 3d. Состав групп брать из isGroupVisible в Toolbar.tsx.
- Все группы: catalog, general, input, processing, character, output, aiTools, scripts, video, threed, games, file.
- Tools: edit/cutter/selection/reroute/zoom; snap-to-grid, smart guides, spaghetti/orthogonal line style.
- Zoom slider с исходным нелинейным преобразованием; reset и другие кнопки ViewControlsToolbar.
- History, queue, catalog/library, settings, help, statistics и debug-console entry points.
- Notification bar: 4 вида сообщений, последовательность, close, restore action; не скрыть restore под неподходящим коротким таймаутом.

### UI-03. Вкладки

- Создать/активировать/переименовать/закрыть; нормализовать activeTabId после импорта и удаления.
- Отдельно сохранять nodes, connections, groups, transform, counter и assets каждой вкладки.
- Перед сменой вкладки commit незавершённого debounced ввода; не потерять последние символы.
- Не переносить выделение, drag или pending connection случайно в новую вкладку.
- Незавершённые операции и batch корректно продолжаются в фоне, результаты приходят по tabId.
- Closing tab с активной операцией и closing last tab повторяет/безопасно уточняет исходный сценарий.
- Восстановление сессии атомарно, без перезаписи прочитанного пустым startup state.

### UI-04. Поиск и меню

- QuickSearch, QuickAdd, ConnectionQuickAdd, RadialMenu — отдельные сценарии, не один общий список.
- Поиск, категории, keyboard navigation, preview, выбор, создание у позиции pointer.
- ConnectionQuickAdd фильтрует совместимые цели и создаёт ноду вместе со связью одним действием.
- Tab-hold radial: открытие на keydown, наведение, создание на keyup, отмена при blur.
- ContextMenu: инструменты, zoom, paste, 8 quick slots, назначение slots, pinned, movable state.
- NodeAlignContextMenu, NodeDeleteConfirm, ImageDropMenu, AssignSlotMenu и text-menu.
- Popup placement у края экрана, z-order, click outside, Escape, nested submenus, capture и touch.

### UI-05. Стандартный chrome ноды

- Точная геометрия NodeView / NodeHeader / NodeHandles / NodeContent.
- Заголовок 40 логических px, content padding 12, collapsed height 44 по nodeUtils.
- Title, tooltip, rename, selected/hover/processing/error/newly-created состояния.
- Collapse, pin, hide handles, duplicate empty, duplicate with content — разные действия.
- Copy/paste value и image, clear/reset, cut all connections, delete confirmation.
- Специализированные header actions: refresh, export, save-to-catalog, download, batch results и auto-download.
- Resize handles и ограничения getMinNodeSize; splitters больших нод не смешивать с node resize.
- Bring-to-front on hover и highlight preferences, pinned не равно always-on-top окна.
- Fullscreen/focus ноды, side docking, floating docking menu.
- Все DockMode: full/left/right/tl/tr/bl/br/q1/q2/q3/q4.
- Сохранять original rect и восстанавливать при undock. Не менять world position при screen docking.
- Restricted docking types: IMAGE_EDITOR, PROMPT_SEQUENCE_EDITOR, IMAGE_SEQUENCE_GENERATOR, POSE_CREATOR, THREE_D_GENERATOR.
- Dock proxy и detached ghost имеют собственные размеры/порты из nodeUtils.
- Detached mini-app: same model, перенос actions, pin window, close/reattach, удаление исходной ноды и выход приложения.

### UI-06. Диалоги и тяжёлые панели

- SettingsDialog с all/api/llm/sound/microphone/autosave/appearance/cloud и collapsible sections.
- Draggable/floating geometry, память position/size, minTop и clamp к доступному экрану.
- ApiKeyDialog, ConfirmDialog, ErrorDialog, RenameDialog, PromptEditDialog, PermissionDialog.
- ImageViewer: gallery, next/previous, zoom/pan, resize/move/maximize, copy/download, dimensions/size.
- Raster ImageEditorModal специфицирован в NODE_PARITY_RU.md.
- HelpPanel: все реальные shortcut descriptions, tutorial, credits и ссылки.
- DebugConsole: уровни, timestamps, details, очистка; исходный буфер ограничен 200 записями.
- Tutorial state machine: создание примера, подсветка targets, ожидание AI, walkthrough групп toolbar, skip/completed.
- BottomMediaPanel: play/pause/stop/seek/volume, имя и тип активного media node; команды не гонять через serialize всего канваса.

## 6. Канвас, группы и ввод

Источники: useInteraction, useNodeGestures, useNodeDrag, useCanvasGestures, useConnectionHandling, useCanvasEvents, useGroups, useEntityActions, useNodePositionHistory.

### CAN-01. Координаты и камера

- React screen = world * scale + translate, с вычитанием canvas client origin.
- CanvasCamera каркаса хранит другое представление камеры: сделать явный преобразователь при импорте, не присвоить translate в camera position.
- Исходный useCanvas ограничивает масштаб 0.1–2.0, wheel factor pow(1.001, -deltaY), pivot находится под указателем.
- Wheel в textarea/node-view/no-drag/custom-scrollbar прокручивает элемент, а не канвас.
- Zoom tool/Z-drag, pinch, touch-pan, middle mouse и модификаторы — по effectiveTool исходника.
- Правая кнопка drag двигает Electron window; short click открывает context menu. Порог 3 px, suppression после drag 300 ms. В Windows повторить эффект через native window service.
- Reset view, zoom center и frame selection/all сохранить как разные commands.
- Large world coordinates обрабатывать camera-relative float GPU + double CPU, без дрожания далеко от origin.

### CAN-02. Выделение и геометрия

- Click, multi-select modifiers, selection rectangle, group selection, pinned/docked/detached hit testing.
- Drag по header и допустимым участкам, но не по input/buttons/scrollbars.
- Групповой drag, smart guides, snap, drop в/из group, detach с сохранением связей.
- Alignment: left/right/top/bottom/center-x/center-y, distribute horizontal/vertical.
- Group bounds учитывают collapsed height, padding 30 и top padding 70.
- Создать/rename/resize/delete group, ungroup без удаления содержимого.
- Copy group/paste group, catalog insert и duplicate remap IDs всех нод/связей/cache.
- Auto-z-order не меняет семантический порядок данных в портах.
- Один drag или alignment — одна undo-транзакция.

### CAN-03. История и удаление

В React глобальный undo в основном основан на истории позиций; не заявлять наличие полного undo контента в исходнике. В C++ сохранить уже существующие commands и расширить их как внутреннее улучшение с явной регистрацией.

- Delete/X вызывает подтверждение; Shift или instant-close обходят подтверждение.
- Soft delete с restore уведомлением, исходный срок 7 500 ms; хранить данные ноды, связи, group membership и все asset refs.
- Multiple delete даёт коллективное restore действие.
- Удаление ноды с активным PENDING/RUNNING batch блокируется и сообщает причину.
- Удаление reroute соединяет источник с его исходящими targets, если источник существует.
- Undo restore должен работать после массовых операций без dangling IDs.
- Content undo/editor undo имеет приоритет при фокусе в поле; canvas undo не забирает его.
- Empty clone очищает содержимое типоспецифично, clone with content сохраняет все originals.
- Не переносить искусственный предел обхода cache 0..100 как предел нового хранилища.

### CAN-04. Clipboard и drag/drop

- Текст, image MIME, файловые пути, JSON объектов, group payload, character-card arrays, note-data, image-input-data.
- Copy изображения экспортирует оригинал, а не thumbnail. Copy JSON переносит связанные originals.
- Paste plain text следует контексту поля/ноды/канваса; Ctrl+Shift+V — отдельная ветвь альтернативного режима.
- Windows clipboard: корректные Unicode, PNG/DIB, файловые ссылки; формат приложения для полной сериализации.
- Canvas drop различает картинки, media, project/canvas, character card, scripts/sequences и catalog payload.
- Drop menu позволяет выбрать тип/режим целевой ноды; выключение этой настройки восстанавливает исходный direct path.
- Массовое image paste/drop не блокирует UI, отменяет ghost overlay при завершении/выходе.
- Внутренний drag refs/prompts/history items/character cards переносит метаданные и originals.
- Для invalid JSON/missing MIME/missing file предусмотреть исходное error/empty состояние, не создавать испорченную ноду.

## 7. Граф, порты и вычисления

Строковые handleId и типы — часть внешнего формата. Точные базовые helper определения сохранены в SOURCE_CONTRACTS.md. Реальная карта портов дополняется JSX NodeHandles и динамическими портами внутри компонентов.

### GR-01. PortRegistry

- Типы: text, image, character_data, video, audio; null/generic только в исходных специальных случаях.
- Default handle: undefined/отсутствие/пустая строка нормализуются согласованно. Не менять пустой handle на arbitrary in_data.
- CHARACTER_CARD: image/prompt/appearance/personality/clothing/all_data/primary_data; динамические карточки и selected output.
- IMAGE_EDITOR: image/image_b/text, с правилами sequence комбинаций.
- PROMPT_SEQUENCE_EDITOR: prompts_sequence вход, all_data выход.
- IMAGE_SEQUENCE_GENERATOR: prompt_input, character inputs, all_images выход.
- SCRIPT_VIEWER: all-image-prompts/all-video-prompts/full-json и остальные покадровые handle IDs из JSX.
- NOTE: prompt_data вход, all_images/all_captions и режимозависимый default output.
- IMAGE_ANALYZER: image/text специализированные выходы.
- VIDEO_EDITOR: video/audio/image/text входы; реальный доступный output сверить с view/value resolver.
- THREE_D_GENERATOR: text, image, multiview slot routing из NodeHandles и компонента.
- DATA_READER и REROUTE имеют специальные правила generic input и вывода/наследования типа.
- Dynamic handle geometry меняется при collapse, карточках, frames, splitters, docking, scrolling.

### GR-02. Создание и редактирование связей

- Preview, hover target, type validation, prevent self-connection и exact duplicate.
- Input drag отсоединяет последнюю подходящую входящую связь и начинает reconnect.
- Реакции при drop в пустоту, invalid target и cancel повторяют рабочий путь исходника; улучшение восстановления записать отдельно.
- Учитывать multiple sources и порядок connections; не ввести правило «один вход — одно ребро» для всех нод.
- Cutter пересекает видимую геометрию spaghetti/orthogonal, масштабирует hit tolerance правильно.
- Reroute insert/split, inherited type, remove-and-reconnect.
- ConnectionQuickAdd и quick-spawn after link создают валидные handles.
- Z-order/proxy/detached ghost hit tests совпадают с рисунком.
- Полный стиль: orthogonal/spaghetti, opacity, selection/highlight, 7 animation styles, color modes и config.

### GR-03. ValueResolver

- Прямой перенос семантики useDerivedMemo: фильтрация по handle, разворачивание структуры, pass-through reroute, cycle guard.
- Отдельно UI preview и execution data: optimizedForUI может брать thumbnail, сервис должен брать full resolution.
- Image sources: node output, editor result, selected crop/grid/frame/batch, card selected ratio, note refs, pose.
- Текстовые sources: prompt/raw text, analyzer sections, script frame JSON, note captions, translator result.
- Character identity/index/alias/name/isActive/isOutput и локализованные Markdown секции.
- Сохранять пустые placeholders там, где редактор поддерживает позиционные image slots.
- Node/edge content change invalidates только зависимый subgraph. Drag геометрии не парсит JSON и не запускает OCR/AI.
- При multiple inputs сохранить порядок и разделители: запятая, newline и JSON serialization не взаимозаменяемы.

### GR-04. Выполнение

- ProcessorRegistry перенести из services/processors; IMAGE_EDITOR имеет отдельный путь из-за сложного cache.
- Execute chain от конечной ноды строит dependency-first порядок.
- Forward chain в исходнике следует первой найденной исходящей связи. Сохранить этот сценарий явно; «все ветки» не включать молча.
- Forward traversal добавить visited guard: бесконечный цикл является дефектом, не частью функционала.
- Неисполняемые source ноды пропускаются, но их данные участвуют.
- UI loading/current node/stop/error отражаются точно; cancellation проверяется между шагами и внутри транспорта.
- Unsupported processor не возвращает фиктивный успех; особые исполнители/действия обязаны быть перечислены.
- Auto-download, history/statistics/cache update после цепочки не пропускать и не выполнять дважды.

## 8. AI, очередь и удалённые batch

Источники: geminiService.ts, openaiService.ts, tripoService.ts, modelConfig.ts,
useGeminiAnalysis/Generation/Modification/Conversation/ChainExecution,
hooks/gemini/*, useTaskQueue, useBatchManager.

### AI-01. Provider adapters

- Перенести все prompt templates, responseSchema, responseMimeType, safety/config, search grounding, attachments, parsing и errors.
- Templates вынести в ресурсы с version/hash, а не пересказывать на русском в реализации.
- Gemini: enhance/sanitize/video prompt, analyses, OCR, images, video, scripts, characters, modify sequence, translations, transcription, character edits.
- OpenAI: image generation/edit, aspect-to-size mapping, quality/output_format/size, model aliases, multipart payload, JSONL/native batch и fallback путь.
- Tripo: enabled/key/modelVersion, upload, image-to-3D, multiview-to-3D, texture service, polling и task status.
- Inline AI call в PoseCreatorNode также входит в provider adapter, даже если его нет в geminiService.
- Configure custom models, flash/pro/transcribe/video/image/editor defaults и enabled visibility.
- Все ID моделей в исходнике — snapshot версии, не гарантия их доступности сегодня.
- Qt Network transport: timeouts, redirects, uploads/downloads, TLS/proxy, cancel, JSON/multipart, streaming при наличии в исходнике.
- Parse structured response с validation и разумными fallback; сохранять raw diagnostic metadata без API keys.
- Errors: missing/invalid key, quota/rate-limit, safety rejection, timeout, invalid response, network/offline, partial result.
- Retry не должен молча дублировать платную генерацию после неопределённого server acceptance.

### AI-02. Credentials

- UI сохранения/показа/очистки ключей и enabled flags соответствует исходнику.
- Ключи хранить в Windows protected storage (например, DPAPI), не в проектном JSON и не в diagnostics.
- Перенос уже сохранённых ключей — отдельная явно управляемая миграция; не читать личные AppData автоматически при аудите.
- .env.example и Vite environment читает исходник; native приложение не должно зависеть от web env/runtime.
- Для реализации и live проверки API потребуются соответствующие учётные данные; текущий план не требует их и не выполняет запросы.

### AI-03. Local TaskScheduler

- Состояния: queued/running/completed/failed/cancelled, timestamps, prompt/type/frame/node/tab, thumbnail/result/error.
- Исходный лимит MAX_CONCURRENT_TASKS=6; display и scheduler semantics описать отдельно.
- Source tasks добавляются в начало списка, processor выбирает queued из текущего списка: проверить фактический порядок, не назвать его FIFO без доказательства.
- В исходном running count участвуют batch cards: учесть совместимость/зафиксировать исправление starvation при необходимости.
- cancel single/all-node/remove/retry/clear completed.
- Retry batch не должен попасть в local queue без execute handler.
- Сохранение callback невозможно: persist immutable request descriptor и rebuild executor после restart.
- QueuePanel: tabs/filter/status, раскрытие карточек, go-to-node/tab, preview/copy/save.
- Shutdown и tab close: запросы не продолжают менять уничтоженные models.

### AI-04. BatchManager

- Global batch mode и node.useBatch; стадия forming/submitting имеет отдельный cancel.
- BatchJobRecord/Items, native resource name, raw JSONL, timestamps, errors, tab mapping и device mapping.
- PENDING/RUNNING/SUCCEEDED/FAILED/CANCELLED/EXPIRED/UNSPECIFIED.
- Submit/status/list all/poll/cancel/download results/manual refresh и rescan remote.
- Device ID/name, regenerate, isolation/filter modes, displayName tag parsing.
- Восстановление finished/failed cards по settings; restart продолжает polling, не отправляет существующий batch заново.
- Results match по item ID/frame ID, а не по позиции строки в JSONL.
- Partial success, individual failed cards, empty job, missing node/tab, удалённый job.
- Results применяются в editor/output/card/sequence и original assets; thumbnail, PNG metadata, crop169, autosave, history и stats.
- Fetch results deduplication: повторный poll не создаёт дубли изображений и lifetime counters.
- ZIP results/download individual/отправка в batch IMAGE_INPUT.
- Native OpenAI batch и предусмотренный исходником fallback различать в модели и поведении. Проверить пригодность endpoint/model перед включением; исходник сам по себе не доказывает remote поддержку.
- Tray sync и completion sound; работа в скрытом окне не требует постоянного GPU рендера.

## 9. Файлы, сессии, каталоги и совместимость

### DATA-01. AssetStore

- Content-addressed originals на диске; thumbnails/LOD отдельно, assetId ссылки в typed payload.
- Legacy fullSizeImageCache import/export остаётся совместимым: nodeId -> frameNumber -> data URL.
- Index semantics: primary 0, image editor inputs обычно 1-based, cards имеют character*10 и ratio slots 1/2/3. Перенести преобразование точно.
- Не терять originals при переименовании, duplicate, group copy, catalog insert, tab switch, restore.
- Мигрировать base64 один раз; runtime не копирует мегабайтные строки при каждом selection.
- Local path/remote URL/data URL/blob source различаются; временные blob URL заменить durable data при сохранении.
- Не выгружать CPU asset, пока на него ссылается открытый document/history/batch/catalog/undo entry.
- Reference counting/mark-and-sweep учитывает все эти owners; undo soft delete удерживает assets.
- Disk cache hash invalidation, LRU VRAM, RAM decode budget и cancellable async requests.

### DATA-02. Совместимые форматы

| Формат | Обязательное содержимое / поведение |
|---|---|
| .PMC | JSON type=prompt-modifier-canvas, version=1, names, nodes/edges/groups/viewTransform/counter/fullSizeImageCache/timestamp |
| .PMP | JSON type=prompt-modifier-project, tabs/activeTabId, settings и catalogs groups/library/characters/scripts/sequences |
| .CHAR | Character payload(s), full-size imageSources, selectedRatio и описания из export/import |
| .json | Legacy canvas/projects, catalog/library, script/sequence/card/media markers согласно discriminator |
| .txt | Prompt library import/clipboard text |
| PNG | Original pixels и prompt metadata; корректный CRC32, порядок PNG chunks |
| ZIP | Нарезка/batch/editor/results, имена и структура папок как в соответствующем обработчике |
| .pmproj | Старый native prototype формат; сохранить импорт camera/entities без смешения с PMC |

- Import current tab отличается от external drop open in new tab.
- Full project replacement показывает исходный confirmation и восстанавливает settings/catalogs атомарно.
- Reject script-modifier-project/script-modifier-canvas.
- Preserve unknown fields и неизвестный node type в safe placeholder с исходным payload для обратного экспорта.
- Non-finite geometry, duplicate IDs, dangling connections, impossible sizes диагностировать.
- Для camera conversion учитывать origin/viewport и снимок размеров, проверить round-trip.
- Filename sanitization Windows, timestamp, extension/MIME, кириллица, emoji и длинные пути.
- Export image uses full resolution, metadata и real output format. Не переименовывать JPEG в PNG без encoding.
- Character catalog exports и scripts/sequences сохраняют scene/frame/aliases и layout.
- Для больших JSON/ZIP не выполнять полную сборку огромной строки в GUI thread.

### DATA-03. Постоянное хранение

Заменить IndexedDB/localStorage нативным storage, сохранив пользовательские данные:

- PromptModifierSessionDB / AppState / latest_session.
- PromptModifierDB / Catalogs: groups и content catalogs.
- GenerationHistoryDB / Images.
- Prompt library, settings, user dictionary, generation log/lifetime counts.
- Batch jobs OpenAI/Gemini, device ID/name/filter, games high scores/state, popup geometry/slots.
- Полный перечень литералов и storage constants есть в SOURCE_SYMBOLS/source-audit.

Native schema: schema_version, tabs, nodes, edges, groups, group_members, assets, node_assets, catalog_items, library_items, history, generation_records, batch_jobs, batch_items, task_requests, settings, snapshots. Допустима JSON-колонка для type payload с отдельным payload schema version. Version migration обязательна.

- Persist атомарно: SQLite transactions, QSaveFile/atomic file writes, success только после фактической записи.
- Current session, rotated backup, launch-session folders, screenshot previews, timestamps и restore menu.
- Default autosave interval 60 s, history limit 5, session launch count limit 2; 0 history limit имеет семантику unlimited.
- Autosave disabled/interval/count settings, manual save, countdown/in-progress, autosave sound.
- Background save snapshot не перезаписывает новые изменения после завершения более старого save.
- Disk-full/permission/error: retained dirty state и уведомление, последнее валидное сохранение остаётся.
- Startup fallback: primary -> valid backups, проверка data format; не выбрасывать восстановленные данные при инициализации.
- Обработка close-to-tray отличается от save-and-exit.
- Миграция Electron disk sessions из выбранного пользователем файла/папки; браузерные IndexedDB данные экспортировать через исходный app/export tool. Не обещать читать IndexedDB C++ кодом без отдельного инструмента.
- Форматы React и C++ сравнивать round-trip, включая все originals и unknown fields.

### DATA-04. Каталоги и библиотека

- 5 направлений: group catalog, prompt library, character catalog, script catalog, sequence catalog.
- Folders/items/groups, parentId, breadcrumbs/tree, search/filter/sort/view modes.
- Create/rename/delete/move/copy/paste/drag, root handling, запрещение циклических folder moves.
- Group snapshots содержат nodes/edges/fullSizeImages; вставка remap IDs и camera position.
- Library prompt insert в TEXT_INPUT/другие исходные targets, PromptEditDialog и AddToLibraryPopover.
- Import/export, default items, overwrite/merge confirmations по исходнику.
- Character/script/sequence payloads имеют собственные правила insert и export.
- driveFileId сохраняется как связь, но локальный item существует и offline.
- Большие списки виртуализировать, originals не декодировать для каждой строки.

## 10. Google Drive

Перенести сервисную функцию приложения, а не зависеть от Codex Google Drive plugin.

- Stored client ID, sign-in/status/disconnect, app-folder discovery/creation.
- Исходный scope drive.file и структура app folders из googleDriveService.
- Save canvas/catalog/library/characters/scripts/sequences, download/import, cloud marker driveFileId.
- Sync catalogs, search, delete selected, clear cloud folder, cleanup duplicates.
- Async progress/errors, offline и expired auth, повторное разрешение conflicts без утраты local edits.
- Desktop OAuth через системный browser и поддерживаемый desktop redirect/PKCE механизм; заменить browser gapi/GSI.
- Не встраивать общий секрет в EXE и не выдавать видимость «подключено» при невалидном token.
- Delete/clear cloud action имеет исходные подтверждения.
- Если пользователь не настроил OAuth, локальный editor остаётся полнофункционален, cloud actions показывают исходный setup путь.

## 11. Настройки, внешний вид, текст, локализация и звук

### SET-01. Полный settings contract

Скопировать все persistent keys из реестра; не ограничиться theme и API key. Settings reset, import PMP и startup defaults могут иметь разные пути — проверить их согласованность.

- API keys/enabled flags, AI Studio ветвь, Tripo model version, custom LLM models.
- Flash/pro/transcribe/video/image/editor model selection и labels.
- Autosave intervals/history/session limits, backup list/previews/restore/delete/open folder.
- Instant close, image-drop menu, hover highlight, bring-to-front, node animation.
- Canvas/input background static/dynamic.
- 20 Theme значений из types.ts; все реальные CSS переменные из index.html.
- classic/modern panel, auto-hide, compact/view modes, panel positioning.
- 14 panel animation modes и детальные bubbles/cyber configs, adaptive colors/reset.
- 29 CursorSkin вариантов, effects и role-specific cursor geometry.
- Connection animation enabled, opacity default 0.4, 7 styles, config speed/frequency/trail/size/glow/direction/color mode.
- Text context menu enabled/style/controls, spelling, custom dictionary и ignore-per-session.
- Microphone device, constraints/gain/noise settings по audioConfig/settings UI.
- Sound enable/volume/type presets, events success/error/batch/autosave/info/click и preview.
- Tray close/minimize preferences и download folder.
- Device isolation/name/ID/filter и restore queue cards.
- Dialog/panel position/size и quick slots; user high scores и saved games.
- History limit default 100 и statistics lifetime data отдельно от удаляемой history.

### SET-02. Перенос CSS в design system

Источник CSS — не только index.css: index.html содержит большой theme/style блок, JSX содержит Tailwind utility classes и inline style, анимации/курсорные skins имеют отдельные определения.

- Extract computed tokens: colors, alpha, border widths, corner radii, spacing, typography, shadows, gradients, blur, transitions.
- Default tokens include canvas gray-900 #111827, node #1f2937, input #18202f, startup #0c111e; дополнительные overrides брать по cascade.
- Header typography использует Outfit/Plus Jakarta Sans в источнике; убедиться в реальном computed font каждого UI, не заменить весь интерфейс Segoe UI.
- Fonts/resources поставляются локально для offline; проверить лицензии и fallback RU/CJK/emoji.
- SVG paths и lucide icons перевести в ресурсы/geometry с исходным viewBox, stroke width, caps и fill.
- GPU blur/shadow/glow соответствуют visual reference, но cache/pass count ограничены.
- UI работает в DIP; renderer переводит в physical pixels ровно один раз. Перемещение между мониторами пересчитывает fonts/layout/caches.
- Node body и control background modes independent.
- Scrollbar width/hidden state, focus border suppression, active/hover styles, selection colors и input placeholders.
- CSS transition durations и easing сохраняются. Deterministic animation clock нужен для screenshot tests.
- Не вычислять случайные visual FX заново на каждый redraw, если это меняет анимацию.

### SET-03. Текст и языки

- 11 языков: en/ru/es/fr/de/it/pt/uz/zh/ja/ko, primary и secondary language toggling.
- Translation key -> target language -> English fallback -> key, placeholders.
- Сохранить фактические hardcoded RU/EN captions как часть baseline; исправления переводов отмечать отдельно.
- UI language и generation target language — разные параметры.
- Text editing: caret, selection, Ctrl+A/C/X/V/Z/Y, word navigation, Home/End, IME, multiline scroll.
- Debounced updates flush перед save/execute/blur/tab switch/shutdown.
- SyntaxHighlightedTextarea, MarkdownRenderer chat, code copy и styled text context menu.
- spellCheckService: valid/suggestions, dictionary, ignore for session; не заменить готовой Windows проверкой, если поведение различается.
- Random word bank переносится целиком по языкам.
- Native accessibility labels/focus/keyboard traversal для custom controls; скрытый editor не должен лишить доступности всех UI controls.

### SET-04. Audio/video

- AudioCapture вместо MediaRecorder: input device, recording timer, level meter, stop/cancel/transcribe и cleanup.
- Native playback: audio/video URL/file, metadata, seek, volume, stop, end/error/relink.
- Waveform/analyser/FFT/dB meter без передачи полного PCM в UI каждый кадр.
- Global player и node player делят один playback session.
- Notification sounds reproduces envelopes/frequencies/presets из soundNotificationService; GUI не блокируется.
- Codec поддержка тестируется на исходных media fixtures; не считать наличие QtMultimedia гарантией всех browser codecs.
- Multi-track preview и 3D preview имеют ограниченное число активных heavy sessions.

## 12. Direct3D 11: конкретный план оптимизации

Оптимизация — часть каждого этапа, а не отдельная косметическая работа после полной реализации.

### GPU-01. Render loop

- Dirty-driven кадры для неподвижного канваса.
- Active animation/video/drag включает frame clock; idle/minimized/occluded останавливает лишний rendering.
- Remote polling/autosave/queue сохраняют отдельные timers.
- VSync/frame pacing, измерение CPU/GPU frame time, dropped frames и actual Present result.
- Resize/DPI/theme/device-reset не уничтожает document state.
- Startup hardware failure имеет понятный error; при поддерживаемом fallback WARP приложение работоспособно с явно измеренными ограничениями.

### GPU-02. Display lists и batching

- Rect/rounded rect/borders/icons/text/image/lines/selection/clip primitives.
- Dirty layout и draw-list только для изменённых regions/nodes.
- Batch quads по material/texture с сохранением прозрачного z-order.
- Glyph/icon atlas и cached text layouts; update runs при content/font change.
- Image thumbnails/LOD/mipmaps и asset sharing между несколькими нодами.
- Scissor/clip nested scroll areas; popup поверх канваса не рисуется внутри его scale transform.
- Connections bounds в spatial index, cached path/tessellation; длинная связь, проходящая через viewport, видима даже при невидимых концах.
- 7 connection animations на shared shader/clock, не тысячи CPU particle объектов.
- GPU buffers переиспользуются; uploads ограничены budget кадра, без allocations per-node per-frame.

### GPU-03. CPU и память

- Быстрые maps nodeId/edgeId и dependency lists вместо повторных find/filter по всем nodes.
- JSON разбирается при import/value update, а не draw/drag.
- Culling для 27 UI видов; virtualization для карточек/frames/history/catalog/chat.
- Far zoom упрощает детали визуально, но выбор/порты остаются корректны и тексты возвращаются без потери.
- VRAM/RAM budgets адаптируются к устройству; high-res используется для service/export, thumbnail для просмотра.
- LRU не удаляет resource, пока он используется текущим frame или active job.
- Асинхронные decode/ZIP/crop/parser/statistics; bounded queue, cancellation, backpressure.
- Cache keys versioned; old node snapshots освобождаются, а не накапливаются при наборе текста.
- Resource reset восстанавливает texture contents из AssetStore.

### GPU-04. Измеримые цели

Это плановые критерии, не результаты benchmark:

| Сценарий на зафиксированной reference машине | Цель |
|---|---|
| 1080p, 100/500/1000/5000 обычных entities, pan/zoom | p95 frame <= 16.7 ms при 60 Hz; данные total/visible фиксируются |
| 5000 nodes, 100–200 видимых сложных карточек | Отдельный benchmark; 60 FPS цель подтверждается измерением, не image-only тестом |
| 10 000 connections, много невидимых концов | Culling/geometry budget, p95/p99 и draw calls в отчёте |
| Resize, theme switch, длинный набор текста | Нет накопления старых textures; bounded allocations |
| Idle/minimized | GPU draw не идёт постоянно, service tasks живы |
| 4K / DPI 200% | Отдельная baseline; оценивать честно относительно GPU, не обещать FPS без железа |
| Image drop/save/ZIP одновременно с drag | Main thread не занят длительным decode/serialize; latency p95 измеряется |

Тестовые limits CPU/RAM/VRAM задаются после baseline на реальном оборудовании. Выделить budget render/UI/upload; image import stress обязателен с уникальными изображениями, а не одной общей texture.

## 13. Порядок реализации и gates

Нельзя перескочить к массовому созданию карточек до data/UI foundation.

| Этап | Работы | Зависимость | Gate / результат |
|---|---|---|---|
| M0 Эталон | Freeze hashes, запуск source, AST reachability, screenshots/fixtures, baseline C++ | Нет | Полный coverage backlog, нет неклассифицированных достижимых действий |
| M1 Документы | Domain models, schema/ID mapping, typed payloads, AssetStore, commands | M0 | Import/export 27 node payloads и originals без потерь, headless fixtures |
| M2 UI prototype | D3D/D2D/text-input/clipping/IME/DPI/popup test, tokens/fonts/icons | M0; частично M1 | Рабочий text node с exact chrome и overlay на всех DPI |
| M3 Канвас | Camera adapter, selection/drag/groups/align, hotkeys, links/cutter/reroute | M1/M2 | Поведенческие сценарии канваса и графа проходят |
| M4 Workspace | Header/toolbars/tabs/menus/settings/dialogs/welcome/tutorial/tray | M2/M3 | Навигация, persisted settings, restart, detached/docked models |
| M5 Локальные ноды | Text/note/image input/data reader/reroute/sanitizer UI, raster tools | M1–M4 | Originals/crop/grid/frames/batch ZIP/clipboard корректны |
| M6 AI engine | Transport/provider/templates/model config/queue/chain/errors | M1/M3 | Recorded request/response replay и cancellation/background tabs |
| M7 Text AI ноды | Processors/analyzers/translator/chat/script/characters | M5/M6 | Все actions и structured outputs + library/catalog интеграция |
| M8 Image generation | Output/editor/sequences/cards, batch integration | M5–M7 | Все sequence/combination/selected frames, ZIP/history/stats |
| M9 Media/3D/games | Video output/viewer/editor, microphone, pose, GLB, 7 games | M4/M6; media foundation можно раньше | Playback/timeline/rig/game states и Tripo replay |
| M10 Storage/cloud | Session migration/backups, catalogs/Drive/auth/sync | M1/M4; локальную persistence начать M1 | Round-trip + crash recovery + cloud conflict fixtures |
| M11 Паритет/нагрузка | Visual diff, stress, resource lifetime, long-running tests | Каждый модуль проверяется раньше | Все acceptance IDs закрыты с evidence |
| M12 Выпуск | Installer/resources/Qt deployment/clean Windows test/docs | M11 | Release x64 запускается без dev environment |

M10 не означает откладывать сохранение до конца: session/settings/asset persistence вводятся в M1/M4, cloud и миграционные сценарии закрываются в M10.

M0 также фиксирует фактические версии package-lock/bun.lock, fetched CDN Tailwind, model-viewer, Google SDK и веб-шрифтов. index.html содержит внешние runtime imports, package.json использует latest для Google SDK: без этой фиксации визуальный/поведенческий эталон может измениться независимо от хэша локального TSX. Native resources поставлять локально. Эталонный React запуск выполнять с существующим lock и изолированным профилем данных.

Предлагаемый порядок конкретных нод:

1. TEXT_INPUT, NOTE, REROUTE_DOT, DATA_READER.
2. IMAGE_INPUT + raster editor + clipboard/image viewer.
3. PROMPT_PROCESSOR, PROMPT_SANITIZER, VIDEO_PROMPT_PROCESSOR, TRANSLATOR.
4. PROMPT_ANALYZER, CHARACTER_ANALYZER, IMAGE_ANALYZER.
5. GEMINI_CHAT, SCRIPT_GENERATOR, SCRIPT_VIEWER.
6. CHARACTER_GENERATOR, CHARACTER_CARD.
7. PROMPT_SEQUENCE_EDITOR, IMAGE_OUTPUT, IMAGE_EDITOR, IMAGE_SEQUENCE_GENERATOR.
8. VIDEO_OUTPUT, MEDIA_VIEWER, VIDEO_EDITOR.
9. POSE_CREATOR, THREE_D_GENERATOR, DATA_PROTECTION.

Срок в днях без замеров и состава команды был бы выдумкой: исходник содержит более 117 тысяч строк и несколько независимых редакторов. Планировать по завершённым gates и измеренному темпу первых 2–3 модулей.

## 14. Что закрывает паритет

### 14.1. Матрица покрытия

Для каждого требуемого action/control/schema field сохранить:

- requirementId;
- React файл + символ/строка;
- достижимый entry point;
- preconditions и state;
- expected document/settings/asset/network effects;
- C++ файл + class/action;
- normal/error/disabled/background/persistence test IDs;
- screenshot fixture при визуальной функции;
- status: todo/implemented/verified/known-deviation/unreachable;
- evidence path и краткое объяснение deviation.

Наличие записи в SOURCE_SYMBOLS не означает автоматически требование выполнять внутреннюю функцию: сначала установить reachability. Но каждая исключённая запись должна иметь объяснение, а не исчезнуть из scope.

Для defaults сопоставить getEmptyValueForNodeType, onAddNode, component parse/fallback, global settings, imported legacy values и settings reset. Это разные источники и иногда они расходятся.

### 14.2. Визуальный контроль

- Снимать source и native при одинаковом viewport client size, DPI, font resources, language, theme, zoom, data, scroll и hover state.
- Базовые состояния: welcome, empty workspace, 27 nodes, expanded/collapsed, selection, busy/error, settings sections, panels, menus, docking, detached.
- Theme/state dimensions: все темы контрольной sheet, все panel/connection/cursor варианты и representative interactions.
- Frozen animation phase и deterministic test clock; non-deterministic generated images заменены fixture.
- Layout bounds/hit regions расхождение <= 1 DIP для статических controls как исходная цель.
- Image diff: сравнивать chrome/colors/geometry отдельно от text-antialiasing; не скрывать реальные layout ошибки большой общей маской.
- Typography: совпадение fonts/size/weight/line-height/line breaks; автоматический diff дополняется просмотром RU/CJK/emoji.
- Hover/focus/disabled/scroll/modal z-order — самостоятельные эталоны.
- Любая оставшаяся визуальная разница заносится с причиной и затронутыми сценариями.

### 14.3. Definition of Done

Перенос завершён только когда:

1. Все 27 node types имеют native UI, содержимое, порты и реальные действия.
2. Все достижимые actions из JSX/hooks/header/context меню имеют mapping и проверку.
3. PMC/PMP/CHAR/JSON экспорт/импорт сохраняют значения, IDs, связи, groups, tabs и originals.
4. Restart/autosave/backup/error cases доказаны, данные не теряются.
5. Queue/batch/chain/Drive/media работают по fixtures и доступным live integration checks.
6. Все settings/locales/styles/animations/cursors перенесены, а не заменены одной темой.
7. UI сравнен с source по фиксированным эталонам.
8. D3D11 benchmark и memory-lifetime gates измерены на reference hardware.
9. Clean Windows release tested; нет зависимости от Node, Electron или браузерного runtime.
10. В coverage нет безымянных TODO, stub success и автоматически пропущенных функций.

Внешняя интеграция без credentials может быть реализована и проверена offline replay, но её live validation маркируется отдельно. Не выдавать её за подтверждённую.

## 15. Инструкция для дальнейшей реализации без уточняющих промптов о мелочах

Использовать весь docs/migration пакет как постоянное техническое задание. Применять следующие правила на каждом этапе:

1. Брать следующий незакрытый gate M0–M12 и связанные acceptance requirements.
2. Прочитать исходные файлы модуля, включая imported child components/hooks/services/utils/styles.
3. Зафиксировать все видимые controls и состояния, действия, serialized fields, портовые IDs, defaults, error paths и side effects.
4. Сопоставить их с coverage matrix до написания C++ UI.
5. Реализовать полный вертикальный сценарий UI -> command/model -> service -> assets -> persistence -> UI.
6. Проверить offline fixtures, visual baseline и meaningful tests соответствующего модуля.
7. Не закрывать модуль, если кнопка существует, но её callback/результат/сохранение отсутствует.
8. Не просить пользователя перечислять уже имеющиеся в исходнике кнопки, labels, размеры и функции.
9. При локальном несоответствии helpers/JSX расследовать исходный путь и записать решение. Спрашивать только о реальной продуктовой неоднозначности, которую код не разрешает.
10. Update coverage и deviations после каждого модуля. Не менять весь style/token system для исправления одной карточки.
11. Проверять performance при увеличении числа entities; не оставлять массивы QWidget/textures без budget.
12. Сохранять пользовательские данные; форматные миграции делать транзакционно и с rollback.

Такой процесс снимает необходимость отдельно напоминать про мелкие actions: они являются частью обязательного coverage и критериев завершения каждого модуля.
