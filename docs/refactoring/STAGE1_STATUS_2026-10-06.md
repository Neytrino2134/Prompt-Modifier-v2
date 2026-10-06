# Рефакторинг C++ — состояние на 6 октября 2026

## Завершённый первый блок

Рефакторинг выполняется по `CPP_REFACTORING_PLAN_RU_2026-10-06.md`. Этот отчёт описывает завершённый блок; весь план R0–R8 ещё не завершён.

| Область | До переноса | После | Результат |
| --- | ---: | ---: | --- |
| NodeUiRenderer.cpp | 4442 строки | 214 строк | 22 функции отрисовки в модулях семейств, общие primitives/header, context с ограниченным доступом. |
| ImageEditorModal.cpp | 1791 строка | 782 строки | ColorPickerWidget и MaskPaintCanvas имеют собственные заголовки/реализации. |
| ImageEditorModal.h | 360 строк | 147 строк | Описывает окно редактора; прежний include по-прежнему предоставляет оба вспомогательных класса. |
| CanvasWidget.cpp | 7821 строка | 7709 строк | Выравнивание/распределение вынесено в CanvasSelectionActions; source API NodeAlignMode сохранён через alias. |

CanvasWidget вырос с момента первого аудита из-за внешних изменений. Значение 7821 относится к копии непосредственно перед нашим переносом, а не к старой инвентаризации 7616 строк. Существующие изменения сохранены; чужие файлы не откатывались.

NodeUiRenderer сохраняет cache hash, invalidation, texture upload, масштаб 4×, clipping, outer border и ранние возвраты для collapsed/reroute. Новые painters не владеют QWidget, scene, GPU или async state. Максимальный новый painter — ImageInputNodePainter, около 810 строк; новая структура не создаёт файлов свыше 2000 строк.

CanvasSelectionActions сохраняет обновление scene перед status callback, одну запись в историю и прежние сообщения. Прямое обновление bounds перед MoveEntitiesCommand оставлено как в исходном коде: изменение notification semantics не включено в механический перенос.

Raster/mask редактор отделён от основного AI Image Editor узла. Методы, signals, настройки, обработка жестов и алгоритмы mask/composite перенесены без изменения; CMake/AUTOMOC обновлены для новых классов во всех затронутых targets.

## Проверка

- Исходный MSVC Release build в новой `build-refactor`: **8/8** существующих CTest checks прошли до изменений.
- Pixel baseline получен из исходного renderer **до** извлечения функций. Повторный запуск исходного exe подтвердил повторяемость эталона.
- **107** сценариев сравнивают SHA256 всех RGBA pixels и размеры: все 32 NodeKind, default/selected/collapsed, режимы ImageInput, populated/running/second-page/source-B ImageEditor, previews и активное текстовое поле. После рефакторинга все результаты совпали.
- Новый CanvasSelectionTests проверяет восемь alignment modes, разные размеры/отрицательные координаты, selection, spatial queries, порядок status/history, Undo/Redo, empty/single selection и overlapping distribution.
- Существующий image_and_document_contracts дополнительно проверяет mask brush/opacity, rectangle/eraser, raster pencil, undo/redo, composite и ColorPickerWidget.
- Итоговый свежий incremental Release build: **10/10 CTest checks passed**; native_workspace_smoke также прошёл.
- `git diff --check` для изменённых нами tracked source/CMake файлов прошёл. Общая проверка дерева обнаруживает существующую пустую строку EOF в resources.qrc, который не редактировался этим рефакторингом.

Build/test logs (локальные ignored файлы): `BASELINE_BUILD_2026-10-06.log`, `RENDER_BASELINE_BUILD_2026-10-06.log`, `REFACTOR_BUILD_2026-10-06.log` в этой папке. Исходные копии renderer, CanvasWidget и modal и исходный тестовый exe сохранены локально в ignored `build-refactor/refactor-originals/`.

Сетевые платные запросы и interactive manual UI review не выполнялись. Pixel checks используют CPU/offscreen QPainter, Qt 6.8.2, bundled PT Root UI Regular и DPI 96; они не проверяют GPU texture lifecycle или всякое возможное состояние интерфейса. Реальная performance до/после не измерялась; уменьшение файлов не считается доказательством ускорения.

