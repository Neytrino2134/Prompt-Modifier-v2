# Повторный аудит нод — 2026-10-05

Единственный рабочий проект: `D:\Projects\Prompt-Modifier-v2`. React-эталон: `prompt-modifier-0.2.9-electron-css-vite` внутри этого проекта. Старый checkout `Prompt-Modifier-v2-Codex` не использован. Проверен исходный код после коммита `41c9e11`; это статический аудит, а не визуальная приёмка всех нод.

## Вывод

Полный перенос нод **не выполнен**. Отчёт о полной готовности был неверным: наличие enum, фабрики, сериализации или базового API-вызова не означает перенесённый интерфейс и функционал. Скриншот Gemini Chat соответствует текущему коду, а не случайному выбору Text Input.

В React `types.ts:162` по-прежнему 27 NodeType. В папке nodes есть 29 файлов `*Node.tsx`: дополнительно BatchPrepareNode и ThreeDViewerNode. Их определения обнаружены, но подключения этих двух компонентов к внешнему React-диспетчеру в данном снимке исходников не найдено; зависимости BatchPrepare используются tripoBatchService. Их нужно включить в перенос как самостоятельные продуктовые возможности, не считать доказанно зарегистрированными NodeType. DataProtectionNode — обёртка MiniGamesNode, а не фильтр персональных данных.

В C++ 29 конкретных NodeKind плюс Custom. Только 10 имеют отдельные ветки отрисовки (включая минимальные Note, PromptProcessor и отложенный VideoPromptProcessor, а также раннюю ветку RerouteDot). Остальные 19 попадают в общий renderer. Это **не** означает 10 готовых и 19 полностью отсутствующих: состояние интерфейса и обработчика надо оценивать отдельно.

## Почему Gemini Chat выглядит как текстовая нода

1. BottomNodeDock, QuickSearchOverlay и меню передают `NodeKind::GeminiChat`.
2. NodeFactory::createNode вызывает createGeminiChatNode, не createTextInputNode. Создаются in_query, in_context_image и out_response.
3. createGeminiChatNode задаёт `content = "You are an expert prompt engineer and creative director."` — именно строка на скриншоте.
4. NodeUiRenderer не имеет case GeminiChat: default рисует поле content.
5. NodeLayout также использует default: content занимает почти всё тело ноды. NodeInspectorDialog использует общий инспектор.
6. GraphExecutionEngine вызывает enhancePrompt с префиксом User message. Полноценного состояния messages/currentInput/attachments/style/useSearch, списка сообщений и сервиса диалога здесь нет. Ответ заменяет content.

Следовательно, готового перенесённого GeminiChat UI, который достаточно подключить, **нет**. Нужен перенос модели, сервиса и карточки.

## Цепочка создания и реальные ошибки панели

`BottomNodeDock::createNodeBtn → spawnNodeRequested(kind) → CanvasWidget::spawnNode → NodeFactory::createNode`. Нет второго набора «настоящих нод», скрытого за панелью. Поиск, меню и каталог тоже создают NodeEntity через фабрику. Каталог групп создаёт одну ноду с текстом шаблона; описание многоузловой группы не доказывает создание всей цепочки.

| До исправления | Реально создавалось | Исправление этого аудита |
|---|---|---|
| Crop & Resize | ImageAnalyzer | Название/подсказка Image Analyzer; UI ещё не перенесён |
| Video Input | ImageSequenceGenerator | Image Sequence Generator, пометка not migrated |
| Gemini Output / Gemini Assistant | GeminiChat | Gemini Chat, пометка conversation UI not migrated |
| Game Assets | CharacterGenerator | Mini Games → DataProtection, пометка deferred/not migrated |
| PII & Safety Guard в поиске | DataProtection | Mini Games / Lounge, описание реального React wrapper |

Эти исправления не реализуют недостающий функционал. Character, игры, видео и сценарии остаются отложенными по прежнему указанию пользователя.

## Матрица фактического состояния

Статусы: **частично** = есть специализированная основа, parity не принята; **текстовая заготовка** = общий текстовый UI, даже если базовый обработчик существует; **отложено** = исключено из активного объёма, не готово. Ни одна строка не получает статус полного React parity по результатам этой проверки.

