# Сценарии приёмки native переноса

Статус всех сценариев на момент составления плана: **не выполнены**. Это будущие проверки, не отчёт о тестировании. Каждый ID должен появиться в coverage matrix с evidence; общий smoke test не закрывает все строки.

До запуска сценариев подготовить fixtures:

- Baseline JSON для всех 27 типов с default, наполненным и legacy payload.
- PMC одной вкладки и PMP минимум с 3 вкладками, groups, connections, catalogs/settings и originals.
- 3 карточки персонажей с 3 ratios каждая; NOTE с 12 references и captions.
- IMAGE_INPUT с single crop, nonuniform grid, frames и batch per-image configs.
- Script с 3 сценами, 12 frames, character aliases, image/video prompts и scene contexts.
- Image editor A/B с пустыми positional slots, sequences и partial results.
- PNG prompt EN/RU, transparent PNG, JPEG/WebP, corrupt image, огромная картинка и набор уникальных assets.
- Audio/video clips и linked refs, marker JSON, GLB с PBR/textures/alpha.
- Записанные Gemini/OpenAI/Tripo/Drive ответы normal/error/partial/cancel; ключи/личные данные удалены.
- Screenshots source на фиксированных viewport/DPI/theme/language/zoom/scroll/focus.

## 1. Загрузка, окно, интерфейс

| ID | Действие | Ожидаемый результат |
|---|---|---|
| UI001 | First launch без сессии | Welcome, исходные controls/defaults, тёмный фон без белой вспышки |
| UI002 | Start / Start new / Restore | Отдельные правильные сценарии, существующая сессия не теряется без подтверждения |
| UI003 | Titlebar drag/double click | Window move/maximize/restore; клики по controls не начинают drag |
| UI004 | Toggle always-on-top | UI state и native флаг согласованы, persist согласно source |
| UI005 | Minimize/close при 4 сочетаниях tray preferences | Правильное скрытие/закрытие, окно возвращается из tray |
| UI006 | Save and exit while dirty | Последний ввод сохраняется; close только после обработки результата save |
| UI007 | Switch 6 toolbar view modes | Каждая группа видима точно по isGroupVisible |
| UI008 | Classic/modern/compact/auto-hide | Геометрия, spacing, tooltips, animation и hit regions совпадают с эталоном |
| UI009 | Open each menu у 4 краёв | Popup остаётся доступным, click outside/Escape/keyboard работают |
| UI010 | Assign all 8 quick slots, restart | Slots и действия сохранены |
| UI011 | Hold Tab / choose / release / blur | Radial opens/creates/cancels как source; state не застревает |
| UI012 | Open QuickSearch/QuickAdd/ConnectionQuickAdd | Разные фильтры и placement, результат создания корректен |
| UI013 | Settings all и 7 individual tabs | Все controls и collapsible sections доступны |
| UI014 | Move/resize dialog, сменить монитор | Position/size restore и clamp, окно не теряется за экраном |
| UI015 | Toast success/info/warning/error + restore | Тип/текст/action/срок/close корректны, log появляется |
| UI016 | Help/tutorial complete/skip | Все steps/targets/ожидания переходят корректно, не создаётся duplicate workflow |
| UI017 | Open debug console, 250 messages | Ограничение буфера/уровни/details/clear соответствует source |
| UI018 | Open ImageViewer with 5 originals | Gallery, pan/zoom, next/prev, dimensions, copy/download originals |
| UI019 | App fullscreen vs node fullscreen | Независимые состояния и корректное возвращение |
| UI020 | Dropdown/tooltip/modal над D3D canvas | Видимы сверху, clipping/focus/capture корректны |

## 2. Канвас, клавиатура, граф