## Воспроизведение

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools/build-native.ps1 -BuildDirectory build-refactor -Test
```

CTest задаёт offscreen backend, plugin path и DPI автоматически. `tests/NodeRenderingTests.cpp` подменяет только font provider Application, чтобы исключить пользовательские QSettings и MainWindow; сравниваемые версии используют один provider. Обычное приложение использует настоящий Application::getMainFont.

`tests/fixtures/node-rendering-baseline.json` — проверенный эталон исходной отрисовки. Не пересоздавать его автоматически при несовпадении: сначала выяснить, изменились ли pixels, Qt, font или окружение. При намеренном UI изменении новый эталон требует проверки ожидаемого результата. `NodeRenderingTests --compare <manifest> <image-directory>` может сохранить изображения всех сценариев для диагностики; выставить те же Qt environment variables, что в CTest.

## Файлы этого блока

Изменены:

- `CMakeLists.txt`
- `src/rendering/NodeUiRenderer.cpp`
- `src/canvas/CanvasWidget.cpp`
- `src/canvas/CanvasWidget.h`
- `src/app/ImageEditorModal.cpp`
- `src/app/ImageEditorModal.h`

Добавлены:

- `src/rendering/nodes/NodePaintContext.h`
- `src/rendering/nodes/NodePainters.h`
- `src/rendering/nodes/NodePaintPrimitives.h`
- `src/rendering/nodes/NodePaintPrimitives.cpp`
- `src/rendering/nodes/NodeChromePainter.cpp`
- `src/rendering/nodes/BasicNodePainter.cpp`
- `src/rendering/nodes/ImageInputNodePainter.cpp`
- `src/rendering/nodes/ImageEditorNodePainter.cpp`
- `src/rendering/nodes/ImagePreviewNodePainter.cpp`
- `src/rendering/nodes/TextNodePainter.cpp`
- `src/rendering/nodes/ChatNodePainter.cpp`
- `src/rendering/nodes/SequenceNodePainter.cpp`
- `src/rendering/nodes/ThreeDNodePainter.cpp`
- `src/rendering/nodes/BatchPrepareNodePainter.cpp`
- `src/rendering/nodes/ComfyNodePainter.cpp`
- `src/canvas/CanvasSelectionActions.h`
- `src/canvas/CanvasSelectionActions.cpp`
- `src/app/ColorPickerWidget.h`
- `src/app/ColorPickerWidget.cpp`
- `src/app/MaskPaintCanvas.h`
- `src/app/MaskPaintCanvas.cpp`
- `tests/NodeRenderingTests.cpp`
- `tests/CanvasSelectionTests.cpp`
- `tests/fixtures/node-rendering-baseline.json`
- `docs/refactoring/STATUS.md`

Документ плана и исходная инвентаризация добавлены в предыдущем аналитическом блоке. Transformation scripts находятся только в ignored build-refactor и не входят в исходники приложения. Commit этого блока не создан; push не выполнялся.

## Оставшиеся этапы

- R0: технический baseline готов; полноценный ручной UI/performance baseline остаётся открытым.
- R1: добавлены отдельные contract suites; разделение существующего ImageContractTests main ещё не выполнено.
- R2: извлечение renderer завершено и pixel parity проверена; общая geometry/hit testing работа относится к R4.
- R3: selection alignment извлечён; большие mouse handlers, узловые действия, clipboard/import/export остаются.
- R4–R6: взаимодействие canvas, исполнители графа, workspace и serializers ещё требуют выделения.
- R7: классы raster modal разделены; внутренние gesture/document/composition обязанности MaskPaintCanvas, inspector/factory/state и сервисы ещё открыты.
- R8: общие source groups renderer/modal заведены; аудит legacy targets и удаление недостижимого кода не выполнены.

Следующий безопасный блок: извлечь ImageEditor interaction handlers из CanvasWidget с фиксацией click precedence, sparse frame indices, A/B paging и Undo/Redo; не менять при этом NodeLayout координаты или async execution. Перед началом сверить актуальную рабочую копию, так как в проекте были параллельные внешние изменения.
