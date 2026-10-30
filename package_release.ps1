param([string]$BuildDirectory = 'build-jump', [string]$IsccPath = "$PSScriptRoot/.build-tools/inno/ISCC.exe")
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$version = [regex]::Match((Get-Content "$root/CMakeLists.txt" -Raw), 'project\(PromptModifier2 VERSION ([\d.]+)').Groups[1].Value
if (!$version) { throw 'Cannot read application version.' }
$build = (Resolve-Path (Join-Path $root $BuildDirectory)).Path
if (!(Test-Path "$build/PromptModifier2.exe")) { throw 'Build PromptModifier2 first.' }
if (!(Test-Path $IsccPath)) { throw 'Set -IsccPath to Inno Setup 6 ISCC.exe.' }
$stage = Join-Path $root ("dist/installer-stage-" + $version + '-' + (Get-Date -Format 'yyyyMMdd-HHmmss'))
New-Item -ItemType Directory -Path $stage -Force | Out-Null
Copy-Item "$build/PromptModifier2.exe" $stage
if (!(Test-Path "$build/PromptModifierImageViewer.exe")) { throw 'Build PromptModifierImageViewer first.' }
Copy-Item "$build/PromptModifierImageViewer.exe" $stage
if (!(Test-Path "$build/PromptModifierClipboardHub.exe")) { throw 'Build PromptModifierClipboardHub first.' }
Copy-Item "$build/PromptModifierClipboardHub.exe" $stage
foreach ($name in @('Qt6Core','Qt6Gui','Qt6Widgets','Qt6Network','Qt6Svg','Qt6Multimedia','Qt6MultimediaWidgets')) { Copy-Item "$build/$name.dll" $stage }
foreach ($pattern in @('avcodec-*.dll','avformat-*.dll','avutil-*.dll','swresample-*.dll','swscale-*.dll','D3Dcompiler_47.dll','dxcompiler.dll','dxil.dll')) {
    Get-ChildItem "$build/$pattern" | Copy-Item -Destination $stage
}
foreach ($folder in @('platforms','imageformats','iconengines','styles','tls','networkinformation','multimedia')) {
    New-Item -ItemType Directory "$stage/$folder" -Force | Out-Null
    Get-ChildItem "$build/$folder" -Filter '*.dll' | Where-Object { !($_.BaseName.EndsWith('d') -and (Test-Path (Join-Path $_.DirectoryName ($_.BaseName.Substring(0, $_.BaseName.Length - 1) + '.dll')))) } | Copy-Item -Destination "$stage/$folder"
}
$vswhere = "${env:ProgramFiles(x86)}/Microsoft Visual Studio/Installer/vswhere.exe"
$vs = & $vswhere -latest -products '*' -property installationPath
$crt = Get-ChildItem "$vs/VC/Redist/MSVC/*/x64/Microsoft.VC*.CRT" -Directory | Sort-Object FullName -Descending | Select-Object -First 1
if (!$crt) { throw 'MSVC x64 redistributable CRT directory not found.' }
Copy-Item "$($crt.FullName)/*.dll" $stage
Set-Content "$stage/qt.conf" "[Paths]`nPrefix=.`nPlugins=." -Encoding ascii
Copy-Item "$root/resources/icon.ico" "$stage/app.ico"
foreach ($required in @('platforms/qwindows.dll','multimedia/ffmpegmediaplugin.dll','tls/qschannelbackend.dll','msvcp140.dll','vcruntime140.dll')) {
    if (!(Test-Path "$stage/$required")) { throw "Missing runtime: $required" }
}
& $IsccPath "/DAppVersion=$version" "/DSourceDir=$stage" "/DOutputDir=$root/dist" "$root/tools/installer/PromptModifier2.iss"
if ($LASTEXITCODE) { throw 'Installer compilation failed.' }
$output = "$root/dist/PromptModifier2-Setup-$version-x64.exe"
Get-Item $output | Select-Object FullName, Length, LastWriteTime
Get-FileHash $output -Algorithm SHA256
