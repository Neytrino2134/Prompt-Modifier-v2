# Массовый рефакторинг нативного C++ приложения

Рабочая копия: D:\Projects\Prompt-Modifier-v2. Дата: 6 октября 2026.

Цель — разделить все кандидаты исходного аудита по обязанностям, сохранить функциональность, UI, JSON, сетевые контракты, порядок событий и асинхронное завершение. Исходный аудит сохранён в CPP_REFACTORING_AUDIT_RU_2026-10-06.md.

## Один непрерывный проход

1. Прочитать историю и текущие изменения, определить назначение tests. Сохранить чужие изменения и все исходные проверки.
2. Перенести весь объём без промежуточных сборок. Для каждого исходного файла фиксировать его новые модули и CMake отдельным локальным коммитом.
3. После переноса всех кандидатов выполнить общую сборку приложения, runner и всех тестовых целей; запустить CTest одной командой. Исправлять обнаруженные ошибки и повторять необходимую проверку до прохождения.
4. Сопоставить перенесённые методы и проверки с исходником, проверить diff и зафиксировать итоговый статус. Не объявлять завершение по числу строк или промежуточному коммиту.

## Полный охват

| Исходный модуль | Граница ответственности новых файлов |
| --- | --- |
| CanvasWidget | Pointer press/move/release, keyboard/IME, menus, clipboard, media transfer, scene actions; ImageInput, ImageEditor, ImageOutput, text, chat, sequence, 3D и Batch actions. Сложные ветви клика изображения выделяются в отдельные методы с сохранением приоритета. |
| NodeUiRenderer | Существующие painters всех семейств, общий paint context, отдельный fingerprint кеша. |
| ImageEditorModal / MaskPaintCanvas | UI composition, инструменты, генерация; raster painting, gestures, history и transforms отдельно. |
| MainWindow | UI/menu composition, workspace/results, вкладки/autosave, оконные события и пользовательские действия. |
| ImageContractTests | Сценарии chat/text/analysis/sequence/image transforms/editor provider/3D/Batch/cache/clipboard; сохранить старые проверки и дополнительно подключить семь существующих standalone suites. |
| GraphExecutionEngine | План исполнения, разрешение входов, локальный контекст узла и исполнители text/image/sequence/3D/relay. |
| TextNodeStates | Семь отдельных state codecs и заголовков; прежний umbrella include сохраняется. |
| NodeInspectorDialog | Панели, работа с изображениями и действия инспектора. |
| ComfyWorkflowModal | UI, editing/validation, execution lifecycle и outputs. |
| NodeEntity | Порты, сетка/выделение ячеек, кадры, галерея; отдельный стабильный enum. |
| CanvasTextController | Editing session, projection, pointer input, keyboard/IME и clipboard. |
| AppHeader | Строки UI, status/timers и window/actions. |
| SceneSerializer | Native codec, React importer, clipboard codec; прежний фасад file IO. |
| NodeFactory | Defaults/ports семейств text/image/media/sequence/3D. |
| GeminiClient | Text, vision/chat, image payload и image transport. |
| NodeLayout | Общая геометрия контекста и отдельные семейства полей. |
| BatchImageService | Submission/upload, monitoring/cancel, results и journal. |

## Условия сохранения поведения

Перенос существующих тел методов не заменяет их новыми алгоритмами. Public API, enum values, defaults, dirty/version, QObject ownership, Qt connection contexts, callback captures, run guards и схемы документов сохраняются. Не вводить новую модель параллелизма или повторную отправку POST. Pixel baseline renderer не перегенерировать для сокрытия расхождений.

## Проверка и отчёт

Команда общей проверки: `powershell -NoProfile -ExecutionPolicy Bypass -File tools/build-native.ps1 -BuildDirectory build-mass-refactor -Test`.

Итоговые результаты и ограничения записать в STATUS.md и MASS_REFACTORING_REPORT_2026-10-06.md. Проверка автоматических контрактов не является ручной проверкой всех визуальных действий или реальными облачными запросами.
