; Inno Setup script for the Windows installer. Built in CI:
;   iscc /DAppVersion=1.0.0 packaging\windows\platen.iss
#ifndef AppVersion
  #define AppVersion "0.0.0"
#endif

[Setup]
AppId={{6B0C7B52-3E0B-4B0E-9A43-6E1D0B1F7A11}
AppName=Platen
AppVersion={#AppVersion}
AppPublisher=Ilham Fadhil
AppPublisherURL=https://ilhamfadheel.github.io/platen/
DefaultDirName={autopf}\Platen
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
LicenseFile=..\..\LICENSE
SetupIconFile=..\icon\platen.ico
UninstallDisplayIcon={app}\platen.ico
OutputDir=..\..\dist
OutputBaseFilename=Platen-Setup-x64
Compression=lzma2
SolidCompression=yes
WizardStyle=modern

[Tasks]
Name: desktopicon; Description: "Create a desktop shortcut"

[Files]
Source: "..\..\dist\Platen\*"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{autoprograms}\Platen"; Filename: "{app}\Platen.exe"; IconFilename: "{app}\platen.ico"
Name: "{autodesktop}\Platen"; Filename: "{app}\Platen.exe"; IconFilename: "{app}\platen.ico"; Tasks: desktopicon

[Run]
Filename: "{app}\Platen.exe"; Description: "Open Platen"; Flags: nowait postinstall skipifsilent
