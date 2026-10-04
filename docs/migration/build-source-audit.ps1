param([string]$Root = (Resolve-Path (Join-Path $PSScriptRoot '../..')).Path)
$ErrorActionPreference = 'Stop'
$sourceRoot = Join-Path $Root 'prompt-modifier-0.2.9-electron-css-vite'
$outDir = Join-Path $Root 'docs/migration'
$files = @(Get-ChildItem -LiteralPath $sourceRoot -Recurse -File | Where-Object {
    $_.FullName -notmatch '\\(node_modules|dist|dist-electron|build|\.git)\\' -and
    $_.Extension -in @('.ts','.tsx','.js','.cjs','.css','.html','.json','.md','.svg','.bat','.toml') -and
    $_.Name -notin @('package-lock.json')
} | Sort-Object FullName)
function Findings($lines, $pattern, $kind) {
    for ($i=0; $i -lt $lines.Count; $i++) {
        foreach ($m in [regex]::Matches($lines[$i], $pattern)) {
            [pscustomobject]@{kind=$kind; line=$i+1; value=$m.Groups[1].Value; source=$lines[$i].Trim()}
        }
    }
}
$records = @()
$index = [System.Collections.Generic.List[string]]::new()
$index.Add('# Реестр исходников для переноса')
$index.Add('')
$index.Add('Сгенерирован build-source-audit.ps1. Это статическая инвентаризация, а не результат запуска приложения. Регулярные выражения не заменяют TypeScript AST: динамические ключи, анонимные обработчики и импортированные значения нужно сверять с исходником. Наличие символа не доказывает доступность функции из UI.')
$index.Add('')
$index.Add('| Файл | Строк | Область переноса | SHA-256 |')
$index.Add('|---|---:|---|---|')
$symbols = [System.Collections.Generic.List[string]]::new()
$symbols.Add('# Действия, настройки, события и тексты исходника')
$symbols.Add('')
$symbols.Add('Все записи ниже — обязательные кандидаты в матрицу покрытия. Включить в реализацию достижимые из приложения действия; неиспользуемые символы пометить с доказательством. Не отмечать запись выполненной только по совпадению названия. Source-line сохраняет литералы, параметры и выражения для сверки.')
$symbols.Add('')
foreach ($file in $files) {
    $rel = $file.FullName.Substring($sourceRoot.Length+1).Replace('\','/')
    $lines = @(Get-Content -LiteralPath $file.FullName -Encoding UTF8)
    $found = @(
        Findings $lines '(?:export\s+)?(?:const|function|class)\s+([A-Za-z_]\w*)' 'symbol'
        Findings $lines '(?:interface|type|enum)\s+([A-Za-z_]\w*)' 'type'
        Findings $lines '\b(?:t|getTranslation)\(\s*[''"]([^''"]+)[''"]' 'translation'
        Findings $lines '(?:localStorage|sessionStorage)\.(?:getItem|setItem|removeItem)\(\s*[''"]([^''"]+)[''"]' 'storage-literal'
        Findings $lines '\b(?:STORAGE_KEY\w*|LOCAL_STORAGE\w*|DB_NAME|STORE_NAME|SESSION_\w+)\s*=\s*[''"]([^''"]+)[''"]' 'storage-constant'
        Findings $lines '(?:addEventListener|removeEventListener|CustomEvent|ipcMain\.handle|ipcMain\.on|ipcRenderer\.invoke|ipcRenderer\.send)\(\s*[''"]([^''"]+)[''"]' 'event'
        Findings $lines '\b(on[A-Z]\w*)\s*=\s*\{' 'jsx-handler'
        Findings $lines '\b(?:fromHandleId|toHandleId|handleId|data-handle-id)\s*[:=]\s*[''"]([^''"]*)[''"]' 'handle-literal'
    )
    $area = switch -Regex ($rel) {
        '^components/nodes/' {'NODES'; break}
        '^components/settings/' {'SETTINGS'; break}
        '^components/cursors/' {'VISUAL'; break}
        '^components/' {'UI'; break}
        '^hooks/interactions/' {'INPUT'; break}
        '^hooks/gemini/' {'EXECUTION'; break}
        '^hooks/' {'STATE'; break}
        '^services/processors/' {'GRAPH'; break}
        '^services/' {'SERVICES'; break}
        '^locales/|^localization' {'I18N'; break}
        '^electron/' {'WINDOWS'; break}
        '^utils/' {'UTILITIES'; break}
        '^contexts/' {'STATE'; break}
        default {'RESOURCES/BOOTSTRAP'}
    }
    $hash = (Get-FileHash -LiteralPath $file.FullName -Algorithm SHA256).Hash.ToLowerInvariant()
    $records += [pscustomobject]@{path=$rel; lines=$lines.Count; sha256=$hash; area=$area; findings=@($found)}
    $index.Add('| ['+$rel+'](../../prompt-modifier-0.2.9-electron-css-vite/'+$rel+') | '+$lines.Count+' | '+$area+' | '+$hash+' |')
    if ($found.Count -gt 0 -and $rel -notmatch '^locales/') {
        $symbols.Add('## '+$rel)
        $symbols.Add('')
        $symbols.Add('| Вид | Строка | Имя / значение | Исходная строка |')
        $symbols.Add('|---|---:|---|---|')
        foreach($f in $found) {
            $safe = $f.source.Replace('|','&#124;').Replace([string][char]96,'&#96;')
            $symbols.Add('| '+$f.kind+' | '+$f.line+' | '+$f.value.Replace('|','&#124;')+' | '+$safe+' |')
        }
        $symbols.Add('')
    }
}
$nativeFiles = @(Get-ChildItem -LiteralPath (Join-Path $Root 'src') -Recurse -File | Where-Object Extension -in @('.h','.cpp'))
$native = @($nativeFiles | ForEach-Object {
    [pscustomobject]@{path=$_.FullName.Substring($Root.Length+1).Replace('\','/'); lines=@(Get-Content -LiteralPath $_.FullName).Count; sha256=(Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash.ToLowerInvariant()}
})
$payload = [pscustomobject]@{sourceDirectory='prompt-modifier-0.2.9-electron-css-vite'; analysis='static-regex-inventory'; files=$records; nativeFiles=$native}
$resourceManifest = @(Get-ChildItem -LiteralPath $sourceRoot -Recurse -File | Where-Object {
    $_.FullName -notmatch '\\(node_modules|dist|dist-electron|build|\.git)\\' -and
    ($_.Extension -in @('.png','.jpg','.jpeg','.webp','.gif','.ico','.icns','.ttf','.otf','.woff','.woff2','.wav','.mp3','.mp4','.glb','.gltf') -or
     $_.Name -in @('package-lock.json','bun.lock','package.json','License.md'))
} | Sort-Object FullName | ForEach-Object {
    [pscustomobject]@{path=$_.FullName.Substring($sourceRoot.Length+1).Replace('\','/'); bytes=$_.Length; sha256=(Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash.ToLowerInvariant()}
})
$resourceManifest | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath (Join-Path $outDir 'resource-manifest.json') -Encoding UTF8
$payload | ConvertTo-Json -Depth 9 | Set-Content -LiteralPath (Join-Path $outDir 'source-audit.json') -Encoding UTF8
$index | Set-Content -LiteralPath (Join-Path $outDir 'SOURCE_INDEX.md') -Encoding UTF8
$symbols | Set-Content -LiteralPath (Join-Path $outDir 'SOURCE_SYMBOLS.md') -Encoding UTF8
$contracts = [System.Collections.Generic.List[string]]::new()
$contracts.Add('# Снимок контрактов React 0.2.9')
$contracts.Add('')
$contracts.Add('Точные исходные определения для переноса схем, значений по умолчанию, портов, горячих клавиш и нормализации. Это исходный код, а не уже реализованные C++ контракты. При конфликте helper и JSX проследить достижимый путь и добавить регрессионный сценарий. Не копировать React runtime в native.')
$contracts.Add('')
$fence = ([string][char]96)*3
$contractFiles = @('types.ts','localization.ts','utils/nodeUtils.ts','hooks/interactions/useHotkeys.ts','components/nodes/image-input/types.ts','components/nodes/image-editor/types.ts','components/nodes/video-editor/types.ts','components/nodes/media-viewer/types.ts','components/nodes/character-card/types.ts','components/nodes/gemini-chat/types.ts','components/nodes/pose-creator/RigLogic.ts','components/nodes/mini-games/types.ts','components/nodes/prompt-sequence/Constants.ts','components/nodes/image-sequence/Constants.ts','components/settings/appearance/panelAnimationDefinitions.ts','components/settings/appearance/connectionAnimationDefinitions.ts','services/processors/types.ts','services/processors/index.ts','services/modelConfig.ts','services/audioConfig.ts','electron/preload.js')
foreach($rel in $contractFiles) {
    $contracts.Add('## '+$rel)
    $contracts.Add('')
    $contracts.Add($fence+'typescript')
    $contracts.Add((Get-Content -LiteralPath (Join-Path $sourceRoot $rel) -Raw -Encoding UTF8).TrimEnd())
    $contracts.Add($fence)
    $contracts.Add('')
}
foreach($spec in @(
    @{path='hooks/useEntityActions.ts';start=258;end=323},
    @{path='hooks/useGlobalState.ts';start=189;end=514},
    @{path='components/nodes/ThreeDGenerationNode.tsx';start=15;end=72}
)) {
    $all = @(Get-Content -LiteralPath (Join-Path $sourceRoot $spec.path) -Encoding UTF8)
    $contracts.Add('## '+$spec.path+' — строки '+$spec.start+'–'+$spec.end)
    $contracts.Add('')
    $contracts.Add($fence+'typescript')
    $contracts.Add(($all[($spec.start-1)..($spec.end-1)] -join [Environment]::NewLine))
    $contracts.Add($fence)
    $contracts.Add('')
}
$contracts | Set-Content -LiteralPath (Join-Path $outDir 'SOURCE_CONTRACTS.md') -Encoding UTF8
Write-Output ('React/source files: '+$records.Count+'; source lines: '+(($records | Measure-Object lines -Sum).Sum)+'; native files: '+$native.Count+'; findings: '+(($records | ForEach-Object {$_.findings.Count} | Measure-Object -Sum).Sum))
