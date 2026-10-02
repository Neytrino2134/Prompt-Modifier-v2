$ErrorActionPreference = "Stop"

Write-Host "Creating standalone distribution package for PromptModifier2 v0.1.0..." -ForegroundColor Cyan

$distDir = "dist\PromptModifier2-v0.1.0-Win64"
if (Test-Path "dist") {
    Remove-Item "dist" -Recurse -Force
}

New-Item -ItemType Directory -Path $distDir -Force | Out-Null

Write-Host "Copying Release binaries and DLLs..." -ForegroundColor Green
Copy-Item "build\Release\*" -Destination $distDir -Recurse -Force

# Remove unnecessary build artifacts if any (.pdb, .lib, .exp)
Get-ChildItem -Path $distDir -Include *.pdb, *.lib, *.exp, *.obj, *.ilk -Recurse | Remove-Item -Force

$zipPath = "dist\PromptModifier2-v0.1.0-Win64.zip"
Write-Host "Compressing to $zipPath..." -ForegroundColor Green
Compress-Archive -Path "$distDir\*" -DestinationPath $zipPath -Force

Write-Host "Package successfully created: $zipPath" -ForegroundColor Cyan
Get-Item $zipPath | Select-Object Name, Length, LastWriteTime
