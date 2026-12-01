#define AppVersion "0.7.0"
[Setup]
AppId={{2B63B02A-9D3A-4E4F-A9E2-20FEE62D8D75}
AppName=StreamScope
AppVersion={#AppVersion}
AppPublisher=StreamScope
DefaultDirName={autopf}\StreamScope
DefaultGroupName=StreamScope
UninstallDisplayIcon={app}\StreamScope.exe
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
OutputDir=..\dist
OutputBaseFilename=StreamScope_Setup_{#AppVersion}_x64
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
PrivilegesRequired=admin
CloseApplications=yes
[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"
Name: "russian"; MessagesFile: "compiler:Languages\Russian.isl"
[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; Flags: unchecked
[Files]
Source: "..\stage\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs
[Icons]
Name: "{group}\StreamScope"; Filename: "{app}\StreamScope.exe"
Name: "{autodesktop}\StreamScope"; Filename: "{app}\StreamScope.exe"; Tasks: desktopicon
[Run]
Filename: "{app}\StreamScope.exe"; Description: "{cm:LaunchProgram,StreamScope}"; Flags: nowait postinstall skipifsilent
