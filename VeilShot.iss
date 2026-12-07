; Compile with Inno Setup 7 after building VeilShot and preparing build\offline.
#define BuildVersion "2026.12.4"

[Setup]
AppId={{752D41E9-218F-490F-BE56-D45906BC9C39}
AppName=VeilShot
AppMutex=Local\VeilShot.Desktop.Home,Local\SCREEN.Desktop.Home
AppVersion={#BuildVersion}
DefaultDirName={localappdata}\Programs\VeilShot
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
DisableProgramGroupPage=yes
ShowLanguageDialog=yes
UninstallDisplayIcon={app}\VeilShot.exe
SetupIconFile=design\VeilShot.ico
OutputDir=dist
OutputBaseFilename=VeilShot-Setup-x64
Compression=lzma2/fast
SolidCompression=yes

[Languages]
Name: "zhcn"; MessagesFile: "compiler:Languages\ChineseSimplified.isl"
Name: "en"; MessagesFile: "compiler:Default.isl"

[CustomMessages]
en.ScreenshotFolderTitle=Screenshot Save Location
en.ScreenshotFolderDescription=Choose where VeilShot saves screenshots
en.ScreenshotFolderHelp=You can change this folder later in System Settings.
en.InvalidScreenshotFolder=Choose a full screenshot folder path shorter than 260 characters.
zhcn.ScreenshotFolderTitle=截图保存位置
zhcn.ScreenshotFolderDescription=请选择 VeilShot 的截图保存文件夹
zhcn.ScreenshotFolderHelp=安装后，可在系统设置中更改保存位置。
zhcn.InvalidScreenshotFolder=请选择一个完整的截图文件夹路径，长度须少于 260 个字符。

[Files]
Source: "build\VeilShot.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "build\offline\*"; DestDir: "{app}\offline"; Excludes: "screen-qr.exe,screen-ocr.exe,tesseract.exe,\tessdata\*,ch_ppocr_mobile_v2.0_cls_mobile.onnx,*.pyc"; Flags: ignoreversion recursesubdirs

[Dirs]
Name: "{code:ScreenshotFolder}"; Flags: uninsneveruninstall

[Registry]
Root: HKCU; Subkey: "Software\VeilShot"; ValueType: string; ValueName: "ScreenshotSaveFolder"; ValueData: "{code:ScreenshotFolder}"
; Match the app's InterfaceLanguage values and retain any existing preference.
Root: HKCU; Subkey: "Software\VeilShot"; ValueType: dword; ValueName: "InterfaceLanguage"; ValueData: "1"; Languages: zhcn; Flags: createvalueifdoesntexist
Root: HKCU; Subkey: "Software\VeilShot"; ValueType: dword; ValueName: "InterfaceLanguage"; ValueData: "0"; Languages: en; Flags: createvalueifdoesntexist

[InstallDelete]
Type: files; Name: "{app}\SCREEN.exe"
Type: files; Name: "{app}\offline\screen-qr.exe"
Type: files; Name: "{app}\offline\screen-ocr.exe"
Type: files; Name: "{userprograms}\SCREEN.lnk"

[Icons]
Name: "{userprograms}\VeilShot"; Filename: "{app}\VeilShot.exe"
Name: "{userdesktop}\VeilShot"; Filename: "{app}\VeilShot.exe"

[Run]
Filename: "{app}\VeilShot.exe"; Description: "{cm:LaunchProgram,VeilShot}"; Flags: nowait postinstall skipifsilent

[Code]
const
  RunKey = 'Software\Microsoft\Windows\CurrentVersion\Run';
  SettingsKey = 'Software\VeilShot';
  ScreenshotFolderValue = 'ScreenshotSaveFolder';

var
  ScreenshotFolderPage: TInputDirWizardPage;
  LastDefaultFolder: String;
  HasSavedScreenshotFolder: Boolean;

function DefaultScreenshotFolder: String;
begin
  Result := AddBackslash(WizardDirValue) + 'VeilShot';
end;

procedure InitializeWizard;
var
  SavedFolder: String;
begin
  ScreenshotFolderPage := CreateInputDirPage(wpSelectDir,
    CustomMessage('ScreenshotFolderTitle'), CustomMessage('ScreenshotFolderDescription'),
    CustomMessage('ScreenshotFolderHelp'), False, 'VeilShot');
  ScreenshotFolderPage.Add('');
  HasSavedScreenshotFolder := RegQueryStringValue(HKCU, SettingsKey, ScreenshotFolderValue, SavedFolder);
  if not HasSavedScreenshotFolder then
    HasSavedScreenshotFolder := RegQueryStringValue(HKCU, 'Software\SCREEN', ScreenshotFolderValue, SavedFolder);
  HasSavedScreenshotFolder := HasSavedScreenshotFolder and (Trim(SavedFolder) <> '');
  LastDefaultFolder := DefaultScreenshotFolder;
  if HasSavedScreenshotFolder then
    ScreenshotFolderPage.Values[0] := SavedFolder
  else
    ScreenshotFolderPage.Values[0] := LastDefaultFolder;
end;

procedure CurPageChanged(CurPageID: Integer);
begin
  if CurPageID = ScreenshotFolderPage.ID then
    if not HasSavedScreenshotFolder and (ScreenshotFolderPage.Values[0] = LastDefaultFolder) then begin
      LastDefaultFolder := DefaultScreenshotFolder;
      ScreenshotFolderPage.Values[0] := LastDefaultFolder;
    end;
end;

function ScreenshotFolder(Param: String): String;
begin
  Result := Trim(ScreenshotFolderPage.Values[0]);
  if not HasSavedScreenshotFolder and (Result = LastDefaultFolder) then
    Result := DefaultScreenshotFolder;
  Result := RemoveBackslashUnlessRoot(Result);
end;

function NextButtonClick(CurPageID: Integer): Boolean;
var
  Path, Drive: String;
begin
  Result := True;
  if CurPageID <> ScreenshotFolderPage.ID then exit;
  Path := ScreenshotFolder('');
  Drive := ExtractFileDrive(Path);
  Result := (Drive <> '') and (Length(Path) < 260) and
    ((Length(Drive) > 2) or ((Length(Path) >= 3) and (Path[3] = '\')));
  if not Result then
    SuppressibleMsgBox(CustomMessage('InvalidScreenshotFolder'), mbError, MB_OK, IDOK);
end;

procedure CurStepChanged(CurStep: TSetupStep);
var
  Command: String;
begin
  if CurStep = ssPostInstall then
    if RegQueryStringValue(HKCU, RunKey, 'SCREEN', Command) then
      if CompareText(Command, '"' + ExpandConstant('{app}\SCREEN.exe') + '" --background') = 0 then
        if RegWriteStringValue(HKCU, RunKey, 'VeilShot', '"' + ExpandConstant('{app}\VeilShot.exe') + '" --background') then
          RegDeleteValue(HKCU, RunKey, 'SCREEN');
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
var
  Command: String;
begin
  if CurUninstallStep = usUninstall then begin
    if RegQueryStringValue(HKCU, RunKey, 'VeilShot', Command) then
      if CompareText(Command, '"' + ExpandConstant('{app}\VeilShot.exe') + '" --background') = 0 then
        RegDeleteValue(HKCU, RunKey, 'VeilShot');
  end;
end;
