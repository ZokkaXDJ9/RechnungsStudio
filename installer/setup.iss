; Inno-Setup-Skript für RechnungsStudio
; Erzeugen über .\build-release.ps1 (übergibt Version und erzeugt build\Lizenzbedingungen.txt)

#define AppName "RechnungsStudio"
; Die Version wird von build-release.ps1 aus CMakeLists.txt übergeben (/DAppVersion=...).
#ifndef AppVersion
  #error AppVersion aus CMakeLists.txt muss per /DAppVersion gesetzt werden.
#endif
#define AppExe "RechnungsStudio.exe"

[Setup]
AppId={{8F3C2A51-6B7D-4E2A-9C1B-5A7E3D9F0B12}
AppName={#AppName}
AppVersion={#AppVersion}
AppVerName={#AppName} {#AppVersion}
AppPublisher=Zetalon Studios
AppPublisherURL=https://zetalon-studios.com
AppSupportURL=https://github.com/ZokkaXDJ9/RechnungsStudio
AppUpdatesURL=https://github.com/ZokkaXDJ9/RechnungsStudio/releases
AppComments=Rechnungsprogramm mit PDF/A, ZUGFeRD und XRechnung
DefaultDirName={autopf}\{#AppName}
DefaultGroupName={#AppName}
DisableProgramGroupPage=yes
OutputDir=..\dist
OutputBaseFilename={#AppName}-Setup-{#AppVersion}
SetupIconFile=..\resources\app.ico
UninstallDisplayIcon={app}\{#AppExe}
UninstallDisplayName={#AppName}
Compression=lzma2/ultra64
SolidCompression=yes
WizardStyle=modern
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
LicenseFile=..\build\Lizenzbedingungen.txt
InfoBeforeFile=LIESMICH.txt
VersionInfoVersion={#AppVersion}
VersionInfoDescription={#AppName} Setup

[Languages]
Name: "german"; MessagesFile: "compiler:Languages\German.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"
Name: "protectedfolders"; Description: "RechnungsStudio Schreibzugriff auf geschützte Ordner wie Dokumente erlauben"; GroupDescription: "Windows-Sicherheit"; Flags: unchecked; Check: CanAllowProtectedFolders

[Files]
Source: "..\dist\RechnungsStudio\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{autoprograms}\{#AppName}"; Filename: "{app}\{#AppExe}"
Name: "{autodesktop}\{#AppName}"; Filename: "{app}\{#AppExe}"; Tasks: desktopicon

[Run]
Filename: "{app}\{#AppExe}"; Description: "{cm:LaunchProgram,{#AppName}}"; Flags: nowait postinstall skipifsilent
; Neustart nach einem Update aus dem Programm heraus. Bei Installation für alle Benutzer (erhöhte Rechte)
; startet explorer.exe das Programm ohne erhöhte Rechte im Kontext des angemeldeten Benutzers.
Filename: "{app}\{#AppExe}"; Flags: nowait; Check: IsRelaunch and not IsAdminInstallMode
Filename: "{win}\explorer.exe"; Parameters: """{app}\{#AppExe}"""; Flags: nowait; Check: IsRelaunch and IsAdminInstallMode

[Code]
const
  DefenderGrantKey = 'Software\Zetalon Studios\RechnungsStudio';
  DefenderGrantValue = 'ControlledFolderAccessApp';

function CanAllowProtectedFolders: Boolean;
begin
  Result := IsAdminInstallMode and not WizardSilent and
    (CompareText(ExpandConstant('{app}'), ExpandConstant('{commonpf}\{#AppName}')) = 0);
end;

function DefenderCommand(const Script: String; var ExitCode: Integer): Boolean;
begin
  Result := Exec(ExpandConstant('{sys}\WindowsPowerShell\v1.0\powershell.exe'),
    '-NoProfile -NonInteractive -Command "$ErrorActionPreference=''Stop''; ' + Script + '"',
    '', SW_HIDE, ewWaitUntilTerminated, ExitCode);
end;

procedure CurStepChanged(CurStep: TSetupStep);
var
  AppPath: String;
  ExitCode: Integer;
begin
  if (CurStep <> ssPostInstall) or not CanAllowProtectedFolders or
    not WizardIsTaskSelected('protectedfolders') then Exit;

  AppPath := ExpandConstant('{app}\{#AppExe}');
  if DefenderCommand('$app = ''' + AppPath + '''; ' +
      'if ((Get-MpPreference).ControlledFolderAccessAllowedApplications -contains $app) { exit 10 }; ' +
      'Add-MpPreference -ControlledFolderAccessAllowedApplications $app; ' +
      'if ((Get-MpPreference).ControlledFolderAccessAllowedApplications -notcontains $app) { exit 1 }', ExitCode) then
  begin
    if ExitCode = 10 then Exit;
    if ExitCode = 0 then
    begin
      RegWriteStringValue(HKLM64, DefenderGrantKey, DefenderGrantValue, AppPath);
      Exit;
    end;
  end;
  MsgBox('Windows hat die Freigabe für geschützte Ordner nicht bestätigt. Sie können einen anderen Zielordner wählen.',
    mbInformation, MB_OK);
end;

function IsRelaunch: Boolean;
begin
  Result := ExpandConstant('{param:relaunch|0}') = '1';
end;

function InitializeSetup: Boolean;
var
  I: Integer;
begin
  // Beim Update aus dem Programm heraus warten, bis RechnungsStudio beendet ist (max. 15 Sekunden)
  if ExpandConstant('{param:updatefromapp|0}') = '1' then
  begin
    I := 0;
    while CheckForMutexes('RechnungsStudioRunning') and (I < 60) do
    begin
      Sleep(250);
      I := I + 1;
    end;
  end;
  Result := not CheckForMutexes('RechnungsStudioRunning');
  if not Result then
    SuppressibleMsgBox('Bitte schließen Sie alle geöffneten RechnungsStudio-Fenster und starten Sie das Setup erneut.',
      mbError, MB_OK, IDOK);
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
var
  AppPath: String;
  ExitCode: Integer;
begin
  if CurUninstallStep = usPostUninstall then
  begin
    if IsAdminInstallMode and RegQueryStringValue(HKLM64, DefenderGrantKey, DefenderGrantValue, AppPath) and
      (CompareText(AppPath, ExpandConstant('{commonpf}\{#AppName}\{#AppExe}')) = 0) and
      (CompareText(AppPath, ExpandConstant('{app}\{#AppExe}')) = 0) then
    begin
      if DefenderCommand('$app = ''' + AppPath + '''; ' +
        'if ((Get-MpPreference).ControlledFolderAccessAllowedApplications -contains $app) { ' +
        'Remove-MpPreference -ControlledFolderAccessAllowedApplications $app }', ExitCode) and (ExitCode = 0) then
        RegDeleteValue(HKLM64, DefenderGrantKey, DefenderGrantValue);
    end;
    SuppressibleMsgBox('Ihre Rechnungsdaten und das Rechnungsarchiv wurden NICHT gelöscht, da Rechnungen gesetzlich ' +
      '8 Jahre aufbewahrt werden müssen (§ 14b UStG, § 147 AO).' + #13#10#13#10 +
      'Speicherort: ' + ExpandConstant('{userappdata}\{#AppName}'), mbInformation, MB_OK, IDOK);
  end;
end;