| ID | Действие | Ожидаемый результат |
|---|---|---|
| CAN001 | Import known React transform | Те же screen positions при данном viewport |
| CAN002 | Wheel у pointer 10 раз в обе стороны | Pivot сохраняется, clamp/factor совместимы |
| CAN003 | Wheel внутри textarea/list/node | Прокрутка элемента, камера неподвижна |
| CAN004 | Zoom slider -/+ и reset | Точная nonlinear mapping source |
| CAN005 | Pan/zoom-tool/pinch/touch | Корректные capture и transform без drift |
| CAN006 | Short RMB vs drag >3px | Context menu vs window move, suppression после drag |
| CAN007 | Click/Ctrl/Shift/marquee selection | Состав selection и modifier semantics совпадают |
| CAN008 | Drag 5 selected nodes с snap/guides | Геометрия и подсказки корректны, один undo step |
| CAN009 | Drag input/button/scrollbar | Нода не перемещается |
| CAN010 | Align/distribute 4 nodes | Все 8 alignment types; collapsed bounds учитываются |
| CAN011 | Group/create/rename/resize/ungroup | Nodes/edges preserved, padding bounds верны |
| CAN012 | Drag node в/из group | Правильные membership/position/connections |
| CAN013 | Copy/paste group 2 раза | Новые IDs всех refs, originals/edges и relative positions сохранены |
| CAN014 | Empty clone vs clone with content | Разные payloads; original images не теряются |
| CAN015 | Delete then restore до 7500ms | Восстановлены payload, edges, group и assets |
| CAN016 | Multiple delete + collective restore | Все допустимые ноды восстановлены без duplicated IDs |
| CAN017 | Delete с active batch | Блокировка с уведомлением, данные не удалены |
| CAN018 | Collapse/pin/hide handles + redraw | Effective rect/ports/UI state корректны |
| CAN019 | Dock 11 modes, then undock | Исходный original rect восстановлен, proxy connections рабочие |
| CAN020 | Restricted docking node | Доступные source действия; запрет не обходится shortcut |
| CAN021 | Detach mini-app и редактировать с двух представлений | Одна модель и assets, no divergent snapshots |
| CAN022 | Close detached/reattach/delete original | Окна и ghost очищены, нет stale callbacks |
| CAN023 | Ctrl+Z в textarea vs canvas | Приоритет editor undo, canvas не меняется |
| CAN024 | Ctrl+W/K/Space в поле | Source exceptions до input filtering сохранены |
| CAN025 | F/Space/D/G/Z с 0/1/2 selected nodes | Контекстные действия, не каркасные shortcuts по умолчанию |
| CAN026 | M на selected MEDIA_VIEWER | Marker, без новой ноды |
| CAN027 | Lose focus with Ctrl/Alt/Z/Tab held | Modifiers/menu/capture сброшены |
| CAN028 | Large coordinates/distant origin | Нет visible jitter/hit mismatch |
| GR001 | Connect every allowed port pair | Тип/handleID/данные соответствуют registry |
| GR002 | Invalid/self/exact duplicate edge | Нет испорченных или duplicated связей |
| GR003 | Multiple sources same handle | Source policy/order, не универсальная one-edge restriction |
| GR004 | Drag input existing last edge | Reconnect именно ожидаемой связи; cancel/drop semantics |
| GR005 | Cutter spaghetti и orthogonal | Пересечение и tolerance правильны на 10/100/200% zoom |
| GR006 | Insert/remove chain of reroutes | Тип наследуется, deletion reconnect и undo корректны |
| GR007 | Dynamic frame/card/section output | Данные и hit rect меняются с view state |
| GR008 | Input A/B в sequence editor modes | Correct destination port, placeholders preserved |
| GR009 | NOTE note/reference switch | Default и all_images/all_captions outputs правильны |
| GR010 | Thumbnail UI vs full-res execution | AI/export получают оригинал |
| GR011 | Change geometry only | Нет JSON reparse/AI request/dirty data-save storms |
| GR012 | Change upstream payload | Зависимые consumers обновлены, unrelated ноды не вычисляются |
| GR013 | Execute backward dependency chain | Каждая dependency исполнена до consumer, updated result downstream |
| GR014 | Forward chain с двумя branches | Documented source first-edge semantics; без молчаливого all-branches |
| GR015 | Cycle в imported graph | Нет бесконечного выполнения; понятный diagnostic |
| GR016 | Chain switch tab + stop/error | Results к исходной вкладке, correct cleanup, no double download |

## 3. Ноды и редакторы

К каждому сценарию N дополнительно применяются 9 пунктов «Правило закрытия ноды» в NODE_PARITY_RU.md. Проверяется каждый control/action, а не только главный generate button.

