; Inno Setup script for the Windows installer. Built in CI:
;   iscc /DAppVersion=1.0.0 packaging\windows\printerrevived.iss
#ifndef AppVersion
  #define AppVersion "0.0.0"
#endif

[Setup]
AppId={{AFD936C2-22C1-4562-AE55-C5D4EEDAF316}
AppName=PrinterRevived
AppVersion={#AppVersion}
AppPublisher=Ilham Fadhil
AppPublisherURL=https://ilhamfadheel.github.io/printerrevived/
DefaultDirName={autopf}\PrinterRevived
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
LicenseFile=..\..\LICENSE
SetupIconFile=..\icon\printerrevived.ico
UninstallDisplayIcon={app}\printerrevived.ico
OutputDir=..\..\dist
OutputBaseFilename=PrinterRevived-Setup-x64
Compression=lzma2
SolidCompression=yes
WizardStyle=modern

[Tasks]
Name: desktopicon; Description: "Create a desktop shortcut"

[Files]
Source: "..\..\dist\PrinterRevived\*"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{autoprograms}\PrinterRevived"; Filename: "{app}\PrinterRevived.exe"; IconFilename: "{app}\printerrevived.ico"
Name: "{autodesktop}\PrinterRevived"; Filename: "{app}\PrinterRevived.exe"; IconFilename: "{app}\printerrevived.ico"; Tasks: desktopicon

[Run]
Filename: "{app}\PrinterRevived.exe"; Description: "Open PrinterRevived"; Flags: nowait postinstall skipifsilent
