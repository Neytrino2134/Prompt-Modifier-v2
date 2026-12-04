# MeshFlow Pipeline Manager v0.1

Отдельная утилита экосистемы Prompt Modifier 2 для следующих этапов 3D-производства.
Рабочие модули включают Package Builder, Blender Processing, Unreal Integration,
Media Gallery и Marketplace. Инструкции внешнему агенту: [AGENTS.md](AGENTS.md).
Unreal Integration управляет плагином AssetPackPipeline через MCP, включая
UE 5.8 поставку для Fab и UEFN Source. Внешний агент запускает тот же реестр
команд через `--agent-request <JSON>` и получает атомарный JSON результата.

## Сборка

Цель собирается из общего CMake PM2 (опция `PM_BUILD_MESHFLOW`, по умолчанию `ON`).
`MeshFlowPipelineManager.exe` кладётся рядом с `PromptModifier2.exe` и использует
его Qt-рантайм.

```powershell
cmd /c "call C:\BuildTools2022\VC\Auxiliary\Build\vcvars64.bat && .build-tools\python\cmake\data\bin\cmake.exe --build build-jump --target MeshFlowPipelineManager MeshFlowTests"
```

Сборка `PromptModifier2` тоже собирает MeshFlow (`add_dependencies`).

ZIP пишет **minizip-ng 4.2.2** поверх **zlib-ng 2.3.3**. Обе библиотеки под лицензией zlib.
Их скачивает FetchContent при первой конфигурации. Версии и SHA256 закреплены в
`CMakeLists.txt`, поэтому для первой конфигурации нужна сеть. minizip-ng принудительно
выключает `BUILD_TESTING` в кэше, наш CMake возвращает значение обратно.

## Запуск

- Сам по себе: `build-jump\MeshFlowPipelineManager.exe`.
- Из PM2: **Tools → MeshFlow Pipeline Manager** (меню PM2 открывается клавишей Alt).
  - Путь к exe задаётся в **Tools → MeshFlow Executable Path…**.
  - **Reuse Running MeshFlow Window**: если MeshFlow уже запущен, его окно выводится
    на передний план, вторая копия не стартует.
- Настройки MeshFlow хранятся в `HKCU\Software\MeshFlow\MeshFlowPipelineManager`:
  окно, панели, страница, поля Package Builder.

## Уведомления, мини-окно, панель Tasks

- **Всплывающие уведомления** в правом нижнем углу: задача завершена или упала. Клик открывает
  вкладку задачи. Сообщается о задачах, меняющих файлы или листинг, о любых задачах дольше
  10 секунд и о конвейере Blender. Отмена и быстрые проверки без уведомления.
  Настройки: Settings → Notifications.
- **Мини-окно** (кнопка в заголовке или меню трея → Mini window): статус, пак, запущенные задачи
  и последние три успешные. Поверх всех окон, позиция и видимость запоминаются.
- **Панель Tasks**: во время работы дорожка прогресса «дышит», по заполнению идёт свет.
- Данные для уведомлений и мини-окна даёт `core/ActivityTracker`; история успешных задач лежит в
  `%LOCALAPPDATA%\MeshFlow\MeshFlowPipelineManager\activity.json`.

## Статистика, состояние проектов, очередь

Вкладки **Project Status**, **Statistics** и **Task Queue**: этапы и публикация всех паков
библиотеки, измеренное время производства и количество уникальных ассетов, поэтапный запуск
нескольких паков от Blender до черновика на Fab (без отправки на ревью). Постановка и
правила: [docs/Statistics_and_TaskQueue.md](docs/Statistics_and_TaskQueue.md).
Блок **Textures** на странице Unreal Integration показывает карты пака: Base Color и Normal
(DirectX / OpenGL) обязательны, ORM и Emission Strength — нет (пустой кружок). Агентам —
`unreal.textures`.

**Emergency Stop** (красная кнопка в панели Tasks) сразу останавливает очередь, все задачи
MeshFlow, задачи UE, экспорт и импорт UEFN и запрещает агентам изменения, пока не нажата
**STOPPED · Release**. Если редактор занят или завис, предлагается принудительно закрыть Unreal
и UEFN (с подтверждением: несохранённое теряется). Идущая задача Blender продолжается в Blender.

Unreal-задачи показывают этап и счётчики («Step 2/9 · Import · LOD · 10/20 meshes») в панели
Tasks, на странице Unreal Integration (со списком этапов) и в живом сообщении Telegram. Задача
с некритичными замечаниями завершается как **finished with warnings** (жёлтое уведомление,
⚠️ в Telegram), а не failed. Нужен плагин AssetPackPipeline 0.36.0 или новее.

