[Setup]
AppId={{FC7E9DF3-9C38-4D81-95CA-C29C36930516}
AppName=Univi
AppVersion=0.1.14
AppVerName=Univi 0.1.14
AppPublisher=Univi personal project
DefaultDirName={localappdata}\Programs\UniVNI
DefaultGroupName=Univi
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputDir=..\out
OutputBaseFilename=Univi-0.1.14-Windows-x64-Setup
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
DisableProgramGroupPage=yes
CloseApplications=yes
CloseApplicationsFilter=UniVNI.exe
RestartApplications=no
SetupIconFile=UniVNI.ico
UninstallDisplayIcon={app}\UniVNI.exe

[Languages]
Name: "en"; MessagesFile: "compiler:Default.isl"

[Files]
Source: "..\build\Release\UniVNI.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "LICENSE"; DestDir: "{app}"; DestName: "LICENSE.txt"; Flags: ignoreversion
Source: "NOTICE.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "Huong-dan-UniVNI.txt"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{group}\Univi"; Filename: "{app}\UniVNI.exe"
Name: "{group}\Hướng dẫn Univi"; Filename: "{app}\Huong-dan-UniVNI.txt"

[Registry]
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueType: string; ValueName: "UniVNI"; ValueData: """{app}\UniVNI.exe"" --startup"; Flags: uninsdeletevalue
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Explorer\StartupApproved\Run"; ValueName: "UniVNI"; Flags: deletevalue uninsdeletevalue

[Run]
Filename: "{app}\UniVNI.exe"; Description: "Mở Univi"; Flags: postinstall nowait skipifsilent

[UninstallRun]
Filename: "{sys}\taskkill.exe"; Parameters: "/IM UniVNI.exe /F"; Flags: runhidden; RunOnceId: "StopUniVNI"







