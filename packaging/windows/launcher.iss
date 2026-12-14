; Single-file Windows download: unpacks "FUP Installer" + its plugins to a temp folder,
; runs it (as administrator, so it can write to C:\Program Files\Common Files\VST3) and cleans up.
; Built by packaging/windows/package.ps1:  ISCC /DStage=<folder> /DOutName=<file> launcher.iss
#ifndef Stage
  #define Stage "..\..\build-stage\FUP-Installer-Windows"
#endif
#ifndef OutName
  #define OutName "FUP-Installer-Windows"
#endif

[Setup]
AppName=FUP Installer
AppVersion=1.0.0
AppPublisher=Fep
CreateAppDir=no
Uninstallable=no
PrivilegesRequired=admin
DisableWelcomePage=yes
DisableReadyPage=yes
DisableFinishedPage=yes
DisableProgramGroupPage=yes
ShowLanguageDialog=no
OutputDir=..\..\dist
OutputBaseFilename={#OutName}
SetupIconFile=..\..\assets\icons\fup.ico
Compression=lzma2
SolidCompression=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
WizardStyle=modern

[Files]
Source: "{#Stage}\*"; DestDir: "{tmp}\fup"; Flags: recursesubdirs createallsubdirs ignoreversion deleteafterinstall

[Run]
Filename: "{tmp}\fup\FUP Installer.exe"; Flags: waituntilterminated
