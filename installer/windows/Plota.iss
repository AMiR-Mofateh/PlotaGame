; Inno Setup 6 script for the Plota Windows installer.
; Build: iscc /DAppVersion=2.0.0 /DSourceDir=<deployed folder> /DOutputDir=<dir> installer\windows\Plota.iss

#ifndef AppVersion
  #define AppVersion "2.1.1"
#endif
#ifndef SourceDir
  #define SourceDir "..\..\dist\Plota"
#endif
#ifndef OutputDir
  #define OutputDir "..\..\dist"
#endif

#define AppName "Plota"
#define AppExe "PlotaGame.exe"
#define AppUrl "https://github.com/AMiR-Mofateh/PlotaGame"

[Setup]
AppId={{BC8F8447-C18F-4DE1-A07D-A6D85C9F1018}
AppName={#AppName}
AppVersion={#AppVersion}
AppVerName={#AppName} {#AppVersion}
AppPublisher=AmirMohammad Mofateh
AppPublisherURL={#AppUrl}
AppSupportURL={#AppUrl}/issues
AppUpdatesURL={#AppUrl}/releases
AppComments=Classic board games with AI opponents and LAN multiplayer
DefaultDirName={autopf}\{#AppName}
DefaultGroupName={#AppName}
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=commandline dialog
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
OutputDir={#OutputDir}
OutputBaseFilename=Plota-{#AppVersion}-Windows-x64-Setup
SetupIconFile=..\..\assets\icons\plota.ico
UninstallDisplayIcon={app}\{#AppExe}
UninstallDisplayName={#AppName}
WizardStyle=modern
WizardImageFile=..\..\assets\installer\wizard-large.bmp
WizardSmallImageFile=..\..\assets\installer\wizard-small.bmp
Compression=lzma2/ultra64
SolidCompression=yes
CloseApplications=yes
RestartApplications=no
VersionInfoVersion={#AppVersion}
VersionInfoProductName={#AppName}
VersionInfoDescription={#AppName} Setup

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"

[Files]
Source: "{#SourceDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{autoprograms}\{#AppName}"; Filename: "{app}\{#AppExe}"; Comment: "Play classic board games"
Name: "{autoprograms}\{#AppName} Server"; Filename: "{app}\plota-server.exe"; Comment: "Dedicated server for LAN matches"
Name: "{autodesktop}\{#AppName}"; Filename: "{app}\{#AppExe}"; Tasks: desktopicon

[Run]
Filename: "{app}\{#AppExe}"; Description: "{cm:LaunchProgram,{#AppName}}"; Flags: nowait postinstall skipifsilent
