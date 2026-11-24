# Packs and signs the sparse package for the Windows 11 Explorer menu item
# "Вставить как файл" (AppxManifest.xml next to this script).
#   -OutDir  build folder with PromptModifierClipboardHub.exe; gets
#            PromptModifierExplorerMenu.msix and PromptModifierExplorerMenu.cer
# Signing uses a local self-signed certificate "CN=PromptModifier Dev" kept in
# Cert:\CurrentUser\My (created on first run; the private key never leaves the store).
# Windows installs the package only when that certificate is trusted machine-wide, once, as admin:
#   Import-Certificate -FilePath <OutDir>\PromptModifierExplorerMenu.cer -CertStoreLocation Cert:\LocalMachine\TrustedPeople
param([Parameter(Mandatory)][string]$OutDir,[string]$Makeappx,[string]$Signtool)
$ErrorActionPreference='Stop'
$subject='CN=PromptModifier Dev'
$stage=Join-Path $OutDir 'ExplorerMenuPackage'
$msix=Join-Path $OutDir 'PromptModifierExplorerMenu.msix'
$cer=Join-Path $OutDir 'PromptModifierExplorerMenu.cer'

if(Test-Path $stage){Remove-Item -Recurse -Force $stage}
New-Item -ItemType Directory -Force (Join-Path $stage 'Assets') | Out-Null
Copy-Item (Join-Path $PSScriptRoot 'AppxManifest.xml') $stage
Copy-Item (Join-Path $PSScriptRoot 'Assets\*.png') (Join-Path $stage 'Assets')

& $Makeappx pack /o /nv /d $stage /p $msix | Out-Null
if($LASTEXITCODE){throw "makeappx failed ($LASTEXITCODE)"}

$cert=Get-ChildItem Cert:\CurrentUser\My | Where-Object {$_.Subject -eq $subject -and $_.HasPrivateKey -and $_.NotAfter -gt (Get-Date)} | Sort-Object NotAfter -Descending | Select-Object -First 1
if(-not $cert){
    $cert=New-SelfSignedCertificate -Type Custom -Subject $subject -KeyUsage DigitalSignature -FriendlyName 'PromptModifier Dev (Explorer menu package)' `
        -CertStoreLocation Cert:\CurrentUser\My -NotAfter (Get-Date).AddYears(5) `
        -TextExtension @('2.5.29.37={text}1.3.6.1.5.5.7.3.3','2.5.29.19={text}')
}
Export-Certificate -Cert $cert -FilePath $cer | Out-Null
& $Signtool sign /q /fd SHA256 /sha1 $cert.Thumbprint /s My $msix
if($LASTEXITCODE){throw "signtool failed ($LASTEXITCODE)"}
