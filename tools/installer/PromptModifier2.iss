#ifndef AppVersion
  #error AppVersion is required
#endif
[Setup]
AppId={{A5940E66-E2BD-4B67-928B-26C9098CF022}
AppName=Prompt Modifier 2
AppVersion={#AppVersion}
AppPublisher=Prompt Modifier
DefaultDirName={localappdata}\Programs\Prompt Modifier 2
DefaultGroupName=Prompt Modifier 2
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
OutputDir={#OutputDir}
OutputBaseFilename=PromptModifier2-Setup-{#AppVersion}-x64
SetupIconFile={#SourceDir}\app.ico
UninstallDisplayIcon={app}\PromptModifier2.exe
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
DisableProgramGroupPage=yes
CloseApplications=yes
RestartApplications=no

[Languages]
Name: "russian"; MessagesFile: "compiler:Languages\Russian.isl"
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"

[Files]
Source: "{#SourceDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\Prompt Modifier 2"; Filename: "{app}\PromptModifier2.exe"; WorkingDir: "{app}"
Name: "{autodesktop}\Prompt Modifier 2"; Filename: "{app}\PromptModifier2.exe"; WorkingDir: "{app}"; Tasks: desktopicon

[Run]
Filename: "{app}\PromptModifier2.exe"; Description: "{cm:LaunchProgram,Prompt Modifier 2}"; Flags: nowait postinstall skipifsilent