| Нода / возможность | UI C++ | Выполнение / данные | Основной недостающий блок |
|---|---|---|---|
| TextInput | Частично, inline editor | Текст передаётся | React library/random/audio, состояния и точная геометрия |
| ImageInput | Частично, специализированный | Full/crop/grid/frames/batch основы | Полная матрица настроек каждого файла/кадра, note export, диапазоны, исходные байты |
| ImageViewer (добавление C++) | Частично | Просмотр/relay | Проверить собственный источник при запуске графа, выбранный элемент и downstream |
| MediaViewer | Нет специализированной карточки; поля layout отключены | Relay | React source/URL/relink/markers/audio; видео отложено; не считать 3D-viewer заменой |
| PromptProcessor | Два поля | Базовый enhancePrompt | Модель, теги/checkbox, input/output, библиотека, все действия |
| PromptAnalyzer | Текстовая заготовка | Структурированный запрос есть | Редактируемые секции/персонажи, softPrompt, copy/save/UI |
| PromptSanitizer | Текстовая заготовка | Санитизация есть | Read-only result, собственная кнопка и состояния |
| ImageAnalyzer | Текстовая заготовка | Базовый vision | Source preview/drop, анализ/цепочка, структурированный результат/библиотека |
| Translator | Текстовая заготовка | target_language + текстовый перевод | Source/result, языки в ноде, image input, paste/clear/translate |
| GeminiChat | Текстовая заготовка | enhancePrompt вместо диалога | Вся модель разговора, мультимодальные вложения, header/list/composer |
| DataReader | Текстовая заготовка | Чтение TXT/JSON/CSV file_path | React read connected data, text/images/gallery/dimensions; file reader — дополнительная возможность |
| PromptSequenceEditor | Текстовая заготовка | Передаёт один текст | Структурированные prompts/scenes/source/modified, reorder, style/context |
| ImageSequenceGenerator | Текстовая заготовка | Специализированный запуск отсутствует | Генерация кадров, концепции, галерея, операции selected/all; screenplay integrations отложены |
| AI ImageEditor **node** | Большая специализированная карточка | Gemini, план кадров, очередь/Batch основы | Полная UI-сверка, capability-aware Comfy binding, независимые export/auto-insert/autosave, typed multiple results |
| ImageOutput | Специализированная карточка | Gemini + общая очередь | Весь React UI/options/formats/history, выбор провайдера, multiple outputs |
| Note | Простое текстовое поле | Relay | Note/reference tabs, изображения/подписи/reorder/shuffle/undo |
| RerouteDot | Отдельная маленькая карточка | Typed relay основа | Все типы, направления, переподключение/циклы/undo |
| ThreeDGenerator | Общая текстовая карточка | Tripo single/multiview + настройки в отдельном viewer | Inline slots/settings/status/preview; native GLB renderer, durable tasks |
| BatchPrepare (дополнительный React component) | Нет native kind/карточки | 3D Batch явно отклоняется | Вся модель packs/grid/views/muted + slicing/ZIP + Tripo batch |
| ThreeDViewer (дополнительный React component) | Нет самостоятельной native ноды | Модальный viewer открывает внешние viewers | Встроенный viewport/camera/material/environment/animation/snapshot |
| ComfyWorkflow (новая C++ нода) | Специализированная карточка + inspector | API JSON → shared queue → первое изображение | Профили сервера, upload A/B/mask, типизированные outputs, recovery/UI consistency |
| CharacterCard | Текстовая заготовка | Relay | Отложено: карточки/traits/avatar/AI actions |
| CharacterGenerator | Текстовая заготовка | Исполнение не перенесено | Отложено: вся специализированная модель/UI |
| CharacterAnalyzer | Текстовая заготовка | Общий vision | Отложено: структура traits/палитра/карточки |
| PoseCreator | Текстовая заготовка | Исполнение не перенесено | Отложено: rig/OpenPose/манипуляции |
| VideoPromptProcessor | Два общих поля | Базовый текстовый запрос | Отложено: video-specific настройки/структура |
| VideoOutput | Текстовая заготовка | Исполнение не перенесено | Отложено: Veo/playback/options/export |
| VideoEditor | Текстовая заготовка | Исполнение не перенесено | Отложено: timeline/media/audio/clips |
| ScriptGenerator | Текстовая заготовка | Общий текстовый запрос | Отложено: структурированные scenes/shots/actions |
| ScriptViewer | Текстовая заготовка | Relay | Отложено: screenplay UI/language/shot integration |
| DataProtection / MiniGames | Текстовая заготовка | Исполнение не перенесено | Игры отложены; не переносить выдуманный PII guard вместо React |

