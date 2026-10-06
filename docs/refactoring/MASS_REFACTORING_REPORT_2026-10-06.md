# Полный массовый проход рефакторинга C++

Все 17 кандидатов исходного плана обработаны за одну непрерывную сессию. Дополнительно разделён MaskPaintCanvas, заголовки моделей TextNodeStates и NodeKind. Никакие React/TypeScript файлы не изменялись.

## История и исходные тесты

Перед переносом просмотрены история, CMake, tests и текущее дерево. Отправная точка — f770bd8: ранее выделенные painters, selection actions и классы modal. Предшествующий e43786e содержит tray, icons и Note toolbar; эти возможности сохранены. Ресурс resources/put_your_icon_here.txt оставлен без изменений.

Семь ранее untracked standalone contract suites являлись дополнительными проверками, но отсутствовали в CMake. Они не заменяют старый ImageContractTests: в них отсутствовала существенная часть старых контрактов. Их точки входа теперь вызываются через аргумент того же test executable; каждый CTest запуск создаёт собственный QApplication. Старые 460 проверок сохранены, а сценарии выделены в отдельные translation units. Legacy MigrationTests и альтернативные старые src/document/src/ui не удалялись.

## Что изменилось

Методы разделены по предметным обязанностям, а стабильный public API сохранён. CanvasWidget теперь содержит жизненный цикл/render orchestration; действия и ввод находятся в соответствующих модулях. Для четырёх крупных ветвей клика выделены методы обработки body с сохранением раннего выхода и порядка маршрутизации. GraphExecutionEngine использует локальный контекст одного узла, отдельный resolver, план и исполнителей семейств. NodeLayout использует общий контекст геометрии полей и отдельные семейства layout builders.

Окна разделены на UI, действия, документы/вкладки, execution и outputs. NodeEntity и NodeFactory разделены по портам и семействам данных. Codecs SceneSerializer, Gemini payload/transport и Batch submission/monitoring/results/journal имеют собственные файлы. TextNodeStates предоставляет отдельные типовые заголовки и совместимый umbrella include. Плотные строки перенесённого кода отформатированы clang-format с шириной 110 символов.

Это разделение обязанностей существующих классов и выделение исполнителей/геометрии. Оно сохраняет QObject ownership и интерфейсы; смена модели хранения, JSON schema, алгоритмов генерации или параллелизма не входила в работу.

## Размеры исходных фасадов

Колонка «до» относится к рабочей копии после предыдущего блока, а не к самому раннему аудиту. Суммарный код не исчез: он находится в новых модулях.

| Файл | До | После |
| --- | ---: | ---: |
| `src/app/AppHeader.cpp` | 679 | 87 |
| `src/app/ComfyWorkflowModal.cpp` | 697 | 72 |
| `src/app/ImageEditorModal.cpp` | 782 | 142 |
| `src/app/MainWindow.cpp` | 1565 | 115 |
| `src/app/MainWindowUi.cpp` | 915 | 653 |
| `src/app/MaskPaintCanvas.cpp` | 906 | 86 |
| `src/app/NodeInspectorDialog.cpp` | 764 | 124 |
| `src/canvas/CanvasBatchActions.cpp` | 726 | 562 |
| `src/canvas/CanvasImageEditorActions.cpp` | 982 | 762 |
| `src/canvas/CanvasTextController.cpp` | 695 | 180 |
| `src/canvas/CanvasTextNodeActions.cpp` | 1080 | 207 |
| `src/canvas/CanvasWidget.cpp` | 7709 | 196 |
| `src/canvas/NodeEntity.cpp` | 696 | 150 |
| `src/canvas/NodeFactory.cpp` | 624 | 101 |
| `src/canvas/NodeLayout.cpp` | 506 | 103 |
| `src/rendering/NodeUiRenderer.cpp` | 214 | 222 |
| `src/serialization/SceneSerializer.cpp` | 642 | 24 |
| `src/services/BatchImageService.cpp` | 246 | 78 |
| `src/services/GeminiClient.cpp` | 611 | 105 |
| `src/services/GraphExecutionEngine.cpp` | 849 | 171 |
| `src/core/text/TextNodeStates.cpp` | 767 | 5 |
| `tests/ImageContractTests.cpp` | 1350 | 1065 |

