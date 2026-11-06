; -----------------------------------------------------------------------------
; Hela Engine - Next-Gen 3D Game & Simulation Engine
; Inno Setup Script
; Architect: Risindu Sanuthaka & Hela Team
; -----------------------------------------------------------------------------

#define MyAppName "Hela Engine"
#define MyAppVersion "0.4.0"
#define MyAppPublisher "Risindu Sanuthaka"
#define MyAppURL "https://github.com/Risidu/hela"
#define MyAppExeName "HelaEngine.exe"

[Setup]
; Basic Application Info
AppId={{9F57D124-7C91-44B1-8C52-A9F76DF4A981}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppVerName={#MyAppName} {#MyAppVersion}
AppPublisher={#MyAppPublisher}
AppPublisherURL={#MyAppURL}
AppSupportURL={#MyAppURL}
AppUpdatesURL={#MyAppURL}

; Destination Directories
DefaultDirName={autopf}\{#MyAppName}
DefaultGroupName={#MyAppName}
DisableProgramGroupPage=auto

; Privileges and Architecture (Installs cleanly on any 64-bit Windows 10/11 PC/Laptop without forcing elevation)
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0

; Concurrency Protection
SetupMutex=HelaEngineSetupMutex

; Output Configuration
OutputDir=..\dist
OutputBaseFilename=HelaEngine_Setup_v0.4.0
SetupIconFile=..\assets\branding\hela.ico
UninstallDisplayIcon={app}\{#MyAppExeName}
UninstallDisplayName=Hela Engine v0.4.0

; Version Information for Windows Explorer & Defender
VersionInfoVersion=0.4.0.0
VersionInfoCompany=HELA Studio - Risindu Sanuthaka
VersionInfoDescription=HELA Engine - Next-Gen 3D Simulation & Game Engine
VersionInfoTextVersion=0.4.0
VersionInfoProductName=HELA Engine
VersionInfoProductVersion=0.4.0.0
VersionInfoCopyright=Copyright (C) 2026 Risindu Sanuthaka

; Fast Compression for 3D Game Engine Assets
Compression=lzma2/fast
SolidCompression=no

; UI & Wizard Styling
WizardStyle=modern
ShowLanguageDialog=no
DisableDirPage=no
DisableReadyPage=no
CloseApplications=yes
RestartIfNeededByRun=no

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"

[Dirs]
; Ensure writable directories for projects, scenes, and saved settings even if installed to C:\Program Files
Name: "{app}\assets"; Permissions: users-full
Name: "{app}\assets\projects"; Permissions: users-full
Name: "{app}\assets\scenes"; Permissions: users-full
Name: "{app}\saves"; Permissions: users-full

[Files]
; Main Native Compiled Engine & Editor Executable
Source: "..\HelaEngine.exe"; DestDir: "{app}"; Flags: ignoreversion

; Official Documentation & User Manual
Source: "..\HELA_ENGINE_SINHALA_USER_MANUAL.pdf"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\LICENSE"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\NOTICE.md"; DestDir: "{app}"; Flags: ignoreversion

; Complete Engine Assets (PBR Textures, Shaders, 3D Models, Materials, Motion Matching Dataset, Animations, Audio, Fonts, Templates)
Source: "..\assets\*"; DestDir: "{app}\assets"; Excludes: "*gemini_api_key.txt,*recent_projects.txt,*.bvh,*Manny_Unreal_Engine_5.fbx,\projects\*,*.git*,*.tmp,*.bak"; Flags: ignoreversion recursesubdirs createallsubdirs; Permissions: users-full

[Icons]
; Start Menu
Name: "{group}\HELA Engine"; Filename: "{app}\{#MyAppExeName}"; WorkingDir: "{app}"; IconFilename: "{app}\assets\branding\hela.ico"
Name: "{group}\User Manual (Sinhala PDF)"; Filename: "{app}\HELA_ENGINE_SINHALA_USER_MANUAL.pdf"
Name: "{group}\{cm:UninstallProgram,{#MyAppName}}"; Filename: "{uninstallexe}"

; Desktop Icon
Name: "{autodesktop}\HELA Engine"; Filename: "{app}\{#MyAppExeName}"; WorkingDir: "{app}"; IconFilename: "{app}\assets\branding\hela.ico"; Tasks: desktopicon

[Run]
; Option to launch Hela Engine immediately after setup completes
Filename: "{app}\{#MyAppExeName}"; Description: "Launch HELA Engine"; WorkingDir: "{app}"; Flags: nowait postinstall skipifsilent

[Code]
procedure InitializeWizard;
begin
  WizardForm.WelcomeLabel2.Caption := 'Welcome to Hela Engine v0.4.0!' + #13#10#13#10 +
    'This wizard will install Hela Engine Real-Time 3D Game & Simulation Engine on your computer.' + #13#10#13#10 +
    'Includes UE5 Manny with Motorica Motion Matching, PBR Landscape Studio, Jolt Physics, and Lua Scripting.' + #13#10#13#10 +
    'Click Next to continue, or Cancel to exit Setup.';
end;