**New pack…** в панели Source создаёт пак: номер (первый свободный, можно изменить), название,
категория, имя папки и ZIP с исходниками (кнопкой или перетаскиванием). Галочка **Prepare for
Blender** сразу запускает подготовку: `!SourceFiles` и рабочий blend. Категория паков видна и
меняется в Project Status.

В таблице Project Status двойной клик по паку выбирает его в **Source**; в колонке
**Published** — отметка публикации и кнопки: копировать ссылку, открыть в браузере (ссылка из
каталога продуктов), открыть папку пака. **Preview** — `01_Thumbnail*` из галереи пака (см. ниже).

Галерея пака для Fab — `Output/MediaGallery/FAB` (MeshFlow Motion), если там есть
`gallery.manifest.json`, иначе экспорт из Photoshop в `MediaGallery/FAB`. Из этой папки берутся
загрузка на Fab, статус этапа Media, миниатюра и данные листинга. Страницы «под несуществующие
ассеты» отбрасываются только в галерее Photoshop.

**Media Gallery.** По умолчанию галерею делает MeshFlow Motion (нужен MeshFlow Motion 1.5+ с
`--agent-request`): страница Media Gallery → **Render with Motion**, инструменты `motion.status`,
`motion.inspect_pack`, `motion.gallery_render`, `motion.video_render`, `motion.open_pack`. Путь к
программе — Settings → Media Gallery · MeshFlow Motion (пусто = найти установленную). Результат —
`<pack>/Output/MediaGallery/FAB` + `gallery.manifest.json`. Процесс через Photoshop (`media.*`)
остался на вкладке **Manual** и копирует результат в `<pack>/MediaGallery/FAB`. Этап media очереди
сам запускает `motion.gallery_render`; без Motion он ждёт человека (Retry после ручной работы).

## Telegram (MeshFlow Remote)

Раздел **Remote**: вкладки **Telegram Bot** (подключение, доступ, уведомления) и **Bot Activity**
(команды, ответы, отправки). Бот работает внутри Manager, пока он запущен, ведёт одно сообщение с
прогрессом и, если разрешить, управляет очередью задач с подтверждением кнопками; остальные команды
читают состояние. Токен хранится в Windows Credential Manager, настройки и журнал — в
`%LOCALAPPDATA%\MeshFlow\MeshFlowPipelineManager\telegram.json`. План развития:
[docs/Remote_Plan.md](docs/Remote_Plan.md).

## Выбор пака и Blender Processing

- **Source** в шапке: клик по названию открывает список паков, лупа слева включает поиск по части
  имени (или вставку пути).
  Рядом — обновление списка,
  открытие папки пака и каталога в проводнике, смена каталога и выбор папки вне каталога.
- При смене пака обновляются Asset name, рабочий `.blend` и Name Index (число в начале имени
  папки). Очередь задач берёт Name Index каждого пака так же.
- **Prepare Asset Pack**, статус **Ready for start / Not ready** и **Open Blend File**.
- **Resize Before LODs** (высота и способ) передаётся аддону, если он сообщает
  `pipeline.resize`; иначе запуск с resize отклоняется.
- **Статусы** берутся в первую очередь из двух отчётов в `batch_reports`: отчётов Blender и
  собственного отчёта MeshFlow `batch_reports/meshflow/<время>_<job>.json`, где менеджер
  независимо проверяет файлы пака (verdict `verified` или `problems`). Манифесты
  `!Blend/MeshInfo_BlendGenerated.json` и `MeshInfo_BlendFinal.json` — дополнительный
  источник. Пак с готовой Phase 2 показывается зелёным «Finished · Завершен».
- **Task Queue** берёт стартовые параметры со страницы Blender Processing (пресет и LOD
  можно заменить в очереди). Шаг Blender считается выполненным только после проверки
  MeshFlow. Агент управляет очередью инструментами `queue.*`.
- **Стартовые параметры** повторяют диалог аддона (по умолчанию Unreal Export + ZBrush, Skip
  Rebake, Resize 3 м, FBX + GLB). Дополнительные переключатели требуют
  `pipeline.start_options`. Кнопка **Dialog defaults** возвращает значения по умолчанию.
