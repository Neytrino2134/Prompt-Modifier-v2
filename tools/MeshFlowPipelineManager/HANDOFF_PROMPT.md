# Промпт для нового чата: MeshFlow Pipeline Manager + FAB Publisher Assistant

Ты продолжаешь работу над производственным конвейером ассет-паков для Fab (Epic): Blender → Unreal/UEFN → Package Builder → Media Gallery → Listing Editor → Marketplace Publishing. Отвечай по-русски, коротко, всегда говори, что не проверено. Коммить после каждого законченного блока и сообщай хэш.

## Проекты и пути

| Что | Путь |
|---|---|
| MeshFlow Pipeline Manager (Qt 6.8 C++) | `D:\Projects\Prompt-Modifier-v2\tools\MeshFlowPipelineManager` (репо PM2, ветка `codex/operation-jump`) |
| FAB Publisher Assistant (Chrome MV3 + Node bridge) | `D:\Projects\Fab-Publisher-Assistant-Chrome` |
| Unreal-плагин AssetPackPipeline | исходники `D:\Projects\FAB-Asset-Pack-Pipeline`, установлен в `D:\UnrealProjects\FAB_Projects_5_8` |
| UEFN-хаб (временный, очищается перед каждым паком) | `D:\Documents\Fortnite Projects\MeshFlow_AssetPack\MeshFlow_AssetPack.uefnproject` |
| Паки | `D:\Work\3D Stocks\3D Asset Packs\!FinalAssetPacks\<NN_Name>` (`!Blend`, `!Unreal\FBX|GLB|GLTF`, `!Unreal\FinalProject`, `!ZBrush\ZTL`, `!Renders`, `Output`, `MediaGallery\FAB`, `Marketplace`) |
| Пресеты листингов | `D:\Documents\MeshFlow\FabPresets\<pack>\latest.json`, `history\`, `meta.json`, `index.json` |
| Media Gallery (Photoshop) | `D:\Work\3D Stocks\MeshFlow Store\Branding\FAB Media Gallery` (`TempAssets\!Renders`, `!UnrealRenders`, `FAB_Media_Gallery-assets`) |
| Инструкции агенту MeshFlow | `tools\MeshFlowPipelineManager\AGENTS.md` — прочитай первым |

В этом же репо работают другие сессии: коммить только свои файлы, чужие незакоммиченные строки не трогай (`git add` по файлам; при смешанных правках — индекс через `hash-object`/`update-index`), никогда stash/reset/switch.

## Сборка и тесты

- MeshFlow: перед сборкой закрыть `MeshFlowPipelineManager` (Stop-Process), затем
  `cmd /c "call C:\BuildTools2022\VC\Auxiliary\Build\vcvars64.bat >nul 2>nul && .build-tools\python\cmake\data\bin\cmake.exe --build build-jump --target MeshFlowPipelineManager MeshFlowTests"`
  (из `D:\Projects\Prompt-Modifier-v2`). Тесты: `$env:PATH="D:\Qt\6.8.2\msvc2022_64\bin;$env:PATH"; build-jump\MeshFlowTests.exe -o "$env:TEMP\mft.txt,txt"`. Запуск: `Start-Process build-jump\MeshFlowPipelineManager.exe -WorkingDirectory build-jump`.
- Git: `C:\pinokio\bin\miniforge\Library\cmd\git.exe`. Сообщение коммита — в файл UTF-8 без BOM, `git commit -F`, в конце `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`.
- Расширение: `npm run build`, `npx tsc --noEmit -p .`, `npx playwright test`. После каждой правки пользователь перезагружает расширение на `chrome://extensions` (новый браузер — Chrome for Developers, «Browser 1» в Claude in Chrome).
- Мост расширения: порт **47821** (по умолчанию), токен в `bridge\.bridge-token` — не выводить его в чат, не вводить в поля. Перезапуск: `Start-Process cmd.exe -ArgumentList '/c','npm run bridge > "%TEMP%\fpa-bridge.log" 2>&1' -WorkingDirectory D:\Projects\Fab-Publisher-Assistant-Chrome -WindowStyle Hidden`.
- Исходники не переписывать через PowerShell Get-Content/Set-Content — только Edit/Write.

## Как управлять MeshFlow (smoke mode — главное правило)

Никогда не кликать по UI MeshFlow. Все функции вызываются через ядро:

```
build-jump\MeshFlowPipelineManager.exe --agent-request <request.json>
```
```json
{"tool":"market.fill_formats","arguments":{},"granted_roots":["D:/.../03_Small_Desert_Rock_Red"],"approved":false,"result_path":"C:/.../result.json"}
```
Запускать `Start-Process ... -Wait`, затем читать `result_path` (`state` done/failed/cancelled, `data`, `error`) и stderr-лог. Если окно MeshFlow открыто, задание выполняется в его ядре (видно в панели Tasks внизу, в AI Assistant → Tool calls), иначе — headless. Файлы заданий: `%LOCALAPPDATA%\MeshFlow\MeshFlowPipelineManager\AgentJobs\<jobId>.json`. `"tool":"meshflow.list_tools"` — список всех инструментов со схемами. Подтверждения для агента отключены (Settings → AI Agent Control); `market.submit_for_review` требует `approved:true` и запускается **только по прямой просьбе пользователя**. Пути должны лежать в `granted_roots`. Ядро выполняет 2 задания параллельно (остальные в очереди); два `market.*` одновременно не запускать (одна вкладка Fab), UE и UEFN не параллельно (один хост UE 5.8).

