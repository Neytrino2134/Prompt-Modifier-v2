$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$baseline = Get-Content (Join-Path $projectRoot 'docs\migration\source-baseline.json') -Raw | ConvertFrom-Json
$referenceRoot = Join-Path $projectRoot $baseline.referenceDirectory
$mismatches = @()
$count = 0
foreach ($entry in @($baseline.sourceFiles) + @($baseline.resources)) {
    $path = Join-Path $referenceRoot $entry.path
    if (!(Test-Path -LiteralPath $path -PathType Leaf)) { $mismatches += "Missing: $($entry.path)"; continue }
    $hash = (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash.ToLowerInvariant()
    if ($hash -ne $entry.sha256) { $mismatches += "Changed: $($entry.path)" }
    $count++
}
if ($mismatches.Count) { $mismatches | Write-Output; throw 'Reference source differs from the frozen migration baseline.' }
Write-Output "PASS: $count reference source/resource hash checks. Native files are expected to change during migration."
