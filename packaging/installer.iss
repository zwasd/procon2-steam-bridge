; Built by tools\package.ps1, which passes Version, Source and Output.
; For all users, because Program Files protects the program from being replaced by other programs.

[Setup]
AppId={{6E0B4C0B-6C0E-4B7B-9C39-2D1E5A5F8B61}
AppName=ProCon2 Steam Bridge
AppVersion={#Version}
AppVerName=ProCon2 Steam Bridge {#Version}
AppPublisher=ProCon2 Steam Bridge contributors
VersionInfoVersion={#Version}
DefaultDirName={autopf}\ProCon2SteamBridge
DisableDirPage=yes
DisableProgramGroupPage=yes
PrivilegesRequired=admin
ArchitecturesAllowed=x64os
ArchitecturesInstallIn64BitMode=x64os
MinVersion=10.0.22000
; The program holds this while it runs. Setup and the uninstaller ask the user to close it.
AppMutex=ProCon2SteamBridge
LicenseFile={#Source}\LICENSE.txt
SetupIconFile=..\src\Tray\program.ico
UninstallDisplayIcon={app}\ProCon2SteamBridge.exe
WizardStyle=modern
OutputDir={#Output}
OutputBaseFilename=ProCon2SteamBridge-{#Version}-setup

[Files]
Source: "{#Source}\*"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{autoprograms}\ProCon2 Steam Bridge"; Filename: "{app}\ProCon2SteamBridge.exe"

[Run]
Filename: "{app}\ProCon2SteamBridge.exe"; Description: "Start ProCon2 Steam Bridge"; Flags: nowait postinstall skipifsilent unchecked

[Code]
const
  RunKey = 'Software\Microsoft\Windows\CurrentVersion\Run';
  RunValue = 'ProCon2SteamBridge';

procedure CurStepChanged(CurStep: TSetupStep);
begin
  if (CurStep = ssPostInstall) and not FileExists(ExpandConstant('{commonpf64}\USBip\usbip.exe')) then
    SuppressibleMsgBox('ProCon2 Steam Bridge also needs usbip-win2, a separate driver that is not installed yet.' + #13#10#13#10 +
      'Setup does not install it, because it can crash Windows. README.txt in the program folder explains the risks and the steps.',
      mbInformation, MB_OK, IDOK);
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
var
  Command, Data: String;
begin
  if CurUninstallStep <> usPostUninstall then
    exit;
  { Only if it starts this copy, not one from the zip file. }
  if RegQueryStringValue(HKCU, RunKey, RunValue, Command) and
     (Pos(Lowercase(ExpandConstant('"{app}\')), Lowercase(Command)) = 1) then
    RegDeleteValue(HKCU, RunKey, RunValue);
  Data := ExpandConstant('{localappdata}\ProCon2SteamBridge');
  if DirExists(Data) and
     (SuppressibleMsgBox('Also delete your saved controllers, their names and their sound settings?' + #13#10#13#10 + Data,
       mbConfirmation, MB_YESNO or MB_DEFBUTTON2, IDNO) = IDYES) then
  begin
    DeleteFile(Data + '\controllers.txt');
    DeleteFile(Data + '\volume.txt');
    DeleteFile(Data + '\controllers.txt.new');
    DeleteFile(Data + '\volume.txt.new');
    RemoveDir(Data);
  end;
end;
