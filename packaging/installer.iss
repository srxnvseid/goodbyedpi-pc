; Inno Setup recipe. Asks for an administrator once, because the engine is a Windows service.
; After that the app itself runs without administrator rights.
#define Name "GoodbyeDPI PC"
#define Exe "GoodbyeDPI-PC.exe"
#define Service "GoodbyeDPI-PC"
#define AppUserId "srxnvseid.GoodbyeDPI-PC"

[Setup]
AppId={{5E0B7C1D-3A94-4B7E-9C52-6D1F80A2E3B7}
AppName={#Name}
AppVersion={#Version}
AppVerName={#Name} {#Version}
AppPublisher=Said Sarukhanov
AppPublisherURL=https://github.com/srxnvseid/goodbyedpi-pc
VersionInfoVersion={#Version}
DefaultDirName={autopf}\GoodbyeDPI PC
; the service runs with full rights, so its files must stay where only administrators can write
DisableDirPage=yes
DisableProgramGroupPage=yes
PrivilegesRequired=admin
ArchitecturesAllowed=x64os
ArchitecturesInstallIn64BitMode=x64os
MinVersion=10.0.17763
OutputDir=..\dist
OutputBaseFilename=GoodbyeDPI-PC-Setup-{#Version}
SetupIconFile=..\build\app.ico
UninstallDisplayIcon={app}\{#Exe}
WizardStyle=modern
Compression=lzma2/max
SolidCompression=yes
CloseApplications=force
RestartApplications=no

[Languages]
Name: "az"; MessagesFile: "compiler:Default.isl,azerbaijani.isl"
Name: "en"; MessagesFile: "compiler:Default.isl"
Name: "ru"; MessagesFile: "compiler:Languages\Russian.isl"

[CustomMessages]
az.ServiceFailed=Proqramın mühərriki quraşdırıla bilmədi, qoruma işləməyəcək. Kompüteri yenidən başladıb proqramı təkrar quraşdırın.
en.ServiceFailed=The engine could not be installed, so protection will not work. Restart the computer and install again.
ru.ServiceFailed=Не удалось установить движок, защита не будет работать. Перезагрузите компьютер и установите программу снова.

[Tasks]
; ticked by default. It was "desktopicon", unticked, and Windows would remember that for people who already have the app
Name: "desktop"; Description: "{cm:CreateDesktopIcon}"

[InstallDelete]
Type: filesandordirs; Name: "{app}\_internal"

[Files]
Source: "..\dist\GoodbyeDPI-PC\*"; Excludes: "WinDivert64.sys"; DestDir: "{app}"; Flags: recursesubdirs ignoreversion
; Windows can hold on to a loaded driver; the same version is left alone
Source: "..\dist\GoodbyeDPI-PC\engine\WinDivert64.sys"; DestDir: "{app}\engine"; Flags: restartreplace uninsrestartdelete

[Icons]
Name: "{autoprograms}\{#Name}"; Filename: "{app}\{#Exe}"; AppUserModelID: "{#AppUserId}"
Name: "{autodesktop}\{#Name}"; Filename: "{app}\{#Exe}"; Tasks: desktop; AppUserModelID: "{#AppUserId}"

[Run]
Filename: "{app}\{#Exe}"; Description: "{cm:LaunchProgram,{#Name}}"; Flags: nowait postinstall skipifsilent runasoriginaluser
; the app updates itself with /SILENT /RELAUNCH=1
Filename: "{app}\{#Exe}"; Flags: nowait runasoriginaluser; Check: Relaunch

[Registry]
; The settings stay. "Start with Windows" goes, because there is nothing left to start.
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueType: none; ValueName: "{#Name}"; Flags: uninsdeletevalue dontcreatekey

[Code]
const
  // The usual rights, and whoever sits at this computer may also start and stop the service.
  Rights = 'D:(A;;CCLCSWRPWPDTLOCRRC;;;SY)(A;;CCDCLCSWRPWPDTLOCRSDRCWDWO;;;BA)(A;;CCLCSWRPWPLOCRRC;;;IU)(A;;CCLCSWLOCRRC;;;SU)';
  Driver = 'SYSTEM\CurrentControlSet\Services\WinDivert';

function Relaunch: Boolean;
begin
  Result := WizardSilent and (ExpandConstant('{param:RELAUNCH|0}') = '1');
end;

function Run(const Tool, Parameters: String): Integer;
begin
  if not Exec(ExpandConstant('{sys}\') + Tool, Parameters, '', SW_HIDE, ewWaitUntilTerminated, Result) then
    Result := -1;
  Log(Format('%s %s: %d', [Tool, Parameters, Result]));
end;

function Installed: Boolean;
begin
  Result := RegKeyExists(HKLM, 'SYSTEM\CurrentControlSet\Services\{#Service}');
end;

// "sc stop" returns at once; "net stop" waits until the service has ended.
procedure StopEngine;
var
  Path: String;
begin
  if Installed then
    Run('net.exe', 'stop {#Service} /y');
  // The driver stays loaded after its last user has gone. Only our own copy is ours to unload.
  if RegQueryStringValue(HKLM, Driver, 'ImagePath', Path) and
     (Pos(Lowercase(ExpandConstant('{app}\')), Lowercase(Path)) > 0) then
    Run('sc.exe', 'stop WinDivert');
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
var
  Code: Integer;
begin
  Result := '';
  // The app turns protection off and ends. If it cannot, Setup closes it.
  if FileExists(ExpandConstant('{app}\{#Exe}')) then
    ExecAsOriginalUser(ExpandConstant('{app}\{#Exe}'), '--quit', '', SW_HIDE, ewWaitUntilTerminated, Code);
  StopEngine;
end;

procedure CurStepChanged(Step: TSetupStep);
var
  Engine, Command: String;
begin
  if Step <> ssPostInstall then
    exit;
  Engine := ExpandConstant('{app}\engine\goodbyedpi-engine.exe');
  Command := 'create';
  if Installed then
    Command := 'config';
  if (Run('sc.exe', Format('%s {#Service} binPath= "\"%s\"" start= demand DisplayName= "{#Name}"', [Command, Engine])) <> 0) or
     (Run('sc.exe', 'sdset {#Service} ' + Rights) <> 0) then
    SuppressibleMsgBox(CustomMessage('ServiceFailed'), mbError, MB_OK, IDOK);
  Run('sc.exe', 'description {#Service} "Opens blocked sites while protection is on in {#Name}."');
  // Redirected connections arrive at the engine as incoming ones.
  Run('netsh.exe', 'advfirewall firewall delete rule name="{#Name}"');
  Run('netsh.exe', Format('advfirewall firewall add rule name="{#Name}" dir=in action=allow protocol=TCP program="%s"', [Engine]));
end;

procedure CurUninstallStepChanged(Step: TUninstallStep);
var
  Code: Integer;
begin
  if Step <> usUninstall then
    exit;
  Exec(ExpandConstant('{app}\{#Exe}'), '--quit', '', SW_HIDE, ewWaitUntilTerminated, Code);
  Run('taskkill.exe', '/f /im {#Exe}');
  StopEngine;
  Run('sc.exe', 'delete {#Service}');
  Run('netsh.exe', 'advfirewall firewall delete rule name="{#Name}"');
end;
