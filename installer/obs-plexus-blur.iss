#ifndef AppVersion
  #define AppVersion "1.1.0"
#endif

#define AppName "OBS Plexus Blur"
#define AppPublisher "Plexus Forge"
#define AppURL "https://github.com/Marek-Codex/obs-plexus-blur"
#define StageRoot "..\dist\stage"

[Setup]
AppId={{6B75B05D-8F10-439E-9D9C-538A5C15AF46}
AppName={#AppName}
AppVersion={#AppVersion}
AppPublisher={#AppPublisher}
AppPublisherURL={#AppURL}
AppSupportURL={#AppURL}
DefaultDirName={commonappdata}\obs-studio\plugins\obs-plexus-blur
DisableDirPage=yes
DisableProgramGroupPage=yes
OutputDir=..\dist
OutputBaseFilename=obs-plexus-blur-{#AppVersion}-windows-x64-installer
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
LicenseFile={#StageRoot}\LICENSE
PrivilegesRequired=admin
UninstallDisplayName={#AppName} {#AppVersion}

[Files]
Source: "{#StageRoot}\obs-plexus-blur\bin\64bit\obs-plexus-blur.dll"; DestDir: "{app}\bin\64bit"; Flags: ignoreversion
Source: "{#StageRoot}\obs-plexus-blur\data\locale\en-US.ini"; DestDir: "{app}\data\locale"; Flags: ignoreversion
Source: "{#StageRoot}\obs-plexus-blur\data\shaders\*.effect"; DestDir: "{app}\data\shaders"; Flags: ignoreversion
Source: "{#StageRoot}\LICENSE"; DestDir: "{app}"; Flags: ignoreversion

[Code]
function InitializeSetup(): Boolean;
var
  ResultCode: Integer;
begin
  Result := True;
  if Exec('tasklist.exe', '/FI "IMAGENAME eq obs64.exe" /NH', '', SW_HIDE, ewWaitUntilTerminated, ResultCode) then
  begin
    // Non-blocking check; OBS should be closed before replacing the module DLL.
  end;
end;
