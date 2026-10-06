param([string]$BuildDirectory = 'build-jump', [switch]$Test, [switch]$Clean)
# Keep the default output aligned with build.bat and run.bat.
$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path $PSScriptRoot -Parent
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$instances = & $vswhere -all -products '*' -format json | ConvertFrom-Json
$compilerRoot = $null
foreach ($instance in ($instances | Sort-Object installationVersion -Descending)) {
    $candidate = Get-ChildItem (Join-Path $instance.installationPath 'VC\Tools\MSVC') -Directory -ErrorAction SilentlyContinue |
        Sort-Object Name -Descending | Where-Object { Test-Path (Join-Path $_.FullName 'bin\Hostx64\x64\cl.exe') } | Select-Object -First 1
    if ($candidate) { $compilerRoot = $candidate.FullName; break }
}
if (!$compilerRoot) { throw 'MSVC x64 compiler was not found.' }
$sdkRoot = "${env:ProgramFiles(x86)}\Windows Kits\10"
$sdkVersion = Get-ChildItem "$sdkRoot\Include" -Directory | Sort-Object Name -Descending | Select-Object -First 1 -ExpandProperty Name
if (!$sdkVersion) { throw 'Windows SDK was not found.' }
$savedPath = $env:PATH; $savedInclude = $env:INCLUDE; $savedLib = $env:LIB
$savedLanguage = $env:VSLANG
$savedConsoleEncoding = [Console]::OutputEncoding
$savedVcInstall = $env:VCINSTALLDIR
try {
    [Console]::OutputEncoding = [Text.UTF8Encoding]::new($false)
    $env:VSLANG = '1033'
    $env:VCINSTALLDIR = (Get-Item $compilerRoot).Parent.Parent.Parent.FullName + '\'
    $env:PATH = "$compilerRoot\bin\Hostx64\x64;$sdkRoot\bin\$sdkVersion\x64;D:\Qt\6.8.2\msvc2022_64\bin;$savedPath"
    $env:INCLUDE = "$compilerRoot\include;$sdkRoot\Include\$sdkVersion\ucrt;$sdkRoot\Include\$sdkVersion\shared;$sdkRoot\Include\$sdkVersion\um;$sdkRoot\Include\$sdkVersion\winrt"
    $env:LIB = "$compilerRoot\lib\x64;$sdkRoot\Lib\$sdkVersion\ucrt\x64;$sdkRoot\Lib\$sdkVersion\um\x64"
    $buildRoot = Join-Path $projectRoot $BuildDirectory
    New-Item -ItemType Directory -Path $buildRoot -Force | Out-Null
    $probeHeader = Join-Path $buildRoot 'toolchain-probe.h'
    $probeSource = Join-Path $buildRoot 'toolchain-probe.cpp'
    [IO.File]::WriteAllText($probeHeader, '')
    [IO.File]::WriteAllText($probeSource, '#include "toolchain-probe.h"')
    # Windows PowerShell 5 treats native stderr (including ordinary compiler messages)
    # as ErrorRecords. Native failures below are checked using their exit codes.
    $ErrorActionPreference = 'Continue'
    $probeOutput = & cl /nologo /showIncludes /EP /utf-8 $probeSource 2>&1 | Out-String
    if ($LASTEXITCODE) { throw 'MSVC dependency probe failed.' }
    $prefix = [regex]::Match($probeOutput, '(?m)^(.+?:\s+.+?:\s+)(?=[A-Za-z]:\\)').Groups[1].Value
    if (!$prefix) { throw 'Could not determine MSVC include output prefix.' }
    $rulesPath = Join-Path $buildRoot 'CMakeFiles\rules.ninja'
    if (Test-Path $rulesPath) {
        $oldPrefix = [regex]::Match([IO.File]::ReadAllText($rulesPath), '(?m)^msvc_deps_prefix = (.*)$').Groups[1].Value.Trim()
        if ($oldPrefix -ne $prefix.Trim()) {
            Write-Host 'Compiler include prefix changed; rebuilding all objects to restore header dependencies.'
            $Clean = $true
        }
    }
    & cmake -S $projectRoot -B $buildRoot -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=D:/Qt/6.8.2/msvc2022_64 "-DPM_MSVC_SHOWINCLUDES_PREFIX=$prefix"
    if ($LASTEXITCODE) { throw 'CMake configure failed.' }
    $buildArguments = @('--build', $buildRoot, '--parallel', '4')
    if ($Clean) { $buildArguments += '--clean-first' }
    & cmake @buildArguments
    if ($LASTEXITCODE) { throw 'Build failed.' }
    if ($Test) {
        & ctest --test-dir (Join-Path $projectRoot $BuildDirectory) --output-on-failure
        if ($LASTEXITCODE) { throw 'Tests failed.' }
    }
} finally {
    $ErrorActionPreference = 'Stop'
    $env:PATH = $savedPath; $env:INCLUDE = $savedInclude; $env:LIB = $savedLib
    $env:VSLANG = $savedLanguage; $env:VCINSTALLDIR = $savedVcInstall
    [Console]::OutputEncoding = $savedConsoleEncoding
}
