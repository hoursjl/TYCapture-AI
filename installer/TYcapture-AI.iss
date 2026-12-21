#ifndef AppVersion
  #error AppVersion must be passed by package-release.ps1
#endif

[Setup]
AppId={{5D8E0FD6-BE79-40D8-AC49-2C6D90FED66D}
AppName=TYcapture-AI
AppVersion={#AppVersion}
AppPublisher=TYcapture-AI
AppPublisherURL=https://github.com/hoursjl/TYCapture-AI
AppUpdatesURL=https://github.com/hoursjl/TYCapture-AI/releases
DefaultDirName={localappdata}\Programs\TYcapture-AI
UsePreviousAppDir=yes
; Keep upgrades in Chinese even after an English installation.
UsePreviousLanguage=no
DisableDirPage=auto
DefaultGroupName=TYcapture-AI
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
CloseApplications=yes
CloseApplicationsFilter=TYcapture-AI.exe
RestartApplications=no
SetupIconFile=..\assets\icons\icon-b-aperture.ico
UninstallDisplayIcon={app}\TYcapture-AI.exe
OutputBaseFilename=TYcapture-AI-Setup-{#AppVersion}-x64
VersionInfoVersion={#AppVersion}
Compression=lzma2
SolidCompression=yes
WizardStyle=modern

[Languages]
Name: "chinesesimplified"; MessagesFile: "ChineseSimplified.isl"

[Files]
Source: "..\build\TYcapture-AI-{#AppVersion}.exe"; DestDir: "{app}"; DestName: "TYcapture-AI.exe"; Flags: ignoreversion
Source: "..\assets\help\TYcapture-AI-manual.docx"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\assets\ai\THIRD-PARTY-NOTICES.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\CHANGELOG.md"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{autoprograms}\TYcapture-AI"; Filename: "{app}\TYcapture-AI.exe"; WorkingDir: "{app}"
Name: "{userdesktop}\TYcapture-AI"; Filename: "{app}\TYcapture-AI.exe"; WorkingDir: "{app}"

[Run]
Filename: "{app}\TYcapture-AI.exe"; WorkingDir: "{app}"; Description: "{cm:LaunchProgram,TYcapture-AI}"; Flags: nowait postinstall skipifsilent

[Code]
const
  CaptureWindowClass = 'TYcaptureAIWindow';
  CaptureCloseMessageName = 'TYcapture-AI.Setup.RequestClose.v1';
  CaptureCloseAccepted = 1;
  CaptureCloseBusy = 2;
  CloseWindowMessage = $0010;
  AbortIfHung = $0002;

function FindCaptureWindow(Parent, Previous: HWND; ClassName: String; WindowName: LongWord): HWND;
  external 'FindWindowExW@user32.dll stdcall';
function RegisterCaptureMessage(Name: String): LongWord;
  external 'RegisterWindowMessageW@user32.dll stdcall';
function SendCaptureMessage(Window: HWND; MessageId, WParam, LParam, Flags, Timeout: LongWord;
  var MessageResult: LongWord): LongWord;
  external 'SendMessageTimeoutW@user32.dll stdcall';
function PostCaptureMessage(Window: HWND; MessageId, WParam, LParam: LongWord): Boolean;
  external 'PostMessageW@user32.dll stdcall';
function IsCaptureWindow(Window: HWND): Boolean;
  external 'IsWindow@user32.dll stdcall';
function GetMonotonicTime: Int64;
  external 'GetTickCount64@kernel32.dll stdcall';

function HasCloseApplicationsFlag: Boolean;
var
  Index: Integer;
begin
  Result := False;
  for Index := 1 to ParamCount do
  begin
    if CompareText(ParamStr(Index), '/CLOSEAPPLICATIONS') = 0 then
      Result := True
    else if CompareText(ParamStr(Index), '/NOCLOSEAPPLICATIONS') = 0 then
      Result := False;
  end;
end;

function RequestCaptureClose(Window: HWND; MessageId: LongWord): Boolean;
var
  Reply: LongWord;
begin
  Result := False;
  if SendCaptureMessage(Window, MessageId, 0, 0, AbortIfHung, 1500, Reply) = 0 then
    Exit;
  if Reply = CaptureCloseBusy then
    Exit;
  if Reply = CaptureCloseAccepted then
  begin
    Result := True;
    Exit;
  end;
  // Legacy builds respond to the normal close message.
  if Reply = 0 then
    Result := PostCaptureMessage(Window, CloseWindowMessage, 0, 0);
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
var
  Window: HWND;
  CloseMessageId: LongWord;
  Deadline: Int64;
begin
  Result := '';
  Window := FindCaptureWindow(0, 0, CaptureWindowClass, 0);
  if Window = 0 then
    Exit;

  Result := 'TYcapture-AI 仍在运行。请结束录像和截图任务，关闭程序后重试。';
  if WizardSilent then
  begin
    if not HasCloseApplicationsFlag then
      Exit;
  end
  else if MsgBox('检测到 TYcapture-AI 正在运行。是否自动关闭后继续安装？' + #13#10 +
    '请先结束正在进行的录像和截图任务。', mbConfirmation, MB_YESNO or MB_DEFBUTTON2) <> IDYES then
    Exit;

  CloseMessageId := RegisterCaptureMessage(CaptureCloseMessageName);
  if CloseMessageId = 0 then
    Exit;
  Deadline := GetMonotonicTime + 10000;
  while (Window <> 0) and (GetMonotonicTime < Deadline) do
  begin
    if IsCaptureWindow(Window) and not RequestCaptureClose(Window, CloseMessageId) then
      Exit;
    while IsCaptureWindow(Window) and (GetMonotonicTime < Deadline) do
      Sleep(100);
    Window := FindCaptureWindow(0, 0, CaptureWindowClass, 0);
  end;
  if Window = 0 then
    Result := '';
end;