| ID | Проверка | Ожидаемый результат |
|---|---|---|
| N001 | TEXT_INPUT library/random/dictation | Prompt insert/save, stop/cancel/transcribe и persistent value |
| N002 | IMAGE_INPUT full/single/grid | Original/crop/slices/selectedCells/dividers/borders соответствуют пикселям |
| N003 | IMAGE_INPUT frames/subdivisions | Add/duplicate/delete/reindex/export правильны |
| N004 | IMAGE_INPUT batch 150 files | Per-image/global config, folderStructure, ZIP/cancel/progress |
| N005 | Image slices/frames -> NOTE | Captions и оригиналы связаны верно |
| N006 | PROMPT_PROCESSOR flags/models | Exact request fields/templates, input/output priority |
| N007 | VIDEO_PROMPT_PROCESSOR enhance/chain | Video-specific template и output |
| N008 | IMAGE_OUTPUT Google/OpenAI | Ratio/size/quality/format/custom prompt/default resolve |
| N009 | IMAGE_OUTPUT batch/copy/expand/download | Originals, metadata и states, effects exactly once |
| N010 | VIDEO_OUTPUT modes/resolution/duration | Model-dependent controls и correct generate request |
| N011 | PROMPT_ANALYZER sections/characters | Editable sections и corresponding outputs |
| N012 | CHARACTER_ANALYZER character/clothing | Отдельные данные, errors и clipboard |
| N013 | CHARACTER_GENERATOR count/type/styles | Все source options, structured generation/edit/save |
| N014 | CHARACTER_CARD 12 cards × 3 ratios | Assets без лимита 100 slots, width/reorder/output/import/export |
| N015 | Character section modify + OCR prompt | Target card/section верны, aliases preserved |
| N016 | IMAGE_ANALYZER describe/OCR/prompt/chain | Correct full-res source и separate outputs |
| N017 | IMAGE_EDITOR single | Input A/B/reorder/prompt/outpainting/controls/results |
| N018 | IMAGE_EDITOR 4 sequence modes | Correct order/ref rules/selected frames/partial result |
| N019 | IMAGE_EDITOR gallery actions | Use-as-input/raster/detach/NOTE/ZIP, no cache collision |
| N020 | IMAGE_SEQUENCE_GENERATOR 3 scenes | Concepts/style/context/combine/replace/output mapping |
| N021 | Sequence selected generation/aspect filter | Только выбранные frames, originals и statuses |
| N022 | PROMPT_SEQUENCE_EDITOR reorder/modify | Source/modified/context/style/character metadata retained |
| N023 | Move modified one/all -> source | Correct frame/scenes/topology, no stale selection |
| N024 | GEMINI_CHAT multi-turn/attachments/search | Conversation, Markdown/code/grounding and errors |
| N025 | TRANSLATOR text and image OCR | Target language, editable input/result, no-text fallback |
| N026 | SCRIPT_GENERATOR structured output | summary/detailedCharacters/scenes/language shape |
| N027 | SCRIPT_VIEWER legacy/translation/ports | All formats/sections/frame IDs/export |
| N028 | NOTE reorder/shuffle/undo/minimal | Captions-original association preserved |
| N029 | DATA_READER mixed arrays/text/media | Auto read/manual/dimensions/MIME and playback |
| N030 | PROMPT_SANITIZER request/result | Exact cleaning template and output |
| N031 | VIDEO_EDITOR media bin/folders/linked slots | Root/folders/rename/delete/order/placeholders |
| N032 | Timeline move/trim/layers/mute | start/duration/offset, preview/audio sync and state |
| N033 | VIDEO_EDITOR restart | Durable media refs и persisted timeline |
| N034 | MEDIA_VIEWER file/URL/relink/markers | Player/global controls, marker JSON and no source loss |
| N035 | DATA_PROTECTION each of 7 games | Hub/play/pause/score/save/resume/input/audio |
| N036 | POSE_CREATOR drag/IK/AI/render | 18 joints, stable IDs/metadata and output resolution |
| N037 | THREE_D_GENERATOR single/multiview | Slots/seeds/texture/task states and GLB handling |
| N038 | Native 3D preview orbit/materials | Texture/PBR/alpha/autoRotate/bg visual baseline |
| N039 | Raster editor all 6 tools | Drawing/transform/zoom/eyedropper with correct coordinates |
| N040 | Raster fit/fill/flip/freeAspect/apply/cancel | Original quality, dimensions and transparent background |
| N041 | Raster remove bg/object/modify | Request context/busy/errors/result applies to source |

## 4. Сохранение, очередь, сеть, облако

