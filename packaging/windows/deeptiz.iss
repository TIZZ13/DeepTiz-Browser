; Inno Setup script for DeepTiz Browser (Windows 10/11 x64)
#ifndef MyAppVersion
  #define MyAppVersion "1.0.0"
#endif
#ifndef SourceDir
  #define SourceDir "..\..\dist\DeepTiz-Browser-" + MyAppVersion + "-win64"
#endif
#ifndef OutputDir
  #define OutputDir "..\..\dist"
#endif

[Setup]
AppId={{9E6B0E6E-5C8B-4B6A-9F1B-0A2DEE7D3A11}
AppName=DeepTiz Browser
AppVersion={#MyAppVersion}
AppPublisher=TIZZ13
AppPublisherURL=https://github.com/TIZZ13
AppSupportURL=https://github.com/TIZZ13/DeepTiz-Browser/issues
AppUpdatesURL=https://github.com/TIZZ13/DeepTiz-Browser/releases
DefaultDirName={autopf}\DeepTiz Browser
DefaultGroupName=DeepTiz Browser
DisableProgramGroupPage=yes
LicenseFile={#SourceDir}\LICENSE
OutputDir={#OutputDir}
OutputBaseFilename=DeepTiz-Browser-{#MyAppVersion}-win64-setup
Compression=lzma2/max
SolidCompression=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=lowest
WizardStyle=modern
UninstallDisplayIcon={app}\deeptiz-browser.exe

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"
Name: "russian"; MessagesFile: "compiler:Languages\Russian.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[Files]
Source: "{#SourceDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\DeepTiz Browser"; Filename: "{app}\deeptiz-browser.exe"
Name: "{group}\{cm:UninstallProgram,DeepTiz Browser}"; Filename: "{uninstallexe}"
Name: "{autodesktop}\DeepTiz Browser"; Filename: "{app}\deeptiz-browser.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\deeptiz-browser.exe"; Description: "{cm:LaunchProgram,DeepTiz Browser}"; Flags: nowait postinstall skipifsilent
