# Спецификация паритета всех нод

Эта спецификация дополняет NATIVE_MIGRATION_PLAN_RU.md. Размеры — начальные width × height в логических px из onAddNode/useEntityActions, а не minimum sizes. Минимумы, порты и defaults приведены точно в SOURCE_CONTRACTS.md. Для каждой ноды обязательны также общие header, menus, collapse, resize, clipboard, docking/detach и сохранение из основного ТЗ, если исходник допускает действие.

Каждый пункт ниже — требование реализации, а не утверждение, что он уже реализован в C++.
Файлы ниже относятся к prompt-modifier-0.2.9-electron-css-vite.

## N01 — TEXT_INPUT, 460 × 300

Источники: components/nodes/TextInputNode.tsx, PromptLibraryToolbar, AddToLibraryPopover, usePromptLibrary, audioConfig, transcribeAudio.

- Plain string value; multiline input, placeholder, debounced update и flush при исполнении/сохранении.
- Prompt library: folders/navigation/select/insert, добавить текущий prompt, empty prompt warning.
- Random word из локализованного wordBank; сохранить исходный способ добавления/разделитель.
- Dictation: выбрать input device, start/stop/cancel, timer, audio meter, active sound indication.
- После stop записанный audio уходит в configured transcription model; результат добавляется по исходной логике, cancel не запускает transcription.
- Disabled/busy, microphone permission/device not available, transcription failure, cleanup при закрытии.
- Output text default; отсутствие обычного input в helper — не добавлять prefix порт фабрики C++.
- Проверки: Unicode/IME, copy/paste, незавершённый debounce при tab switch, audio stop/cancel, library persistence.

## N02 — IMAGE_INPUT, 520 × 920

Источники: ImageInputNode.tsx и весь components/nodes/image-input/, imageUtils, pngMetadata, useCanvasEvents/useNodes.

Payload: image, prompt, mode, cropRect/croppedImage, grid, framesConfig/frameImages, batchConfig/batchFiles, extractedImages, showSlicesDrawer/showControls.

- 5 режимов: full, single, grid, batch, frames; не сводить к загрузке одной картинки.
- Загрузка файла/paste/drop, оригинальные dimensions, thumbnail и full-size asset; PNG prompt extraction.
- Изображение и текстовый prompt имеют разные порты и способы передачи.
- Preview/gallery, copy original, download с metadata, clear, raster editor, AI editor, analyzer/OCR, expand16:9/9:16.
- Single crop: normalized rect, move/resize handles, reset, preview и high-res crop; bounds clamp.
- Grid: rows/cols, outer bounds, selectedCells, editable dividers, custom table layout.
- Border options: enabled, width, inner/all; input commit/clamp отдельно от каждого вводимого символа.
- Include original, asset name, numbered slices, preview drawer и export.
- Frames: add/duplicate/delete/clear/select/name; у каждого frame rect, rows/cols и normalized dividers.
- Frame sub-slices сохраняют globalIndex/frameIndex/subIndex/name/row/col/rect.
- Batch: много исходных файлов, thumbnails/names/dimensions/size; selection prev/next и local hotkeys.
- Batch subMode crop/grid, global/per-image grid settings, apply current to all, reset current/all.
- Batch cropRect/gridConfig у каждой картинки, includeOriginal, folderStructure per_image/flat.
- Async processing/progress/cancel, ZIP и ArchiveFolderModal со структурой результатов.
- Send single crop/grid slices/frames в NOTE создаёт refs с originals и captions, правильным position/cache.
- Open/detach to another node переносит содержимое, метаданные и соответствующие connections.
- Controls can hide без изменения данных.
- Проверки: границы 0..1, nonuniform dividers, пустая selection, tiny cells/border, 100+ assets, cancel midway, ZIP names, copy JSON round-trip, source PNG metadata RU.

## N03 — PROMPT_PROCESSOR, 460 × 410

Источники: PromptProcessorNode.tsx, useGeminiModification/useGeminiAnalysis по фактическим callbacks, processors/textProcessors, geminiService.enhancePrompt.