| ID | Действие | Ожидаемый результат |
|---|---|---|
| DAT001 | PMC round-trip all 27 types | Semantically equal values, unknown fields, ports/assets |
| DAT002 | PMP round-trip 3 tabs/settings/catalogs | activeTab, titles, groups/cache/settings retained |
| DAT003 | CHAR object/array with 3 ratios | Full-size originals and descriptions без thumbnail substitution |
| DAT004 | Legacy canvas/JSON/.pmproj import | Correct discriminator/camera/id mapping |
| DAT005 | script-modifier formats import | Reject без изменения текущего документа |
| DAT006 | Invalid JSON/duplicate IDs/NaN/dangling refs | Transactional reject/diagnostic, safe existing state |
| DAT007 | Unknown node type/fields round-trip | Safe placeholder и original payload retained |
| DAT008 | Open current tab vs external drop | Correct replace/new-tab behavior and confirmation |
| DAT009 | Autosave interval/count/disable | Countdown/snapshot/retention, defaults 60/5/2 |
| DAT010 | HistoryLimit=0 / launch limit 1..5 | Unlimited-history и bounded-launch semantics |
| DAT011 | Crash during write / disk full | Last valid data survives, dirty/error остаются |
| DAT012 | Startup primary corrupt, backup valid | Restore правильной валидной версии, no empty overwrite |
| DAT013 | Restore/delete/open backup folder | Screenshot/time/grouping/current session preservation |
| DAT014 | Import Electron exported session | Все tabs/assets, no direct assumption of IndexedDB read |
| DAT015 | Copy/paste image-input-data/note-data/cards/group | Full topology/meta/originals preserved |
| DAT016 | PNG metadata EN/RU and repeated save | Signature/chunks/CRC/read back корректны |
| DAT017 | ZIP names/paths/format/MIME | Real encoding, Unicode names и per-folder structure |
| DAT018 | Catalog CRUD/move/copy/insert/export 5 types | Parent IDs/contents/ID remap, folder cycles blocked |
| DAT019 | Delete history item vs lifetime stats | Lifetime retention follows source semantics |
| DAT020 | Asset GC with undo/history/catalog owner | No referenced original removed |
| Q001 | 8 local tasks enqueue | Source scheduling order и bounded running limit |
| Q002 | Cancel queued/running/all-node/remove/retry | Valid state machine и no stale callbacks |
| Q003 | Local task complete after tab switch | Result к original tab/node/frame |
| Q004 | Pending batch restart | Poll existing remote job, no resubmit |
| Q005 | Batch forming cancel | Correct local cleanup before/after submit |
| Q006 | Batch unordered JSONL / partial success | Match by IDs, individual errors retained |
| Q007 | Repeated fetch results | No duplicate history/stats/assets/download |
| Q008 | Device filter/all/local/isolation | DisplayName parsing/device ID/name persisted |
| Q009 | Restore finished/failed cards settings | Visible cards восстановлены по preferences |
| Q010 | Batch missing target tab/node | Controlled orphan result handling, no wrong active tab write |
| Q011 | Native OpenAI batch unavailable | Source fallback policy distinguishable, no fake native success |
| Q012 | Tray/minimized batch complete | Services continue, notification/counters correct, GPU idle |
| NET001 | Missing/invalid key, quota, safety rejection | Correct UI error, credentials never printed |
| NET002 | Timeout/offline/proxy/redirect | Cancellation/error with no UI freeze |
| NET003 | Ambiguous paid request retry | No uncontrolled double-submit |
| NET004 | Request/response fixture all provider methods | Exact templates/schema/config/refs and parses |
| NET005 | Tripo canceled/failed/expired URLs | State/errors/output cleanup correct |
| CLD001 | Drive sign-in/disconnect/expired token | Setup/status/auth flow correct |
| CLD002 | Save/load/sync all catalog types | driveFileId and local content consistent |
| CLD003 | Cleanup duplicates/delete/clear folder | Correct confirmation/scope and no accidental local erasure |
| CLD004 | Offline/conflicting edits during sync | Local data retained, deterministic conflict handling |

## 5. Settings, язык, статистика, performance, выпуск

