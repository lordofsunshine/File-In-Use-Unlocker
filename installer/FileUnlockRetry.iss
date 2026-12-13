#define AppName "File In Use Unlocker"
#define AppVersion "1.0.0.0"
#define AppExe "FileUnlockRetry.exe"
#define AppDll "FileUnlockHook.dll"
#define AppId "{{6B0F64E1-6C39-4C6E-9A41-5C9D2F1B7A03}"

[Setup]
AppId={#AppId}
AppName={#AppName}
AppVersion={#AppVersion}
AppVerName={#AppName} {#AppVersion}
AppPublisher=FileUnlockRetry
DefaultDirName={autopf}\FileUnlockRetry
DefaultGroupName={#AppName}
DisableProgramGroupPage=yes
PrivilegesRequired=admin
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputDir=.
OutputBaseFilename=FileUnlockRetrySetup
SetupIconFile=..\src\app\app.ico
UninstallDisplayIcon={app}\{#AppExe}
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
CloseApplications=yes
RestartApplications=no
VersionInfoVersion=1.0.0.0
VersionInfoProductName={#AppName}
VersionInfoDescription={#AppName} Setup

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"
Name: "russian"; MessagesFile: "compiler:Languages\Russian.isl"

[CustomMessages]
english.ForceTerminateTask=Enable forced process termination (recommended)
russian.ForceTerminateTask=Включить принудительное завершение процессов (рекомендуется)

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"

[Files]
Source: "..\dist\{#AppExe}"; DestDir: "{app}"; Flags: ignoreversion restartreplace
Source: "..\dist\{#AppDll}"; DestDir: "{app}"; Flags: ignoreversion restartreplace

[Icons]
Name: "{group}\{#AppName}"; Filename: "{app}\{#AppExe}"
Name: "{group}\{cm:UninstallProgram,{#AppName}}"; Filename: "{uninstallexe}"
Name: "{autodesktop}\{#AppName}"; Filename: "{app}\{#AppExe}"; Tasks: desktopicon

[INI]
Filename: "{localappdata}\FileUnlockRetry\settings.ini"; Section: "Main"; Key: "AllowForceTerminate"; String: "1"

[Registry]
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueType: string; ValueName: "FileUnlockRetry"; ValueData: """{app}\{#AppExe}"" --tray"; Flags: uninsdeletevalue

[Run]
Filename: "{app}\{#AppExe}"; Parameters: "--tray"; Description: "{cm:LaunchProgram,{#StringChange(AppName, '&', '&&')}}"; Flags: nowait postinstall skipifsilent

[UninstallRun]
Filename: "{app}\{#AppExe}"; Parameters: "--shutdown"; Flags: runhidden waituntilterminated; RunOnceId: "StopProgram"
Filename: "{sys}\taskkill.exe"; Parameters: "/IM {#AppExe} /T /F"; Flags: runhidden waituntilterminated; RunOnceId: "KillProgram"

[UninstallDelete]
Type: filesandordirs; Name: "{app}"
Type: filesandordirs; Name: "{localappdata}\FileUnlockRetry"

[Code]
const
  MoveFlagDelayUntilReboot = 4;
  DirectoryFlag = $10;

function MoveFileExW(ExistingFile, NewFile: String; Flags: Longint): Boolean;
  external 'MoveFileExW@kernel32.dll stdcall';

procedure RemoveFileLater(FileName: String);
var
  Attempt: Integer;
begin
  if not FileExists(FileName) then
    Exit;
  for Attempt := 1 to 20 do
  begin
    DeleteFile(FileName);
    if not FileExists(FileName) then
      Exit;
    Sleep(250);
  end;
  MoveFileExW(FileName, '', MoveFlagDelayUntilReboot);
end;

procedure RemoveAppFolder();
var
  FindRec: TFindRec;
  Directory: String;
  Item: String;
begin
  Directory := ExpandConstant('{app}');
  if FindFirst(Directory + '\*', FindRec) then
  begin
    try
      repeat
        Item := Directory + '\' + FindRec.Name;
        if (FindRec.Attributes and DirectoryFlag) <> 0 then
        begin
          if (FindRec.Name <> '.') and (FindRec.Name <> '..') then
            DelTree(Item, True, True, True);
        end
        else if Copy(FindRec.Name, 1, 5) <> 'unins' then
          RemoveFileLater(Item);
      until not FindNext(FindRec);
    finally
      FindClose(FindRec);
    end;
  end;
  RemoveDir(Directory);
end;

procedure StopProgram(ExePath: String);
var
  ResultCode: Integer;
  Attempt: Integer;
begin
  if CheckForMutexes('Local\FileUnlockRetry.Instance.v1') then
    Log('StopProgram: program is running')
  else
    Log('StopProgram: program is not running');
  if FileExists(ExePath) then
  begin
    Log('StopProgram: shutdown requested');
    Exec(ExePath, '--shutdown', '', SW_HIDE, ewWaitUntilTerminated, ResultCode);
    Log(Format('StopProgram: shutdown exit code %d', [ResultCode]));
  end
  else
    Log('StopProgram: executable not found');
  for Attempt := 1 to 20 do
  begin
    if not CheckForMutexes('Local\FileUnlockRetry.Instance.v1') then
      Break;
    Sleep(250);
  end;
  if CheckForMutexes('Local\FileUnlockRetry.Instance.v1') then
    Log('StopProgram: program still running after 5000 ms')
  else
    Log(Format('StopProgram: program closed after %d ms', [(Attempt - 1) * 250]));
  Exec(ExpandConstant('{sys}\taskkill.exe'), '/IM {#AppExe} /T /F', '', SW_HIDE,
       ewWaitUntilTerminated, ResultCode);
  Log(Format('StopProgram: taskkill exit code %d', [ResultCode]));
  Sleep(500);
end;

function InitializeSetup(): Boolean;
var
  OldDir: String;
  OldExe: String;
begin
  Result := True;
  if not RegQueryStringValue(HKLM64,
       'Software\Microsoft\Windows\CurrentVersion\Uninstall\{#AppId}_is1',
       'InstallLocation', OldDir) then
    OldDir := ExpandConstant('{autopf}\FileUnlockRetry');
  OldExe := AddBackslash(OldDir) + '{#AppExe}';
  StopProgram(OldExe);
end;

function InitializeUninstall(): Boolean;
begin
  Result := True;
  StopProgram(ExpandConstant('{app}\{#AppExe}'));
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
begin
  if CurUninstallStep = usPostUninstall then
    RemoveAppFolder();
end;
