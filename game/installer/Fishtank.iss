; Inno Setup script for the Fishtank Windows installer. Built by game\package.cmd after
; packaging, with the version passed in:  ISCC.exe /DAppVersion=0.1.0 Fishtank.iss
; It installs the packaged game, the Windows components Unreal games need, and shortcuts.

#ifndef AppVersion
  #define AppVersion "0.0.0"
#endif

[Setup]
AppId={{19F431E9-BBBD-454E-A397-108038C1BB2E}
AppName=Fishtank
AppVersion={#AppVersion}
AppVerName=Fishtank {#AppVersion}
AppPublisher=Fishtank
DefaultDirName={autopf}\Fishtank
DefaultGroupName=Fishtank
DisableProgramGroupPage=yes
OutputDir=..\Packaged
OutputBaseFilename=Fishtank-Setup-{#AppVersion}
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
UninstallDisplayIcon={app}\Fishtank.exe
PrivilegesRequired=admin

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"

[Files]
Source: "..\Packaged\Windows\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\Fishtank"; Filename: "{app}\Fishtank.exe"
Name: "{group}\Uninstall Fishtank"; Filename: "{uninstallexe}"
Name: "{autodesktop}\Fishtank"; Filename: "{app}\Fishtank.exe"; Tasks: desktopicon

[Run]
; The Visual C++ runtime, shipped by Unreal when packaging with -prereqs (older engines named it UEPrereqSetup_x64.exe).
Filename: "{app}\Engine\Extras\Redist\en-us\vc_redist.x64.exe"; Parameters: "/install /quiet /norestart"; StatusMsg: "Installing Windows components the game needs..."; Flags: waituntilterminated; Check: FileExists(ExpandConstant('{app}\Engine\Extras\Redist\en-us\vc_redist.x64.exe'))
Filename: "{app}\Engine\Extras\Redist\en-us\UEPrereqSetup_x64.exe"; Parameters: "/quiet /norestart"; StatusMsg: "Installing Windows components the game needs..."; Flags: waituntilterminated; Check: FileExists(ExpandConstant('{app}\Engine\Extras\Redist\en-us\UEPrereqSetup_x64.exe'))
Filename: "{app}\Fishtank.exe"; Description: "{cm:LaunchProgram,Fishtank}"; Flags: nowait postinstall skipifsilent