Основные инструменты:
- Unreal: `unreal.readiness`, `unreal.plan`, `unreal.run_ue`, `unreal.run_uefn` (UEFN должен быть открыт на порту 8001 с хабом; иначе падает с понятной ошибкой), `unreal.list_exports`. UE 5.8 MCP — порт 8008.
- Package Builder: `package.scan_project`, `package.build_archives` (передавай `name_prefix:"Pack"`, `overwrite_existing:true`; без префикса имена будут без `Pack_`), `package.validate_archives`.
- Media Gallery: `media.inspect_pack`, `media.copy_assets` (рендеры + `MeshInfo_FBX.json`/`ProjectInfoUE.json` в `FAB_Media_Gallery-assets` для Photoshop), `media.collect_results`.
- Listing Editor: `listing.facts` (цифры из Output, LOD-пресет), `listing.get`, `listing.create`, `listing.template`, `listing.validate`, `listing.save` (пишет пресет и `Marketplace\FabListing.json`).
- Marketplace: `market.bridge_status`, `market.create_listing`, `market.fill_info`, `market.upload_media` (`kind` thumbnail|gallery|model, `replace:true` — заменить превью / удалить всю галерею и залить заново; после галереи сам добавляет один GLB как 3D-превью, отключается `model:false`), `market.add_format` (`step` format_ue…format_gltf), `market.replace_format_file`, `market.import_reports` (обязательно с `pack_root`), `market.fill_formats`, `market.validate_listing`, `market.upload_state`.
- Перед любой записью на Fab проверить `market.bridge_status`: открыт листинг нужного пака (`requirePackListing` в market.* делает это сам).

## Архитектура (кратко)

- MeshFlow: `core\` — ToolRegistry/ToolDispatcher (CallOptions approved/grantedRoots, auto-approve агентов, 2 потока), AgentJobs (job.submit/job.cancel по QLocalSocket, канал MeshFlowIpc). `modules\` — PackageBuilder, BlenderProcessing, UnrealIntegration, MediaGallery, Marketplace (FabPublisher, ListingPresets, ListingEditor). `ui\` — страницы, TaskPanel (низ окна), ListingEditorPage, WheelGuard (колесо не меняет поля без фокуса).
- FAB Publisher Assistant: панель (`src\ui`), content-скрипт Fab (`src\adapters\fab*.ts`), конвертер отчётов (`src\shared\report-converter.ts`: ProjectInfo/MeshInfo → поля Included formats, LOD-пресеты, Collision type), мост `bridge\` (HTTP → WebSocket → панель → вкладка Fab).
- Отчёты: MeshInfo schema 2 (`meshflow_lod_preset`, `lod_count`, `lod_indices`, `statistics_by_role.LODn`); ProjectInfoUE/UEFN (`geometry.lods`, `meshes[].lod_settings.preset`, `representations.LOW_LOD.by_lod`). Fab «LODs» = число уровней с LOD0 (Standard: 5 = LOD0–LOD4). Collision type пайплайна — Auto-generated (convex hulls).

## Решения и уроки

- UEFN экспорт — FBX (GLB в ~6 раз медленнее: двойной импорт во временную папку).
- LOD-стандарт MeshFlow (Smart LODs в AI Retopo Toolkit): Simple 1500…, Standard 3000/1500/750/350/150 (5 LOD), Detailed, Complex. Все форматы пака должны показывать одно число LOD; расширение и `listing.facts` предупреждают о расхождении.
- Fab: теги — одно слово; Upload images принимает ≤20 файлов за раз (галерея ≤24); удалять картинки галереи медленно (автосохранение возвращает удалённые); GLTF/GLB/USDZ — только выбор источника GLB, ждать конвертацию не нужно.
- Не трогать окна/поля без фокуса колесом мыши (так однажды сбился порт UEFN 8001 → 7996).

## Состояние паков (на 26.11.2026)

- **01_Desert_Rocks** — листинг `9a0d81b2-594a-477d-9621-bf8199e9436c`; UE и UEFN Source заменены, поля заполнены; на ревью не отправлен.
- **02_Desert_Rocks_Red** — листинг `17eada4f-4e6d-46cd-9836-aac2fd173504`; UE и UEFN (FBX) заменены 25.11, описание с правками ревьюеров залито; не отправлен.
- **03_Small_Desert_Rock_Red** — листинг `0c6ed62c-13ec-47d2-8887-700ace5468a3`. Переэкспорт под LOD-пресет Standard готов (UE `…_Unreal_2026-11-26_10-13-53`, UEFN `…_UEFN_2026-11-26_10-15-44`), Output пересобран (5 LOD, standard). Превью и галерея (23/24) заменены. **Осталось**: обновить описание (было «6 LODs (LOD0–LOD5)», «LOD0 6,000» → 5 LODs (LOD0–LOD4), LOD0 3,000; пользователь менял название прямо на Fab — сначала Detect Open Listing/`listing.get`), заменить архивы всех форматов на Fab (`market.replace_format_file`), `market.import_reports` + `market.fill_formats`, проверить страницу. Не отправлять на ревью без просьбы.

## Открытые вопросы / идеи

- `package.build_archives` через агента не берёт сохранённые настройки имени страницы — передавать `name_prefix` явно (или доработать).
- FBX: поле Fab «Triangles» берёт только чисто треугольные грани (~102), т.к. FBX хранит квады — решить, нужно ли полное число.
- UEFN-отчёт не пишет `lod_settings.preset` (доработка плагина).
- `MeshInfo_BlendGenerated.json` отсутствует в `!Blend` пака 03.
- Очереди по ресурсам в ядре (Fab / UE / Blender) вместо общего лимита 2 потока.