- Payload: inputPrompt, prompt, safePrompt=true, technicalPrompt=false, model flash/pro или совместимый алиас.
- Connected upstream text display отличается от ручного input; aggregation/readonly/disabled по source.
- Input paste добавляет с запятой к непустому тексту, random word, editable output, copy/save to library.
- Safe и technical toggles, flash/pro labels из global model config, migration старых ID.
- Enhance/busy/disabled; forward chain; tutorial enhance/wait steps.
- В запросе передать все flags и upstream values, не просто concatenated raw strings.
- Output — processed prompt, не inputPrompt.
- Проверки: комбинации flags/models, local vs connected input, request fixture, library save, chain updates.

## N04 — VIDEO_PROMPT_PROCESSOR, 460 × 410

- InputPrompt/prompt, local/connected mode, enhanceVideoPrompt и forward chain.
- Busy/stop-chain/disabled/text output, clipboard и header reset/duplicate.
- Video prompt template из сервиса переносится без пересказа.
- Проверки: direct invocation и processor path дают одинаковую структуру результата.

## N05 — IMAGE_OUTPUT, 520 × 700

Источники: ImageOutputNode.tsx, hooks/gemini/useImageNode.ts, useGeminiGeneration, imageActions, modelConfig.

- Raw image URL/data value совместим с поддерживаемыми legacy JSON value.
- onAddNode default model gemini-2.5-flash-image, autoDownload=true. Runtime resolve configured model отдельно.
- Custom prompt vs upstream override: UI badge и actual source prompt.
- Provider/model choice, aspect ratio, resolution, OpenAI quality/outputFormat/size, unsupported settings UI.
- Generate/stop/execute chain, global busy, batch forming/wait state и node.useBatch/global batch.
- Preview, gallery opening, copy/download original, expand ratio.
- Cache primary image 0, thumbnail state, PNG prompt metadata, history/statistics и auto-download exactly once.
- Проверки: Google/OpenAI request replay, enabled/provider switches, batch result restart, custom prompt priority, format/MIME.

## N06 — VIDEO_OUTPUT, 460 × 680

Источники: VideoOutputNode.tsx, hooks/gemini/useVideoNode.ts, geminiService.generateVideo, modelConfig.

- Model list/config-change refresh, Omni detection and model-dependent controls.
- Omni modes text_to_video/image_to_video/video_edit; не показать неподдерживаемый режим другой модели.
- Ratio source: Omni 16:9/9:16/1:1, другие source варианты 16:9/9:16; resolution 720p/1080p, duration 5s/10s.
- Generate, stop video, execute/stop chain, progress/poll operation, errors.
- Preview with playback, copy URL, MP4 download naming, autoDownload, batch toggle UI по реальной поддержке source.
- Inputs/ref extraction проследить через generation hook/ValueResolver; helper text input не означает отсутствия image/video references.
- Проверки: 3 modes, cancellation при polling, expired URL/download failure, background tab result.

## N07 — PROMPT_ANALYZER, 460 × 1000

- Payload: environment, characters array, action, emotion, style, softPrompt.
- Connected source, analyze request, loading/errors, editable fields и add/update character content по JSX.
- Individual section outputs с точными handle IDs; full aggregation, copy/save fields to library.
- Resizable subsection layout из component drag logic.
- Проверки: empty characters/multiple characters, section updates downstream, soft flag, malformed structured response.

## N08 — CHARACTER_ANALYZER, 460 × 500

- Payload character/clothing, two editable outputs, analyzeCharacter и busy state.
- Upstream текст, field-specific output wiring и header actions.
- Проверки: character и clothing не смешиваются; empty/legacy payload и request schema.

## N09 — CHARACTER_GENERATOR, 520 × 960

Источники: CharacterGeneratorNode.tsx, hooks/gemini/useCharacterNode.ts, generateCharacters/modifyCharacter/updateCharacter*.

- Payload prompt/characters + component settings: number/count, type, style/custom style, language/suffix и detail fields.
- Types simple/anthro/chibi/key_item; styles simple/realistic/3d_cartoon/3d_realistic/2d_animation/anime/comics/custom.
- Sync from connected prompt, translate prompt, generate characters; count step controls and constraints.
- Character accordion, index/name/imagePrompt/fullDescription, appearance/personality/clothing, editable sections.
- Regenerate/clear/delete/copy/save individual, generate/view image, save full result to character catalog.
- Detach character в отдельную ноду с данными и asset refs; display collapse не удаляет content.
- Output character_data точно совпадает с consumer CHARACTER_CARD и sequence concepts.
- Проверки: multi-character export/import, aliases/count constraints, translated sections, per-character generate/retry.