## Проверка после переноса всего объёма

Первую сборку запустили после переноса всех кандидатов и контрактов. Найденные ошибки namespace, дубли локальных размеров, передача upstream/fixtures и порядок объявления CMake groups исправлены до завершения.

Финальная команда: `powershell -NoProfile -ExecutionPolicy Bypass -File tools/build-native.ps1 -BuildDirectory build-mass-refactor -Test`.

- Release сборка приложения PromptModifier2, ComfyWorkflowRunner и всех тестовых целей прошла.
- CTest: **17/17 passed**, 14.10 секунды.
- Renderer: **107 pixel cases passed**, исходный baseline не изменялся.
- Сопоставление переноса: **525 исходных методов найдены**, тела **522** совпадают по токенам без учёта форматирования/comments и разбиения строковых литералов. Изменены только три диспетчера: mousePressEvent, getTextFields и processNextNode; их логика выделена в новые методы.
- **460/460 исходных диагностических проверок сохранены**, отсутствующих проверок нет. Дополнительные семь suites выполнялись отдельно.
- `git diff --check` прошёл.

Проверка тел методов и диагностики сохранена в MASS_TRANSFER_AUDIT_2026-10-06.json. Перечень изменённых/добавленных файлов — MASS_CHANGED_FILES_2026-10-06.json. Финальная сборка: локальный ignored MASS_BUILD_2026-10-06.log и build-mass-refactor/Testing/Temporary/LastTest.log.

Реальные облачные запросы и ручной обход всех UI действий не выполнялись. Автоматические проверки не гарантируют отсутствие ошибок во всех возможных состояниях. Скорость CPU/GPU до и после не измерялась; цель этой работы — читаемость и удобство редактирования.

## Локальные коммиты переноса

Каждый исходный модуль вместе с новыми translation units и CMake фиксировался отдельно. Общие исправления интеграции и форматирование фиксируются заключительным коммитом после успешной проверки. Push не выполнялся.

```
1500e78 refactor(canvas): separate pointer routing and node action families
5a3eabf refactor(graph): isolate input resolution, planning and typed node executors
c26d3a0 refactor(layout): centralize geometry context and split text-field layout families
559e234 refactor: separate MainWindow responsibilities
a03b932 refactor: separate AppHeader responsibilities
e9ec452 refactor: separate NodeInspectorDialog responsibilities
36526af refactor: separate ComfyWorkflowModal responsibilities
b8f4e42 refactor: separate ImageEditorModal responsibilities
2dbf287 refactor: separate CanvasTextController responsibilities
c9a289f refactor: separate NodeEntity responsibilities
c396190 refactor: separate NodeFactory responsibilities
438d332 refactor: separate SceneSerializer responsibilities
4353e61 refactor: separate GeminiClient responsibilities
c346a13 refactor: separate BatchImageService responsibilities
62d5314 refactor(text): separate seven state codecs and legacy adapters
11fd96b refactor(mask): separate raster painting, gestures, history and transforms
b7229fb refactor(rendering): isolate node cache content fingerprint
3b04d05 refactor(tests): split contract scenarios and register seven supplemental suites
140f09a refactor(model): isolate stable node kind enumeration
ef2707d refactor(text): expose focused state headers with compatibility umbrella
12237ba docs: replace incremental stages with complete batch refactoring workflow
85be946 refactor: focus remaining MainWindowUi action modules
8950ab0 refactor: focus remaining CanvasTextNodeActions action modules
fc1b09d refactor: focus remaining CanvasImageEditorActions action modules
73332ed refactor: focus remaining CanvasBatchActions action modules
```
