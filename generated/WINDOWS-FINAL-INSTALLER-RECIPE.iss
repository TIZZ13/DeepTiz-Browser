; Inno Setup script for DeepTiz Browser (Windows 10/11 x64)
#ifndef MyAppVersion
  #define MyAppVersion "1.2.12"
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
InfoBeforeFile={#SourceDir}\WINDOWS-PREREQUISITES.txt
MinVersion=10.0.17763
OutputDir={#OutputDir}
OutputBaseFilename=DeepTiz-Browser-{#MyAppVersion}-win64-setup
Compression=lzma2/fast
SolidCompression=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
ChangesAssociations=yes
PrivilegesRequired=lowest
WizardStyle=modern
UninstallDisplayIcon={app}\deeptiz-browser.exe

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"
Name: "russian"; MessagesFile: "compiler:Languages\Russian.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"

[Files]
Source: "{#SourceDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Registry]
; Advertise candidates only. Windows exclusively owns the user's default choice.
Root: HKCU; Subkey: "Software\Classes\DeepTizBrowser.Url"; ValueType: string; ValueData: "DeepTiz Browser"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\DeepTizBrowser.Url"; ValueType: string; ValueName: "URL Protocol"; ValueData: ""
Root: HKCU; Subkey: "Software\Classes\DeepTizBrowser.Url\shell\open\command"; ValueType: string; ValueData: """{app}\deeptiz-browser.exe"" ""%1"""
Root: HKCU; Subkey: "Software\Clients\StartMenuInternet\DeepTiz Browser\Capabilities"; ValueType: string; ValueName: "ApplicationName"; ValueData: "DeepTiz Browser"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Clients\StartMenuInternet\DeepTiz Browser\Capabilities"; ValueType: string; ValueName: "ApplicationDescription"; ValueData: "DeepTiz Browser"
Root: HKCU; Subkey: "Software\Clients\StartMenuInternet\DeepTiz Browser\Capabilities"; ValueType: string; ValueName: "ApplicationIcon"; ValueData: """{app}\deeptiz-browser.exe"",0"
Root: HKCU; Subkey: "Software\Clients\StartMenuInternet\DeepTiz Browser\Capabilities\URLAssociations"; ValueType: string; ValueName: "http"; ValueData: "DeepTizBrowser.Url"
Root: HKCU; Subkey: "Software\Clients\StartMenuInternet\DeepTiz Browser\Capabilities\URLAssociations"; ValueType: string; ValueName: "https"; ValueData: "DeepTizBrowser.Url"
Root: HKCU; Subkey: "Software\RegisteredApplications"; ValueType: string; ValueName: "DeepTiz Browser"; ValueData: "Software\Clients\StartMenuInternet\DeepTiz Browser\Capabilities"; Flags: uninsdeletevalue

[Icons]
Name: "{group}\DeepTiz Browser"; Filename: "{app}\deeptiz-browser.exe"
Name: "{group}\{cm:UninstallProgram,DeepTiz Browser}"; Filename: "{uninstallexe}"
Name: "{autodesktop}\DeepTiz Browser"; Filename: "{app}\deeptiz-browser.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\deeptiz-browser.exe"; Description: "{cm:LaunchProgram,DeepTiz Browser}"; Flags: nowait postinstall skipifsilent

[Code]
function HasRequiredVC(const Name: String): Boolean;
var V: Int64;
begin
  Result := GetPackedVersion(ExpandConstant('{sys}\') + Name, V);
  if Result then Result := ComparePackedVersion(V, PackVersionComponents(14, 52, 37025, 0)) >= 0;
end;

function InitializeSetup(): Boolean;
var Msg: String;
begin
  Result := HasRequiredVC('msvcp140.dll') and HasRequiredVC('msvcp140_1.dll') and HasRequiredVC('vcruntime140.dll') and HasRequiredVC('vcruntime140_1.dll');
  if not Result then
  begin
    if ActiveLanguage = 'russian' then
      Msg := 'Для DeepTiz требуется Microsoft Visual C++ v14 Redistributable (x64) 14.52.37025 или новее. Установите официальный компонент Microsoft, затем запустите установщик снова: https://aka.ms/vc14/vc_redist.x64.exe'
    else
      Msg := 'DeepTiz requires Microsoft Visual C++ v14 Redistributable (x64) 14.52.37025 or newer. Install the official Microsoft prerequisite, then run Setup again: https://aka.ms/vc14/vc_redist.x64.exe';
    SuppressibleMsgBox(Msg, mbError, MB_OK, IDOK);
  end;
end;
