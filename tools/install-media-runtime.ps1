param([string]$SevenZip=(Get-Command 7z -ErrorAction SilentlyContinue).Source)
$ErrorActionPreference='Stop'
if(!$SevenZip){throw 'Pass -SevenZip with the path to 7z.exe'}
$root=Split-Path $PSScriptRoot -Parent
$destination=Join-Path $root '.deps/qt-multimedia'
New-Item -ItemType Directory -Force $destination | Out-Null
$url='https://download.qt.io/online/qtsdkrepository/windows_x86/desktop/qt6_682/qt6_682/qt.qt6.682.addons.qtmultimedia.win64_msvc2022_64/6.8.2-0-202501260838qtmultimedia-Windows-Windows_11_23H2-MSVC2022-Windows-Windows_11_23H2-X86_64.7z'
$archive=Join-Path $destination 'module.7z'
Invoke-WebRequest $url -UseBasicParsing -OutFile $archive
$raw=(Invoke-WebRequest ($url+'.sha1') -UseBasicParsing).Content
$checksum=if($raw -is [byte[]]){[Text.Encoding]::UTF8.GetString($raw)}else{[string]$raw}
if((Get-FileHash $archive -Algorithm SHA1).Hash -ne $checksum.Trim().Split(' ')[0]){throw 'Qt Multimedia archive checksum mismatch'}
& $SevenZip x $archive ('-o'+(Join-Path $destination 'sdk')) -y
if($LASTEXITCODE){throw 'Qt Multimedia extraction failed'}