## Пробелы новой Comfy-интеграции

- `comfy_server_url` сохраняется и используется Test Connection. Но обе ветки Run отправляют provider=comfy-local без выбора профиля по этому URL; ImageProviders регистрирует клиент с фиксированными options. Возможна проверка одного сервера и выполнение на другом.
- GraphExecutionEngine для Comfy не заполняет request.images/maskPath из incomingImages и не формирует A/B/mask bindings. Порты есть, функционала этих портов нет. ComfyImageProvider правильно отвергает явно переданные изображения без uploader, но нынешняя graph-ветка их туда не передаёт.
- Adapter возвращает первый output через legacy callback. out_image/out_images в graph фактически содержат только его; все результаты остаются в журнале Comfy, но это не полная передача коллекции.
- Modal Stop сразу очищает taskId и снимает running UI, хотя GenerationQueue удерживает Cancelling до подтверждения сервера. Повторный Run UI становится доступен раньше завершения отмены.
- Modal выдаёт случайный owner `modal:UUID`, а не стабильный document/node identity. Закрытие окна прекращает проекцию callback; нужен общий document result projector, а не привязка владения результатом к диалогу.
- NodeLayout не исключает Comfy из default content field. CanvasWidget сначала проверяет text-field hit; это создаёт пересечение полноразмерного редактора с отрисованным специализированным телом. Требуется единая геометрия renderer/hit-test; runtime-проверка ещё не проведена.
- Autodetect: modal включает PreviewImage; graph fallback ищет SaveImage/SaveImageAdvanced. Валидация и defaults должны быть общими.
- При отсутствии prompt binding обе ветки молча используют внутренний prompt. Нужно явное правило: internal mode либо валидный external binding, без молчаливого игнорирования пользовательского ввода.
- Queue/client cancellation и uncertain-submission recovery уже имеют протокольные тесты; это не доказывает корректность новых UI-обработчиков или всех вышеперечисленных связей.

## Сериализация и сборки

SceneSerializer сохраняет native properties и часть legacy value. `react_original_node` сохраняет исходный JSON, но сохранённый blob не становится рабочей моделью chat/messages/packs/notes. Семантическая миграция каждого состояния и handle ID должна проверяться отдельно. Неизвестные возможности нельзя тихо превращать в generic text с заявлением об успешном переносе.

run.bat запускает build-jump; предыдущие работы использовали также build-jump2. Поэтому в приёмке обязательно фиксировать путь exe/commit/configuration. Эта неоднозначность не объясняет Gemini Chat: специализированной реализации нет и в текущем исходном коде.

## Артефакты и границы проверки

- [План восстановления](NODE_RECOVERY_PLAN.md): последовательность работ и критерии готовности всех нод, включая отложенные.
- [SOURCE_INVENTORY.json](SOURCE_INVENTORY.json): baseline commit, хэши ключевых файлов, 27 React types, 29 React components, действия/модули/обратные вызовы, native dispatcher признаки и маршруты создания с номерами строк. Это автоматически извлечённый индекс, не доказательство переноса поведения.
- В этом аудите исправлены только явно неверные названия/маршрут MiniGames в панели и описании поиска. Ноды не объявляются реализованными от этих изменений.
- Визуальное сравнение всех нод, реальный Comfy image binding и облачные API в этом аудите не выполнялись. Проверки сборки записываются отдельно после завершения блока.

## Проверка этого блока

Release собран в `D:\Projects\Prompt-Modifier-v2\build-jump2\PromptModifier2.exe`; 8/8 существующих тестов прошли (5.82 s). Эти тесты не подтверждают полноту UI всех нод. Первый запуск сборки build-jump остановился на LNK1104: exe занят открытым приложением (подтверждён процесс из build-jump). Приложение пользователя не закрывалось; сборка выполнена отдельно. run.bat по-прежнему запускает build-jump, поэтому новые подсказки панели находятся в проверенной сборке build-jump2; текущий открытый экземпляр не обновлён.