- **Cleanup** выполняет сам MeshFlow, Blender не нужен (правила повторяют
  `core/final_cleanup.py` аддона): Finalize (резервные копии и лишние `.blend` готового пака;
  `batch_reports` остаются, `Bakes` — только с галочкой), Clear Phase 2 files и Start from
  scratch. Сначала список, удаление после подтверждения (для сбросов нужно ввести имя пака).
  Время работы Blender перед удалением отчётов сохраняется в `meshflow.project.json`.
  После Start from scratch старые коллекции в рабочем blend убирает Blender при следующем
  запуске пайплайна (`pipeline.reset_scene`); после Clear Phase 2 их нужно убрать в Blender
  перед повторной Phase 2. Инструменты: `cleanup.preview`, `cleanup.pack`.
- **Service** (вкладка): поиск `*.blendN` и `*.blendAutosaveN` в каталоге паков или любой
  папке, фильтр по пакам и именам, удаление отмеченных (по умолчанию в Корзину).
  Инструменты: `service.scan_temp`, `service.delete_temp`.
- **Service → Packs and backups**: удаление корневой папки пака целиком. По умолчанию пак
  сначала уходит в резервную копию (`%USERPROFILE%\MeshFlow Backups`, папка настраивается):
  на том же диске переносится, на другом копируется со сверкой и только потом удаляется.
  Пак исчезает из статистики, очереди и Source. **Restore pack** возвращает его на прежнее
  место (ничего не перезаписывая), **Delete backup** удаляет копию навсегда. Инструменты:
  `service.list_packs`, `delete_pack`, `list_backups`, `restore_pack`, `delete_backup`.
- **Каталог продуктов** (Statistics → Products): ссылки на товары с темой и паком, копирование
  одной или всех, открытие в браузере. В Listing Editor блок **Catalog links** добавляет в
  описание раздел «More from MeshFlow» (сначала паки той же темы). Хранится в
  `%LOCALAPPDATA%\MeshFlow\MeshFlowPipelineManager\products.json`.
- **Галерея Fab** подстраивается под число ассетов (шаблон рассчитан на 20): листы
  `Asset_Multi_View_x6_NN` и `Unreal_Render_NN`, начинающиеся дальше числа ассетов пака, не
  загружаются (для 12 ассетов это 42, 43, 57–60).
- **Три Blend-архива** из `!Blend`: `Blend_Lowpoly` (финальные ассеты с LOD, идут на Fab),
  `Blend_Highpoly` (`Generated.N`: сгенерированный меш с текстурами), `Blend_Resculpt`
  (`Resculpting.N`: квадовая сетка с Multires для скульптинга, без текстур); отчёты
  `MeshInfo_Blend{Final|Generated|Resculpting}.json` копируются в `Output`.
- **Имя ассета** — имя папки без номера пака (`07_Desert_Rocks` → `Desert_Rocks`), номер
  идёт в Name Index; Version Index по умолчанию 01; FBX, GLB и GLTF включены по умолчанию.
- Секции **Highpoly settings**, **Processing**, **Renders** и **Phase 2 will run** сворачиваются.
- **Мост FAB Publisher** запускается сам, когда действию Marketplace никто не отвечает (окно
  «FAB Publisher Bridge» свёрнуто; отключается в Settings → Marketplace). Инструмент
  `market.start_bridge` — для агентов. Боковую панель в Chrome по-прежнему нужно подключить.
- **Reference** — главный референс крупно (`<имя папки>_REF_NN` в корне пака), рядом эскизы
  остальных референсов и всех картинок из `!SourceFiles` с подпапками (у неподготовленного
  пака — из папок `01_…`). Клик показывает эскиз крупно, двойной клик открывает файл.

## AI 3D Generation

Страница работает с паком из Source и повторяет вкладку Tripo AI плагина Publisher Assistant.
Очередь: список ассетов с отметками и статусами, четыре слота видов (перетаскивание меняет
местами, картинку можно бросить из проводника, «Send» выключает вид), превью вида и GLB,
«Generate selected / next N», скачивание и проверка. Одиночная генерация: любые картинки.
Пресет `<пак>/<папка>-tripo-preset.json` сохраняется сразу, панель получает картинки через мост
(выбирать папку в Chrome не нужно), скачанные модели переносятся в папки ассетов. Генерация
тратит кредиты Tripo и всегда спрашивает подтверждение. См. `docs/AI_3D_Generation.md`.

## Тесты

```powershell
$env:PATH="D:\Qt\6.8.2\msvc2022_64\bin;$env:PATH"; build-jump\MeshFlowTests.exe
```

Также запускаются через `ctest -R meshflow_core`. Тесты покрывают:
- сканер и правила исключений, включая защиту Unreal;
- сборку и валидацию ZIP;
- отмену;
- защиту существующих архивов;
- Unicode и длинные пути;
- политику путей для агента;
- MCP-отображение.

Все тесты работают на маленьких синтетических проектах во временной папке.