| ID | Действие | Ожидаемый результат |
|---|---|---|
| SET001 | Iterate every stored setting key | UI/getter/setter/default/persistence/reset/import mapping |
| SET002 | 20 themes / static-dynamic backgrounds | Correct tokens, node/panel/input independence |
| SET003 | 14 panel animation modes + detailed config | Visual clock/config/reset and auto-hide |
| SET004 | 29 cursor skins / all pointer roles | Geometry/color/click effects and native hotspot |
| SET005 | 7 connection styles/config/colors/direction | Correct effect/time and culling |
| SET006 | All 11 locales, secondary language toggle | Labels/fallback/placeholders and target-language independence |
| SET007 | RU/EN/CJK/emoji/IME at DPI 100/125/150/200 | Input/caret/line breaks/focus and no blur |
| SET008 | Text-menu/spelling/dictionary/ignore | Exact actions/suggestions/persistent words |
| SET009 | Microphone switch/device absent + cancel | Correct capture cleanup and meter/transcribe |
| SET010 | Every sound event/preset/volume/disabled | Correct audible result, no main-thread blocking |
| ST001 | Statistics periods/filters/custom dates | Date/count/category/model/ratio/resolution/search/mode correct |
| ST002 | Normal/batch records, repeated completion | Deduplicated counts and lifetime total |
| ST003 | Stats CSV/JSON export/clear/sync history | Exact data and clear scope, no accidental image deletion |
| VIS001 | 27 node visual sheets, normal/collapsed/busy/error | Geometry/type/colors/controls comparable to source |
| VIS002 | Menus/panels/docked/detached screenshot diff | Z-order/clipping/scroll/focus and measured tolerances |
| PERF001 | 100/500/1000/5000 unique images | Report CPU/GPU p50/p95/p99, visible/total, RAM/VRAM |
| PERF002 | 5000 nodes with 100–200 complex visible | Node UI benchmark separate from image benchmark |
| PERF003 | 10000 edges crossing viewport | Correct visibility and geometry cache; no full CPU rebuild |
| PERF004 | 30 min text/hover/resize/theme switches | Old textures/caches reclaimed, bounded memory |
| PERF005 | Batch + import + autosave + drag | Responsive main thread, upload/worker backpressure |
| PERF006 | Idle/minimize/restore/DPI/device loss | Idle renderer stops, services survive, recovery no data loss |
| REL001 | Clean Windows 10/11 x64 VM | Release runs with packaged Qt/codecs/resources |
| REL002 | No Node/Electron/browser runtime installed | Native core editor still runs and works offline |
| REL003 | Installer/uninstaller + existing data | User data preserved per packaging policy |
| REL004 | Unicode/long paths/non-admin profile | Files/assets/session/download folders work |
| REL005 | Coverage/deviation final audit | No unclassified reachable action, stub or missing schema field |

## 6. Горячие клавиши: контрольная таблица

Фактический полный исходный алгоритм и приоритеты лежат в SOURCE_CONTRACTS.md, раздел useHotkeys. Не воспроизводить только краткий список shortcut labels из Help.

| Контекст | Клавиша | Действие |
|---|---|---|
| Общий, в том числе input | Ctrl+W | Закрыть active tab |
| Общий, в том числе input | Ctrl+Space | Catalog |
| Общий, в том числе input | Ctrl+K | Settings toggle |
| Канвас | Ctrl+S/O/H/T | Save canvas / load / history / queue |
| Канвас | Ctrl+Z / Ctrl+Shift+Z / Ctrl+Y | Position undo / redo |
| Канвас | Ctrl+C | Selected text has priority; иначе last-selected value/group path |
| Канвас | Ctrl+V / Ctrl+Shift+V | Paste / alternative paste |
| Канвас | Ctrl+A / Alt+A | Select all / deselect |
| 0 selected | Space | QuickAdd; не frame-all каркаса |
| 0/1 selected | F | QuickSearch; не frame selection каркаса |
| >1 selected | F/T/B/R/E/D | Align left/top/bottom/right/center-x/center-y |
| >1 selected | Ctrl+D / Ctrl+E | Distribute horizontal / vertical |
| >1 selected | Z | Position undo |
| 1 selected | D / Ctrl+D | Empty clone / clone with content |
| Selected | Delete/X; Shift bypass | Delete confirmation / instant deletion |
| Selected | H | Collapse |
| >1 selected | G | Group |
| <=1 selected | G | Add GEMINI_CHAT |
| Канвас | Tab hold/release | Radial menu |
| Канвас | 1..8 | Quick slots |
| Канвас | Shift+F | App fullscreen |
| Канвас | Shift+W/E/L | Snap / line style / smart guides |
| Канвас | T/I/A/P/O/M/L/N/Q/E | Text/image/analyzer/processor/output/media/translator/note/prompt-sequence/video-editor |
| Канвас | Shift+A/I/C/R/V/Q/T/P/O | Image-analyzer/editor/character-gen/data-reader/script-viewer/image-sequence/3D/video-processor/video-output |
| Канвас | Ctrl+Shift+A/C | Character analyzer/card |
| Канвас | V/C/S/R | Edit/cutter/selection/reroute tools |
| <=1 selected без Ctrl | Z held | Temporary zoom interaction |
| Selected media viewer | M | Marker, local player shortcuts have priority |

Некоторые исходные комбинации обрабатываются по порядку раньше других. Сохранить алгоритмический приоритет, физические scan codes при RU раскладке и input filtering; не генерировать автоматически независимые QAction для каждой строки этой таблицы.
