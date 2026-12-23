#ifndef AppVersion
  #define AppVersion "1.1.1"
#endif
#ifndef StageRoot
  #define StageRoot "..\dist\stage"
#endif
#ifndef OutputDir
  #define OutputDir "..\dist"
#endif

#define AppName "OBS Plexus Blur"
#define AppPublisher "Plexus Forge"
#define AppURL "https://github.com/Marek-Codex/obs-plexus-blur"
#define AppId "{6B75B05D-8F10-439E-9D9C-538A5C15AF46}"

[Setup]
AppId={{6B75B05D-8F10-439E-9D9C-538A5C15AF46}
AppName={#AppName}
AppVersion={#AppVersion}
AppPublisher={#AppPublisher}
AppPublisherURL={#AppURL}
AppSupportURL={#AppURL}
LicenseFile=..\LICENSE
DefaultDirName={autopf}\OBS Plexus Blur
UsePreviousAppDir=no
DisableDirPage=yes
DisableProgramGroupPage=yes
; Keep ProgramData\obs-studio\plugins\obs-plexus-blur\ clean (DLL + data only).
UninstallFilesDir={autopf}\OBS Plexus Blur
UninstallDisplayName={#AppName} {#AppVersion}
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
WizardStyle=modern
Compression=lzma2/max
SolidCompression=yes
OutputDir={#OutputDir}
OutputBaseFilename=obs-plexus-blur-{#AppVersion}-windows-x64-installer

[Files]
Source: "{#StageRoot}\obs-plexus-blur\obs-plexus-blur.dll"; DestDir: "{commonappdata}\obs-studio\plugins\obs-plexus-blur"; Flags: ignoreversion
Source: "{#StageRoot}\obs-plexus-blur\data\locale\en-US.ini"; DestDir: "{commonappdata}\obs-studio\plugins\obs-plexus-blur\data\locale"; Flags: ignoreversion
Source: "{#StageRoot}\obs-plexus-blur\data\shaders\*.effect"; DestDir: "{commonappdata}\obs-studio\plugins\obs-plexus-blur\data\shaders"; Flags: ignoreversion
Source: "{#StageRoot}\LICENSE"; DestDir: "{app}"; Flags: ignoreversion

[UninstallDelete]
Type: filesandordirs; Name: "{commonappdata}\obs-studio\plugins\obs-plexus-blur"
Type: filesandordirs; Name: "{app}"

[Code]
function IsObsRunning(): Boolean;
var
  ResultCode: Integer;
begin
  Result := Exec(
    ExpandConstant('{cmd}'),
    '/C tasklist /FI "IMAGENAME eq obs64.exe" 2>nul | find /I "obs64.exe" >nul',
    '',
    SW_HIDE,
    ewWaitUntilTerminated,
    ResultCode
  ) and (ResultCode = 0);
end;

function WaitForObsClosed(ActionText: String; IsSilent: Boolean): Boolean;
begin
  while IsObsRunning() do
  begin
    if IsSilent then
    begin
      Result := False;
      Exit;
    end;
    if MsgBox(
      'OBS Studio is currently running.' + #13#10 + #13#10 +
      'Please close OBS Studio and click Retry to continue ' + ActionText + ', or Cancel to exit.',
      mbError,
      MB_RETRYCANCEL
    ) = IDCANCEL then
    begin
      Result := False;
      Exit;
    end;
  end;
  Result := True;
end;

procedure CleanupLegacyPlugin(PluginDir, DllName: String);
var
  LegacyBin: String;
  BinDir: String;
begin
  if not FileExists(PluginDir + '\' + DllName) then
    Exit;

  LegacyBin := PluginDir + '\bin\64bit';
  if FileExists(LegacyBin + '\' + DllName) then
    DeleteFile(LegacyBin + '\' + DllName);
  if DirExists(LegacyBin) then
    RemoveDir(LegacyBin);
  BinDir := PluginDir + '\bin';
  if DirExists(BinDir) then
    RemoveDir(BinDir);
  if FileExists(PluginDir + '\LICENSE') then
    DeleteFile(PluginDir + '\LICENSE');
  if CompareText(ExpandConstant('{app}'), PluginDir) <> 0 then
  begin
    if FileExists(PluginDir + '\unins000.exe') then
      DeleteFile(PluginDir + '\unins000.exe');
    if FileExists(PluginDir + '\unins000.dat') then
      DeleteFile(PluginDir + '\unins000.dat');
  end;
end;

function InitializeSetup(): Boolean;
var
  ExistingVer: String;
  UninstallKey: String;
  NewDll: String;
  LegacyDll: String;
begin
  Result := WaitForObsClosed('installing', WizardSilent());
  if not Result then Exit;

  UninstallKey := 'SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\{#AppId}_is1';
  NewDll := ExpandConstant('{commonappdata}\obs-studio\plugins\obs-plexus-blur\obs-plexus-blur.dll');
  LegacyDll := ExpandConstant('{commonappdata}\obs-studio\plugins\obs-plexus-blur\bin\64bit\obs-plexus-blur.dll');

  if RegQueryStringValue(HKLM, UninstallKey, 'DisplayVersion', ExistingVer) then
  begin
    if not WizardSilent() then
    begin
      if MsgBox(
        '{#AppName} v' + ExistingVer + ' is already installed.' + #13#10 + #13#10 +
        'Do you want to repair/update it to v{#AppVersion}?',
        mbConfirmation,
        MB_YESNO
      ) = IDNO then
      begin
        Result := False;
        Exit;
      end;
    end;
  end
  else if (FileExists(NewDll) or FileExists(LegacyDll)) and (not WizardSilent()) then
  begin
    if MsgBox(
      'An existing manual installation of OBS Plexus Blur was detected.' + #13#10 + #13#10 +
      'Continue to replace it with v{#AppVersion}?',
      mbConfirmation,
      MB_YESNO
    ) = IDNO then
    begin
      Result := False;
      Exit;
    end;
  end;
end;

procedure CurStepChanged(CurStep: TSetupStep);
begin
  if CurStep = ssPostInstall then
    CleanupLegacyPlugin(ExpandConstant('{commonappdata}\obs-studio\plugins\obs-plexus-blur'), 'obs-plexus-blur.dll');
end;

function InitializeUninstall(): Boolean;
begin
  Result := WaitForObsClosed('uninstalling', UninstallSilent());
end;