## Архитектура

```
UI-страница / AI Assistant / внешний агент (MCP-адаптер)
        → ToolDispatcher   core/ToolDispatcher.*   проверки, потоки, отмена
        → ToolRegistry     core/ToolRegistry.*     описание + обработчик
        → модуль           modules/PackageBuilder/, modules/BlenderProcessing/
        → внешние приложения (Blender через AI Retopo Toolkit; позже Unreal)
```

| Папка | Что внутри |
|---|---|
| `core/` | `ToolTypes`: дескриптор, результат, контекст с прогрессом и отменой. `ToolRegistry`. `ToolDispatcher`: синхронный и асинхронный вызов. `PathPolicy`: агенту доступны только папки, выбранные пользователем. `McpAdapter`: интерфейс `IMcpAdapter` и отображение реестра в `tools/list` / `tools/call`, без транспорта и без сервера. `PipelineCatalog`: разделы и этапы. `PlannedTools`: `unreal.*`, недоступны. |
| `modules/BlenderProcessing/` | `RetopoBridge`: клиент файлового API AI Retopo Toolkit (сессия, атомарная отправка запроса, `status.json`, запуск Blender, решение о состоянии задачи). `BlenderJobStore`: история задач и события. `BlenderTools`: инструменты `blender.*`. |
| `modules/PackageBuilder/` | `PackageScanner`, `ExclusionRules`, `PackagePresets`, `ZipArchiveWriter` (minizip-ng), `ArchiveValidator` (чтение всех записей и проверка CRC), `PackageBuildJob`, `PackageBuilderTools`: регистрация `package.scan_project`, `package.build_archives`, `package.validate_archives`. |
| `ui/` | Тема: токены PM2 из `src/app/UiDesign.h` в графитовом варианте и иконки `VectorIcons` PM2. Навигация, Dashboard, страницы-заглушки, панель AI Assistant, Settings, Package Builder, Blender Processing, канал единственного экземпляра. |
| `src/meshflow/MeshFlowIpc.h` | Общий для PM2 и MeshFlow формат: JSON-строка в QLocalSocket. Сейчас обрабатывается только `activate`. `project.open`, `concepts.add`, `job.submit` и `job.status` описаны, MeshFlow их принимает и показывает на странице Connections, но не обрабатывает. |

Правила безопасности:
- UI и агент вызывают одни и те же инструменты.
- Агент (`Caller::Agent`) работает только внутри папок, выбранных в Package Builder.
- Инструмент, который пишет файлы (`requiresConfirmation`), агент без подтверждения
  пользователя запустить не может. Механизма подтверждения пока нет.

### Package Builder

1. **Скан.** Ищет в корне проекта папки категорий:
   - Blender, ZBrush, FBX, GLB/glTF, Unreal, Previews;
   - вместо папки Unreal подойдёт любая папка с `.uproject`.

   Считает файлы и размер с учётом исключений.
2. **Сборка.** Каждая категория собирается в отдельный ZIP:
   - сначала пишется `<имя>.zip.<token>.meshflow-partial`;
   - затем он проверяется: открывается, читаются все записи с проверкой CRC, сверяется
     список файлов и структура, ищутся временные файлы и вложенная папка Output;
   - только после этого файл переименовывается в итоговое имя.
3. **Защита данных.**
   - Существующий архив заменяется только при включённом Overwrite Existing или после
     подтверждения в диалоге.
   - При отмене или ошибке удаляются только свои `.meshflow-partial`.
   - Исходные файлы открываются только на чтение.
4. **Unreal.**
   - Действуют только правила для папок, поэтому уходят `Saved`, `Intermediate` и
     `DerivedDataCache`.
   - `.uproject`, `Content`, `Config` и `Source` не исключаются никогда.
   - В `Plugins` исключаются только сгенерированные папки, бинарники плагинов остаются.

### Blender Processing

Контракт: `D:\Projects\AI-Retopo-Toolkit\docs\development\agent-api.md` (протокол 1).
MeshFlow запускает Blender и ведёт историю задач, обработку ассетов делает Blender.

1. **Настройки** (Settings → Blender Processing):
   - Blender: `blender.exe` или папка с ним; по умолчанию Blender 5.2.2 LTS;
   - bridge script: `scripts/agent/start_bridge.py` из репозитория AI Retopo Toolkit;
   - необязательный манифест одобренных скриптов.
