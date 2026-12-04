; Compile with Inno Setup 7 after building SCREEN and preparing build\offline.
#define BuildVersion "2026.12.4"

[Setup]
AppId={{752D41E9-218F-490F-BE56-D45906BC9C39}
AppName=SCREEN
AppVersion={#BuildVersion}
DefaultDirName={localappdata}\Programs\SCREEN
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
DisableProgramGroupPage=yes
UninstallDisplayIcon={app}\SCREEN.exe
SetupIconFile=design\SCREEN.ico
OutputDir=dist
OutputBaseFilename=SCREEN-Setup-x64
Compression=lzma2/fast
SolidCompression=yes

[Languages]
Name: "zh"; MessagesFile: "compiler:Languages\ChineseSimplified.isl"
Name: "en"; MessagesFile: "compiler:Default.isl"

[Files]
Source: "build\SCREEN.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "build\offline\*"; DestDir: "{app}\offline"; Excludes: "screen-ocr.exe,tesseract.exe,\tessdata\*,ch_ppocr_mobile_v2.0_cls_mobile.onnx,*.pyc"; Flags: ignoreversion recursesubdirs

[InstallDelete]
Type: files; Name: "{app}\offline\screen-ocr.exe"

[Icons]
Name: "{userprograms}\SCREEN"; Filename: "{app}\SCREEN.exe"

[Run]
Filename: "{app}\SCREEN.exe"; Description: "{cm:LaunchProgram,SCREEN}"; Flags: nowait postinstall skipifsilent

[Code]
procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
var
  Command: String;
  RunKey: String;
begin
  if CurUninstallStep = usUninstall then begin
    RunKey := 'Software\Microsoft\Windows\CurrentVersion\Run';
    if RegQueryStringValue(HKCU, RunKey, 'SCREEN', Command) then
      if CompareText(Command, '"' + ExpandConstant('{app}\SCREEN.exe') + '" --background') = 0 then
        RegDeleteValue(HKCU, RunKey, 'SCREEN');
  end;
end;
