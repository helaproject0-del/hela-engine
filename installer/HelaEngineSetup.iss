; -----------------------------------------------------------------------------
; Hela Engine - Next-Gen 3D Game Engine
; Inno Setup Script
; Architect: Risidu & Hela Team
; -----------------------------------------------------------------------------

#define MyAppName "Hela Engine"
#define MyAppVersion "0.4.0"
#define MyAppPublisher "Hela Engine Team"
#define MyAppURL "https://github.com/Risidu/hela"
#define MyAppExeName "HelaEngine.exe"

[Setup]
; Basic Application Info
AppId={{9F57D124-7C91-44B1-8C52-A9F76DF4A981}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppVerName={#MyAppName} {#MyAppVersion} (Next-Gen)
AppPublisher={#MyAppPublisher}
AppPublisherURL={#MyAppURL}
AppSupportURL={#MyAppURL}
AppUpdatesURL={#MyAppURL}

; Destination Directories
DefaultDirName={autopf}\{#MyAppName}
DefaultGroupName={#MyAppName}
DisableProgramGroupPage=auto

; Privileges and Architecture
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible

; Output Configuration
OutputDir=..\dist
OutputBaseFilename=HelaEngine_Setup_v0.4.0
SetupIconFile=..\assets\branding\hela.ico
UninstallDisplayIcon={app}\{#MyAppExeName}

; Compression (Ultra LZMA2 for fastest download & compact size)
Compression=lzma2/ultra64
SolidCompression=yes
InternalCompressLevel=ultra64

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
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[Files]
; Main Native Compiled Executable (No source code included!)
Source: "..\HelaEngine.exe"; DestDir: "{app}"; Flags: ignoreversion

; Assets (All PBR Shaders, Audio Footsteps, 3D Models, Textures, Scenes, Animations)
; Excludes all private API keys, sensitive configs, personal project paths, and temp files
Source: "..\assets\*"; DestDir: "{app}\assets"; Excludes: "*gemini_api_key.txt,*recent_projects.txt,*.git*,*.tmp,*.bak,*.cpp,*.h,*.c,*.hpp"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
; Start Menu
Name: "{group}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; WorkingDir: "{app}"; IconFilename: "{app}\assets\branding\hela.ico"
Name: "{group}\{cm:UninstallProgram,{#MyAppName}}"; Filename: "{uninstallexe}"

; Desktop Icon
Name: "{autodesktop}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; WorkingDir: "{app}"; IconFilename: "{app}\assets\branding\hela.ico"; Tasks: desktopicon

[Run]
; Option to launch Hela Engine immediately after setup completes
Filename: "{app}\{#MyAppExeName}"; Description: "{cm:LaunchProgram,{#StringChange(MyAppName, '&', '&&')}}"; WorkingDir: "{app}"; Flags: nowait postinstall skipifsilent

[Code]
// Custom Welcome message
procedure InitializeWizard;
begin
  WizardForm.WelcomeLabel2.Caption := 'Welcome to Hela Engine!' + #13#10#13#10 +
    'This wizard will install Hela Engine Next-Gen 3D Game Engine on your computer.' + #13#10#13#10 +
    'Built with C++20, High-Fidelity PBR, Jolt Physics, and Dynamic 3D Locomotion.' + #13#10#13#10 +
    'Click Next to continue, or Cancel to exit Setup.';
end;