2. **Старт.** На странице выбирается папка пака. Имя ассета берётся из имени папки
   без `!` и пробелов по краям, затем нормализуется так же, как в тулките.
   Перед запуском MeshFlow проверяет:
   - папка существует;
   - в ней есть меши;
   - рабочий `.blend` ещё не существует или создан кнопкой **Prepare Pack**.
   **Prepare Pack** перемещает исходные папки и ZIP в `!SourceFiles`, переименовывает
   референсы и сохраняет стартовую сцену пользователя. Файл `pack.layout.json`
   связывает исходники с рабочим проектом. В **Phase 2 control** доступны пресет LOD
   (по умолчанию Standard) и отдельный переключатель LOD Renders.
3. **Запуск.**
   - Каждый воркер получает новую папку сессии
     `%LOCALAPPDATA%\MeshFlow\MeshFlowPipelineManager\blender\sessions\…`.
   - Blender стартует интерактивно с обычным профилем пользователя:
     `--python-exit-code 1 --python start_bridge.py`, `AIRETOPO_AGENT_FRESH=1`.
     Окно консоли не открывается, вывод уходит в `blender-console.log` сессии.
   - MeshFlow ждёт `session.json`, затем пишет запрос `pipeline.start` в
     `inbox/<id>.tmp` и переименовывает его в `.json`.
4. **Мониторинг.** Каждые 1,5 с MeshFlow читает `status.json` и показывает:
   - фазу, стадию и ассеты;
   - текущий файл, время и ETA;
   - Quad Remesher, Phase 2 и рендер;
   - heartbeat.

   Состояние «завершено» берётся только из ответа Blender. Если Blender закрылся
   раньше, задача помечается **Interrupted**. Если heartbeat молчит больше 30 с,
   показывается предупреждение: рендер может блокировать Blender.
5. **Перезапуск MeshFlow.** Задача хранится в `blender\jobs.json` (pid, сессия,
   job id), поэтому мониторинг продолжается после перезапуска.
6. **События.** Файл `blender\events.jsonl` получает `pipeline.completed`,
   `pipeline.failed` или `pipeline.interrupted`, не больше одного каждого типа на job id.
   Событие completed содержит:
   - blend, источник и имя ассета;
   - пути к отчётам Phase 1 и Phase 2;
   - число успешных ассетов;
   - поле `verification: "pending"` для будущего чек-листа качества.
7. **Инструменты агента.** Все они требуют подтверждения, если меняют файлы.
   - Пайплайн: `blender.prepare_pack`, `blender.pipeline_start`, `blender.pipeline_status`,
     `blender.job_status`. Для запроса из другого профиля MeshFlow передайте
     `job_id` и `session_dir` из ответа `blender.pipeline_start`. Добавьте каталог
     сессии в `granted_roots`. Инструмент возвращает состояние и данные Blender
     в `last_status`, включая `timings` после завершения.
   - Ассеты: `assets_list`, `assets_rerender`, `assets_relod`, `assets_rebake`, `assets_rename`.
   - Операторы: `operators_list`, `operators_describe`, `operator_run`.
   - Настройки сцены: `settings_describe`, `settings_set`.
   - Одобренные скрипты: `scripts_list`, `script_run`.

   Инструменты ассетов работают с последним воркером. С аргументом `blend` MeshFlow
   открывает в новом Blender готовый проект.
## Как добавить модуль

1. Добавьте код в `modules/<Имя>/`.
2. Зарегистрируйте операции функцией `registerTools(ToolRegistry&)`:
   - заполните дескриптор: JSON-схему, `pathArguments`, `writesFiles`, `requiresConfirmation`;
   - напишите обработчик `ToolResult(const QJsonObject&, ToolContext&)`;
   - обработчик сообщает прогресс и лог через контекст и проверяет `isCancelled()`.
3. Вызовите её в `main.cpp` и `tests/MeshFlowTests.cpp`. Если модуль заменяет
   запланированные инструменты, уберите их из `core/PlannedTools.cpp`.
4. В `core/PipelineCatalog.cpp` поставьте модулю статус `ModuleStatus::Ready`.
5. Добавьте страницу в `ui/`. Она вызывает модуль только через
   `ToolDispatcher::invokeAsync(..., Caller::Ui)`, не напрямую. Зарегистрируйте её
   в `MainWindow`, иначе останется заглушка `PlaceholderPage`.
6. Добавьте файлы в `CMakeLists.txt`: логику в `MeshFlowCore`, UI в `MeshFlowPipelineManager`.
7. Напишите тесты на синтетических данных.

## Что сознательно не сделано в v0.1

- 3D-генерация.
- Node editor и копия canvas PM2.
- Облако и автопубликация.
- Планировщик.
- LLM API и MCP-сервер.
- Постоянная связь с PM2.
