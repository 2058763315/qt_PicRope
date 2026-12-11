; =====================================================================
;  图绳 PicRope 安装包脚本（Inno Setup 6）
;  通常由 package.ps1 -Installer 调用；也可手动编译：
;      ISCC.exe installer\PicRope.iss
;  可覆盖：/DMyAppVersion=1.1.8  /DSourceDir=...\dist\PicRope
; =====================================================================

#ifndef MyAppVersion
  #define MyAppVersion "1.1.8"
#endif
#ifndef SourceDir
  #define SourceDir "..\dist\PicRope"
#endif
#ifndef OutputDir
  #define OutputDir "..\dist"
#endif

#define MyAppName "图绳"
#define MyAppExeName "PicRope.exe"

[Setup]
AppId={{8F3B7C21-4D0A-4B7E-9C15-2E6A5D3F9B10}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppVerName={#MyAppName} {#MyAppVersion}
DefaultDirName={localappdata}\PicRope
DefaultGroupName={#MyAppName}
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
OutputDir={#OutputDir}
OutputBaseFilename=PicRope-{#MyAppVersion}-Setup
SetupIconFile=..\app.ico
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
UninstallDisplayIcon={app}\{#MyAppExeName}
UninstallDisplayName={#MyAppName}
CloseApplications=yes
RestartApplications=no
AllowNoIcons=yes

[Languages]
Name: "chinese"; MessagesFile: "languages\Chinese.isl"
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked
Name: "autostart"; Description: "{cm:AutoStart}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[CustomMessages]
chinese.AutoStart=开机时自动启动
english.AutoStart=Start automatically at login

[Files]
Source: "{#SourceDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"
Name: "{group}\{cm:UninstallProgram,{#MyAppName}}"; Filename: "{uninstallexe}"
Name: "{autodesktop}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; Tasks: desktopicon

[Registry]
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueType: string; ValueName: "PicRope"; ValueData: """{app}\{#MyAppExeName}"""; Flags: uninsdeletevalue; Tasks: autostart

[Run]
Filename: "{app}\{#MyAppExeName}"; Description: "{cm:LaunchProgram,{#MyAppName}}"; Flags: nowait postinstall skipifsilent

[Code]
// 检测 PicRope.exe 是否仍在运行
function IsAppRunning(): Boolean;
var
  ResultCode: Integer;
  Output: AnsiString;
  TmpFile: String;
begin
  Result := False;
  TmpFile := ExpandConstant('{tmp}\picrope_tasklist.txt');
  if Exec('cmd.exe', '/C tasklist /FI "IMAGENAME eq PicRope.exe" /NH > "' + TmpFile + '"',
          '', SW_HIDE, ewWaitUntilTerminated, ResultCode) then
  begin
    if LoadStringFromFile(TmpFile, Output) then
      Result := Pos('PicRope.exe', Output) > 0;
    DeleteFile(TmpFile);
  end;
end;

// 关闭正在运行的 PicRope：先优雅关闭，超时再强制结束，
// 避免卸载/升级时 exe 与 dll 被占用导致失败
procedure CloseRunningApp;
var
  ResultCode: Integer;
  I: Integer;
begin
  if not IsAppRunning then Exit;

  // 优雅关闭：向进程及其子进程发送 WM_CLOSE
  Exec('taskkill.exe', '/IM PicRope.exe /T', '', SW_HIDE, ewWaitUntilTerminated, ResultCode);

  // 轮询等待进程自行退出（最多 2 秒）
  for I := 1 to 20 do
  begin
    Sleep(100);
    if not IsAppRunning then Break;
  end;

  // 仍未退出则强制结束（托盘常驻窗口可能忽略 WM_CLOSE）
  if IsAppRunning then
    Exec('taskkill.exe', '/F /IM PicRope.exe /T', '', SW_HIDE, ewWaitUntilTerminated, ResultCode);

  Sleep(300);
end;

// 安装（含覆盖升级）前关闭运行中的程序
function InitializeSetup(): Boolean;
begin
  CloseRunningApp;
  Result := True;
end;

// 卸载前：若程序正在运行，提示用户是否终止；选“否”则取消卸载
function InitializeUninstall(): Boolean;
var
  Answer: Integer;
begin
  Result := True;
  if not IsAppRunning then Exit;

  // 静默卸载无法交互，直接结束进程
  if UninstallSilent() then
  begin
    CloseRunningApp;
    Exit;
  end;

  Answer := MsgBox('图绳 PicRope 正在运行。' + #13#10#13#10 +
                   '是否终止软件并继续卸载？' + #13#10 +
                   '选择“否”将取消卸载。',
                   mbConfirmation, MB_YESNO);
  if Answer <> IDYES then
  begin
    Result := False;        // 取消卸载
    Exit;
  end;

  CloseRunningApp;
  // 强制结束后仍未退出（例如进程无响应），取消卸载避免卸载失败
  if IsAppRunning then
  begin
    MsgBox('无法终止图绳 PicRope，卸载已取消。请手动退出软件后重试。',
           mbError, MB_OK);
    Result := False;
  end;
end;
