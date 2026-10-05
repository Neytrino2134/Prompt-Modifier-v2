# Матрица актуального объёма

**Повторный аудит 2026-10-05:** полный перенос нод не завершён. Актуальное состояние UI, обработчиков и маршрутов создания — [AUDIT_RU.md](../migration/node-recovery/AUDIT_RU.md). Новый обязательный план — [NODE_RECOVERY_PLAN.md](../migration/node-recovery/NODE_RECOVERY_PLAN.md). Формулировки ниже о реализованных API/передаче данных не означают реализованный интерфейс ноды. Из 29 конкретных native типов 19 используют общий renderer. Новые BatchPrepare/ThreeDViewer компоненты React учитываются отдельно.

React types.ts содержит 27 NodeType. В C++ имеется отдельный ImageViewer; 3D batch/viewer следует сверять также как режимы ThreeDGenerationNode, а не придумывать enum по имени скриншота. SHA256 текущего React эталона: REACT_BASELINE.json.

Наличие класса/отрисовки не означает перенесённый функционал. Для каждого узла требуется: порты и типизированное распространение данных, все настройки/режимы, UI/состояния, отмена/повтор/ошибки, сохранение/восстановление, undo/буфер, проверки по сценариям.

| React | Текущее состояние и следующий перенос |
|---|---|
| TEXT_INPUT | Основа есть; сверить editor, title, порты, буфер и JSON |
| IMAGE_INPUT | Grid/Crop/Frames/Batch UI есть; сверить реальные outputs и диапазоны, full size/cache |
| PROMPT_PROCESSOR | Базовый запрос; режимы/инструкции/контекст/теги ещё сверить |
| VIDEO_PROMPT_PROCESSOR | Отложено с видео |
| IMAGE_OUTPUT | Общая очередь подключена; Batch, metadata, история в узле, весь UI ещё сверить |
| VIDEO_OUTPUT | Отложено |
| PROMPT_ANALYZER | Реализовано структурированное разделение промпта (environment, characters, action, emotion, style, tokens, recommendations), интеграция в GeminiClient и GraphExecutionEngine |
| CHARACTER_ANALYZER | Отложено |
| CHARACTER_GENERATOR | Отложено |
| CHARACTER_CARD | Отложено |
| IMAGE_ANALYZER | Базовый vision запрос; структурированный результат/UI ещё перенести |
| IMAGE_EDITOR | Высший приоритет. Общая очередь, план кадров A/B, панель frame prompts/settings, mask file, crop/aspect/metadata и Batch подключены; Canvas A/B/paging/drag/drop, modal masks/undo и preview cache подключены; persistent library/React catalog, ZIP selected/all и Undo настроек подключены; mask viewport zoom/pan/rectangle/gesture undo подключены; raster transform, цветные пометки (pencil/rectangle), палитра ColorPickerWidget, пипетка eyedropper, семантическое удаление объектов (красный/зелёный) и фона, композитный рендеринг подключены; inline library dropdown, auto ZIP и точный узел UI ещё сверять |
| IMAGE_SEQUENCE_GENERATOR | Специализированная последовательность и outputs ещё переносить |
| PROMPT_SEQUENCE_EDITOR | Подключена передача последовательности в GraphExecutionEngine |
| GEMINI_CHAT | Базовый запрос; разговор/история/системная роль/UI ещё перенести |
| TRANSLATOR | Поддержка target_language (English, Russian, Japanese и др.), перевод и локализация в GraphExecutionEngine |
| SCRIPT_GENERATOR | Отложено |
| SCRIPT_VIEWER | Отложено |
| NOTE | Сверить note/reference tabs, ссылки, изображения, markdown/буфер |
| REROUTE_DOT | Сверить маршрутизацию всех типов/циклы/удаление |
| PROMPT_SANITIZER | Полноценный узел NodeKind::PromptSanitizer: правила санитизации промптов, нейтрализация возрастных терминов, удаление опасных ключевых слов в GeminiClient и GraphExecutionEngine |
| DATA_READER | Поддержка чтения файлов TXT, JSON, CSV с диска по свойству file_path и потоковый вывод out_data в графе |
| VIDEO_EDITOR | Отложено |
| MEDIA_VIEWER | Сверить image/3D разрешённые режимы; 3D viewer реализован в ThreeDViewerModal (open, export, background, copy url); видео отложено |
| DATA_PROTECTION | В актуальном React оборачивает MiniGamesNode; игры отложены. Это не PII-фильтр и не обработчик защиты данных |
| POSE_CREATOR | Отложено |
| THREE_D_GENERATOR | Аудит 2026-10-05: four-view upload/submit/poll, локальная отмена/таймауты, отдельные outputs и запуск в графе, инспектор параметров, атомарный экспорт. Локальный HTTP suite. Встроенный GLB renderer, persistent tasks/resume и 3D Batch не завершены; cloud cancellation не подтверждена |

## Общие подсистемы

| Область | Критерий готовности |
|---|---|
| Image Editor | inputs A/B, checked indices, range, frame prompt merge, sequence combination/editing, outpaint, aspect fitting, auto crop169, multiple outputs, маски/инструменты, скачивание PNG с metadata, библиотека |
| Task Queue | native IDs, узел+вкладка+кадр, FIFO/parallel/dependencies, отмена всех фаз, повтор, фильтры, состояние кадра, ошибки/429/timeouts |
| Batch | Inline/File upload, JSONL, строгие key/order matching, resume poll/retrieve/cancel, partial errors и provenance покрыты локальным HTTP suite; list/import/retry failed frames/chunking и реальные API ещё нужны |
| History | постоянное хранилище, prompt/model/settings/time, full-size preview, поиск/фильтры, restore, download/delete/clear, thumbnail cache |
| Документы | .pmpx все вкладки, .pmcx один канвас, безопасный legacy import, stable node type/ID, неизвестные поля, атомарная запись, autosave/backups |
| Canvas | hit testing = render geometry, DPI/zoom, порты, move/resize/selection/pin/collapse/group, title/buttons/shortcuts, undo/redo/copy/paste |
| Shell | tabs/title, sidebar/docks/search/catalog/settings/help, локализация/тема, библиотека, tray/window/autosave |
| D3D11 | кэш версий/текстур/миниатюр, освобождение GPU ресурсов, device loss/resize, отсутствие постоянных загрузок/ненужной перерисовки, большие графы |

Пропуски функционала и блокирующие ограничения фиксируются в STATUS.md. Реальные удалённые генерации и визуальная сверка не заменяются зелёной компиляцией.

Аудит обновлённой версии и точный остаток работ: [AUDIT_2026-10-05.md](AUDIT_2026-10-05.md). Старые строки о выполнении отдельных блоков не означают полную parity; ограничения аудита имеют приоритет.