## N10 — CHARACTER_CARD, 520 × 960

Источники: CharacterCardNode.tsx, character-card/*, useNodes, useDerivedMemo, useCharacterNode.

- Array payload; single legacy object нормализуется в array.
- Width при добавлении/вставке cards: count*410 + 110; defaults collapsedHandles=true.
- Card fields: id/name/index/prompt/fullDescription/selectedRatio/thumbnails/isOutput и дополнительные isActive/targetLanguage из рабочих путей.
- 3 ratio slots: 1:1/16:9/9:16, full-size cache characterIndex*10 + ratio index; primary slot characterIndex*10.
- Add/remove/reorder, set output/active, sync from connection; individual copy/paste и full-array paste.
- Paste/drop to exact slot, local crop1:1, AI expand ratios, generate new image, modify prompt/appearance/personality/clothing.
- Prompt from image, raster editor/AI editor, detach card and catalog/CHAR export.
- Outputs image/prompt/appearance/personality/clothing/all_data/primary_data зависят от выбранной карточки/flags.
- Проверки: 1/2/10+ cards, 3 originals на card, switch active/output, insertion/removal remaps, clone/export не теряет high-res.

## N11 — IMAGE_ANALYZER, 460 × 680

- Image drop/paste/file/connected source, preview/copy/clear.
- Payload image/description/softPrompt и сохраняемые component поля prompt.
- Describe image, image-to-text OCR, generate prompt from image и subsequent prompt analysis/chain.
- Editable description/result, save to library, image/text outputs.
- Execution использует full-size, UI preview thumbnail; pass-through image source остаётся тем же.
- Проверки: OCR text/RU/no-text, connected/local, safety flags, request image dimensions, clear connections.

## N12 — IMAGE_EDITOR, 1420 × 920

Источники: ImageEditorNode.tsx, image-editor/*, hooks/gemini/useEditorNode.ts, processors/imageProcessors, useBatchManager.

Полная typed schema/defaults находится в SOURCE_CONTRACTS.md. Ключевые поля: inputs A/B, prompt/output, outpainting, model/ratio/resolution/quality/format/size, pane sizes, sequence flags, framePrompts, outputs/statuses/checks, autoDownload/autoSaveImages/createZip.

- InputImages A и B; slots local/connected, placeholder, reorder, selection, replace, move to B, clear/remove, detach-and-paste.
- Prompt input local/connected; source editing, sync prompts, per-frame prompt select/edit/delete/clear.
- Single edit vs sequence; sequential combination, sequential prompt, sequential editing with prompts — разные режимы.
- SequentialEditingWithPrompts игнорирует A и требует B согласно connection handling; не объединять все refs без структуры.
- Prompt composition и sequence order из useEditorNode; проверить, что следующий frame получает нужный previous result/source.
- Outpainting enable/template с {main_prompt}, target ratio enable/disable, autocrop16:9.
- Provider models/settings, auto-download/auto-save/createZip и persistence.
- Start/stop selected/all, task queue frames, retry/manual refresh, forming batch cancel.
- Output gallery: frame status, checkboxes, previews, copy/save/download, generated dimensions, output->input.
- Raster edit input/output, AI use source, detach output to nodes, send inputs/outputs to NOTE.
- Horizontal/vertical splitters с persisted pane sizes и minima 400/700/330/180 или 450 в соответствующем preview state.
- Output image/full-resolution cache и sequence originals — нельзя перезаписать input cache slot.
- Проверки: все sequence flag combinations, A/B placeholders, cancellation partial results, ZIP, batch restore, stale output after tab switch.

## N13 — IMAGE_SEQUENCE_GENERATOR, 1400 × 920

Источники: ImageSequenceGeneratorNode.tsx, image-sequence/*, hooks/gemini/useSequenceNode.ts.

- Prompt frames/scenes: frameNumber, sceneNumber/title, source prompt/video prompt/context и used characters.
- prompts/images/frameStatuses/currentIndex/selected/checkedFrames и split pane settings.
- Character concepts local/connected, alias/name sorting, prompt/image/fullDescription, add/update/reorder/delete/clear/detach.
- Character prompt combination combine/replace, integration instruction, unlink and concepts mode.
- Style insertion and scene context insertion, collapse/expand/checked contexts, used-character rename.
- Add prompt/add scene/edit/delete source, copy combined/image/video prompts, source virtualization.
- Generate all/selected, stop, frame expand, batch expand, aspect filter scene/all, result dimensions.
- Models/ratio/resolution/default autoCrop169, autoDownload and selected output options from child GenerationControls.
- Gallery checks, download selected, raster edit, source AI editor, detach output/editor, clear text/images/all distinct.
- Persist frame mapping and assets; 16:9 fallback defaults не должны уничтожить исходные ratios.
- Проверки: nonconsecutive frameNumber, multiple scenes/concepts, selected subset, original-resolution export и batch ID mapping.

## N14 — PROMPT_SEQUENCE_EDITOR, 1300 × 920

Источники: PromptSequenceEditorNode.tsx, prompt-sequence/*, modifyPromptSequence и processor path.

- Input prompts_sequence, output all_data; old prompt_data output не добавлять произвольно.
- instruction/sourcePrompts/modifiedPrompts, targetLanguage/model и pane width.
- Scene contexts/source+modified contexts, checked/expanded contexts, styleOverride/style selection, includeVideoPrompts.
- Used characters, alias/name, scene fold state, prompt card selection, checked source frameNumbers.
- Add prompt/scene, edit/delete, up/down/start/end reorder и соответствующие scene grouping.
- Modify selected/all по controls, copy, move one/all modified back to source.
- Import script/sequence file, save to catalog/disk, splitter and virtualization.
- Output сохраняет JSON structure frames/scenes/style/contexts/characters; не только plain prompt array.
- Проверки: modify subset, order across scenes, source/modified context preservation, legacy leftPaneRatio -> width.

## N15 — GEMINI_CHAT, 400 × 640

Источники: GeminiChatNode.tsx, gemini-chat/*, useGeminiConversation.ts.

- messages role/content/images/groundingMetadata, currentInput/style/attachments/model/useSearch/lastPrompt.
- Local text/upstream input, file attachments и clipboard; name/type/data payload.
- Model/style selection, search grounding switch, send/busy, error, history and clear/refresh.
- Personas general/prompt/script/youtube/developer/friend из useGeminiConversation переносить с точными system instructions; смена style/model пересоздаёт provider session согласно source.
- Markdown paragraphs/lists/code/links, code copy, image messages, sources/grounding links.
- Input send key handling и attachment remove, scroll-to-bottom/new messages по source.
- Не считать stored conversation равной live provider session: rebuild context при загрузке.
- Проверки: multiline/code/Unicode/link safety, multi-turn replay, search metadata, attachments, restart.

## N16 — TRANSLATOR, 400 × 640

- targetLanguage default ru, inputText/translatedText/image.
- Upstream/local, paste/clear input, image paste/show/clear.
- OCR сначала извлекает текст; перевод применяет target language; no-text response не заменяет usable input ошибочной строкой.
- Busy, translate, copy, original image cache primary 0 и full-size request.
- Output translated text, UI язык не меняет targetLanguage.
- Проверки: plain text/connected/image OCR, failure between OCR and translation, languages and clipboard.

## N17 — SCRIPT_GENERATOR, 500 × 1000

- prompt/summary/detailedCharacters/scenes/targetLanguage, discriminator script-generator-data в рабочих updates.
- Local/connected prompt, read-only input when connected; language selector and busy-disabled generate.
- Structured output summary/characters descriptions/scenes, exact service prompt/response schema.
- Output downstream script format, catalog save/header/disk actions где они доступны.
- Проверки: empty prompt prevention, Unicode structured result, output to SCRIPT_VIEWER/PROMPT_SEQUENCE_EDITOR.

## N18 — SCRIPT_VIEWER, 500 × 600

- Import/parse multiple supported script JSON formats, unrecognized-format UI.
- Style/summary/characters/scenes/frame prompts/video prompts, folding/selection/editing по child JSX.
- Target language/translate script, output copies and catalog/disk save.
- Outputs full-json/all-image-prompts/all-video-prompts и individual frame/section ports.
- Preserve numbering, entity alias и all metadata used by prompt/image sequences.
- Проверки: legacy variants, partial scripts, no scenes, per-frame values, translate preserves topology and IDs.

## N19 — NOTE, 460 × 660

Источники: NoteNode.tsx, note/*, useNodes, useDerivedMemo.

- Legacy plain text и JSON text/references/activeTab/style/isMinimal.
- Note tab formatting/style controls, reference tab gallery/captions.
- Image refs add/paste/drop/clear/remove/reorder, individual detach, reference editor interaction.
- Shuffle и undo shuffle — отдельная история, не изменить asset association.
- Captions editing, prompt_data input, all_images/all_captions и note/default text output.
- Selecting reference mode меняет доступность обычного output; preserve dynamic handles.
- Copy note-data/refs, multi-ref JSON paste, send editor/slices into references.
- Проверки: caption association after reorder/shuffle, full-size cache reindex, text-only legacy, minimal style/export.

## N20 — REROUTE_DOT, 60 × 40

- Payload type:null или inherited type; компактное особое представление, не normal card.
- Insert into connection, typed pass-through, multiple outputs.
- Remove соединяет incoming source с outgoing targets; отсутствие incoming не создаёт broken edge.
- Проверки: chain of reroutes, cycle, unknown type/imported default handles, cutter и undo.

## N21 — PROMPT_SANITIZER, 460 × 280

- Plain string result, upstream values, sanitize/busy and chain processor.
- Exact sanitization prompt и parse path, editable/copy/export через общие actions.
- Output очищенный text, empty default string.
- Проверки: empty/multisource/Unicode/safety rejection, no automatic request on drag.

## N22 — DATA_READER, 400 × 500

- Специальный generic incoming UI; helper null не является достаточным основанием убрать порт.
- Read current upstream automatically on signature change + manual Read button.
- Payload text/images/image/mediaUrl/mediaType; multiple images, index select, dimensions/aspect/MIME list.
- Video/audio playback, text read-only, empty state.
- Dimension GCD simplification vs decimal aspect label по source.
- Проверки: image array order/placeholders, mixed upstream formats, source updates without explicit button, media.

## N23 — VIDEO_EDITOR, 920 × 640

Источники: VideoEditorNode.tsx и весь video-editor/.

- Timeline currentTime/totalDuration/clips/tracks, zoom pixels per second, selectedClip/scrollLeft.
- Media bin с folders/root/breadcrumbs, create folder/rename/delete, grid/list, panel resize.
- Local uploads/drop: video/image/audio; upstream linked folders video/audio/image/text, сохранение placeholder slots.
- Text input превращается в SVG image с XML escaping и Unicode encoding; в native повторить картинку/clip result без unsafe string assembly.
- Drag media to timeline, layer/track, start/duration/offset, clip trim/move/select/delete и timeline seek/snap по child code.
- Tracks mute/visibility, waveform, video preview/audio sync, zoom and scroll.
- Preview play/pause clock, multi-layer visible media и sound, local key commands when selected.
- Default tracks V2/V1/A1; totalDuration=30, zoom=20 в initial helper.
- В изученном VideoEditorNode нет отдельной реализации кнопки финального MP4 export. Не объявлять полноценный монтажный export существующей функцией. Достижимый output проверить по NodeHandles/ValueResolver; готовый render pipeline — отдельное расширение, если не найден в source.
- Проверки: trim offsets, overlapping tracks, audio sync, lost source/relink path если доступен, persisted local URLs replace temporary blobs.

## N24 — MEDIA_VIEWER, 500 × 340

Источники: MediaViewerNode.tsx, media-viewer/*, BottomMediaPanel.

- File/URL/drop, media src/type/name/currentTime/volume/isPlaying/markers.
- VideoPlayer/AudioPlayer, waveform, analyser/visualizer/dB meter, load metadata and end/error.
- Play/pause/stop/seek/volume, relink, clear and selected-state keyboard handlers.
- Marker id/time/label/color, add/edit/delete/delete-all, save/load JSON and seek.
- M on selected media node добавляет marker, не создаёт новый MEDIA_VIEWER.
- Local/global player synchronization commands use timestamps/seekTarget semantics.
- Output audio/video type from payload; save/download via actual source path.
- Проверки: marker precision/color/time bounds, playback continuity across tab UI changes, node deleted while playing, remote URL error.

## N25 — DATA_PROTECTION, 800 × 600

Важно: достижимый DataProtectionNode сейчас возвращает MiniGamesNode. Это игровой hub, не шифрование файлов и не legacy data-protection engine. Старые data-protection/* классифицировать через reachability.

- 7 игр: Data Defender, Neuro-2048, Neural Snake, Quantum Hopper, Memory Matrix, Cyber Arkanoid, Cyber Tetris.
- Hub categories/cards/description/difficulty и navigate/back.
- Game play/new/resume/pause/end, score/high scores/saved state и keyboard/pointer capture.
- GameAudio presets/effects и user audio settings.
- Incoming text и outgoing text там, где game props используют upstreamText/onOutputText.
- BatchApiBanner и queue status integration во время ожидания.
- Физика/таймеры/input каждого game переносится отдельно; deterministic timestep/replay для проверки.
- Проверки: все 7 запускаются, save/resume/restart, keys не создают ноды канваса во время игры, losing focus pauses/resets input корректно.

## N26 — POSE_CREATOR, 600 × 800

Источники: PoseCreatorNode.tsx, pose-creator/RigLogic.ts.

- 18 joints (nose/neck/shoulders/elbows/wrists/hips/knees/ankles/eyes/ears), bones/colors и normalized coordinates.
- Joint dragging и inverse kinematics для wrists/ankles, constraints and rig reset.
- Ratio/resolution/background reference/image load, render/copy/download.
- AI prompt input/Enter generate, inline Gemini structured joints response; merge координаты по id без утраты names/colors.
- Payload joints/renderedImage/image и extra settings; не путать helper image с фактическим renderedImage.
- Render dimensions/line widths differ preview/export; output image as source expects.
- Проверки: 18 joint IDs, AI partial response/clamp, IK chain, boundary positions, exported aspect/resolution/colors.

## N27 — THREE_D_GENERATOR, 780 × 560

Источники: ThreeDGenerationNode.tsx, tripoService.ts, model-viewer resources/source config.

- Modes image_to_3d/multiview_to_3d, default multiview; single and front/left/back/right slots local/connected/drop.
- Front required in applicable multiview mode; optional prompt and selected view cache.
- ModelVersion, texture, textureQuality/alignment, PBR, quadMesh, faceLimit, modelSeed/textureSeed.
- States idle/uploading/queued/running/success/failed/cancelled, progress/status/error, taskId/result modelUrl/thumbnail/renderedImage.
- Tabs preview3d/rendered/settings; camera controls, autoRotate/wireframe/background и rendering result semantics.
- Native GLB viewer: textured geometry/materials, orbit/pan/zoom/lighting and transparency compared to model-viewer baseline.
- Generate/upload/poll/cancel, download GLB/copy URL; no duplicate remote task after restart.
- Output text/image handles and actual payload resolution: сохранить source behavior, не заменить всё одним GLB path.
- Проверки: missing key/front, multiview order, quality/seeds request fixture, corrupt GLB/missing textures, progress failure/cancel.

## Общий raster editor — ImageEditorModal

Этот модальный редактор используется несколькими нодами; он не равен AI IMAGE_EDITOR ноде.

- Floating move/resize/maximize, position/size persistence, z-order and focus.
- Tools hand/transform/pencil/rectangle/zoom/eyedropper.
- Image rect move/resize with corner handles, flip, fit/fill/reset.
- Canvas ratio/freeAspect/resolution/canvasSize, checkerboard или выбранный background.
- Snapping and zoom at pointer, preview offset, pencil/rectangle mask/drawing color/width, palette/color picker.
- Remove object/remove background/request modification через AI, prompt and busy/error.
- Apply produces imageDataUrl/result asset и обновляет исходную ноду, Cancel не меняет её.
- Source original resolution при сохранении; preview pixel density не становится размером результата.
- Проверки: transform corners, zoomed drawing coordinates, color sample, transparent pixels, aspect/free, apply/cancel, native image dimensions.

## Правило закрытия ноды

Для каждого N01–N27 собрать coverage всех обработчиков из SOURCE_SYMBOLS и child files; anonymous JSX callbacks также обязательны. Минимальная проверка:

1. Default/empty/legacy/error payload и первоначальный размер.
2. Все controls и их visibility/disabled/busy states.
3. Каждый input/output handle, тип, данные и hit rect.
4. Каждый action и его модельный/сервисный/asset эффект.
5. Copy/paste/clone/delete/restore/save/import/export.
6. Tab switch, resize, collapse, docking/detach если разрешено.
7. Background operation/cancel/partial result.
8. Screenshots RU/EN и representative alternate theme/DPI.
9. Performance с множеством таких нод/frames.

Нет основания закрывать ноду лишь потому, что её название присутствует в enum и на канвасе есть прямоугольник с текстом.
