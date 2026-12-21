#define Product "FlashCopy"
#define AppVer GetStringFileInfo(Payload + "\FlashCopy.exe", "ProductVersion")
[Setup]
AppId={{32BA4751-E2D7-4EEB-B66E-445C9E37C093}
AppName={#Product}
AppVersion={#AppVer}
AppPublisher=S. Tech Studio
AppPublisherURL=https://github.com/Subhan-Haider/FlashCopy
AppUpdatesURL=https://github.com/Subhan-Haider/FlashCopy/releases
AppSupportURL=https://github.com/Subhan-Haider/FlashCopy/issues
AppCopyright=Copyright (c) 2026 S. Tech Studio
VersionInfoVersion={#AppVer}.1
VersionInfoCompany=S. Tech Studio
VersionInfoDescription=FlashCopy Setup
OutputBaseFilename=FlashCopySetup
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.19045
PrivilegesRequired=admin
PrivilegesRequiredOverridesAllowed=dialog
DefaultDirName={autopf}\FlashCopy
DisableDirPage=no
DisableProgramGroupPage=yes
DisableWelcomePage=no
WizardStyle=modern
WizardImageFile={#Payload}\wizard.bmp
WizardSmallImageFile={#Payload}\mark.bmp
SetupIconFile=flash.ico
UninstallDisplayIcon={app}\FlashCopy.exe
LicenseFile={#Payload}\agreement.txt
Compression=lzma2
SolidCompression=yes
ChangesAssociations=yes
RestartApplications=no
CloseApplications=no
#ifdef SignRelease
SignTool=fc
SignedUninstaller=yes
#endif

[Messages]
WelcomeLabel1=Welcome to FlashCopy Setup
WelcomeLabel2=FlashCopy {#AppVer}   |   S. Tech Studio%n%nTransfer files between drives, back up phone photos and update folders in one direction. Preview your changes and verify your copies.%n%nThis review build does not clone disks. Close FlashCopy before continuing.%n%nInstalling for all users needs administrator permission to write to Program Files. Choose the current user for a personal installation.
FinishedLabel=FlashCopy has been successfully installed.
FinishedLabelNoIcons=FlashCopy has been successfully installed.

[Tasks]
Name: "desktop"; Description: "Create a desktop shortcut"; GroupDescription: "Shortcuts"; Flags: unchecked
Name: "startmenu"; Description: "Create a Start Menu shortcut"; GroupDescription: "Shortcuts"; Flags: unchecked
Name: "explorer"; Description: "Add Copy with FlashCopy to File Explorer"; GroupDescription: "Windows integration"; Flags: unchecked
Name: "profiles"; Description: "Register FlashCopy for backup profiles (.fcb) in Open with"; GroupDescription: "Windows integration"; Flags: unchecked

[Files]
Source: "{#Payload}\FlashCopy.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Payload}\flashcopy-cli.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Payload}\LICENSE.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Payload}\EULA.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Payload}\README.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Payload}\THIRD_PARTY_NOTICES.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Payload}\RELEASE_NOTES.txt"; DestDir: "{app}"; Flags: ignoreversion

Source: "{#Payload}\verify-update.ps1"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{autodesktop}\FlashCopy"; Filename: "{app}\FlashCopy.exe"; Tasks: desktop
Name: "{autoprograms}\FlashCopy"; Filename: "{app}\FlashCopy.exe"; Tasks: startmenu

[Registry]
#define i
#sub ExplorerEntry
#define ClassName (i == 0 ? "*" : "Directory")
Root: HKA; Subkey: "Software\Classes\{#ClassName}\shell\FlashCopy.OpenTransfer"; ValueType: string; ValueData: "Copy with FlashCopy"; Flags: uninsdeletekey; Tasks: explorer
Root: HKA; Subkey: "Software\Classes\{#ClassName}\shell\FlashCopy.OpenTransfer"; ValueType: string; ValueName: "Icon"; ValueData: """{app}\FlashCopy.exe"",0"; Tasks: explorer
Root: HKA; Subkey: "Software\Classes\{#ClassName}\shell\FlashCopy.OpenTransfer\command"; ValueType: string; ValueData: """{app}\FlashCopy.exe"" ""%1"""; Tasks: explorer
#undef ClassName
#endsub
#for {i = 0; i < 2; i++} ExplorerEntry
Root: HKA; Subkey: "Software\Classes\FlashCopy.BackupProfile"; ValueType: string; ValueData: "FlashCopy backup profile"; Flags: uninsdeletekey; Tasks: profiles
Root: HKA; Subkey: "Software\Classes\FlashCopy.BackupProfile\DefaultIcon"; ValueType: string; ValueData: """{app}\FlashCopy.exe"",0"; Tasks: profiles
Root: HKA; Subkey: "Software\Classes\FlashCopy.BackupProfile\shell\open\command"; ValueType: string; ValueData: """{app}\FlashCopy.exe"" --backup-profile ""%1"""; Tasks: profiles
Root: HKA; Subkey: "Software\Classes\.fcb\OpenWithProgids"; ValueType: string; ValueName: "FlashCopy.BackupProfile"; ValueData: ""; Flags: uninsdeletevalue uninsdeletekeyifempty; Tasks: profiles

[Run]
Filename: "{app}\FlashCopy.exe"; Description: "Launch FlashCopy"; Flags: nowait postinstall skipifsilent unchecked runasoriginaluser
Filename: "{app}\RELEASE_NOTES.txt"; Description: "View release notes"; Flags: shellexec postinstall skipifsilent unchecked runasoriginaluser

[Code]
function InitializeSetup(): Boolean;
begin
  Result := not WizardSilent or (ExpandConstant('{param:ACCEPTLICENSE|NO}') = 'YES');
  if not Result then Log('Unattended installation requires /ACCEPTLICENSE=YES.');
end;

function DirIsEmpty(Dir: String): Boolean;
var Item: TFindRec;
begin
  Result := True;
  if FindFirst(AddBackslash(Dir) + '*', Item) then begin
    try
      repeat
        if (Item.Name <> '.') and (Item.Name <> '..') then begin
          Result := False;
          Break;
        end;
      until not FindNext(Item);
    finally
      FindClose(Item);
    end;
  end;
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
var
  Dir: String;
begin
  Result := '';
  Dir := WizardDirValue;
  if CompareText(Dir, ExpandConstant('{autopf}')) = 0 then begin
    Result := 'Select a dedicated FlashCopy folder.';
    Exit;
  end;
  if not WizardSilent and not WizardForm.LicenseAcceptedRadio.Checked then
    Result := 'Accept the license before installing.';
  if DirExists(Dir) and not DirIsEmpty(Dir) and
     not (FileExists(AddBackslash(Dir) + 'FlashCopy.exe') and
          FileExists(AddBackslash(Dir) + 'unins000.dat')) then
    Result := 'Choose a dedicated empty folder for FlashCopy.';
end;

procedure CurPageChanged(CurPageID: Integer);
begin
  Log(Format('FlashCopy wizard page %d', [CurPageID]));
end;

procedure CurUninstallStepChanged(Step: TUninstallStep);
begin
  if (Step = usPostUninstall) and not UninstallSilent and not IsAdminInstallMode then
    if MsgBox('Remove your local FlashCopy history and update preference? Keep these if another copy uses them. Your profiles and backups will remain.', mbConfirmation, MB_YESNO or MB_DEFBUTTON2) = IDYES then begin
      DeleteFile(ExpandConstant('{localappdata}\FlashCopy\history.txt'));
      RegDeleteValue(HKCU, 'Software\S. Tech Studio\FlashCopy', 'CheckStable');
      RegDeleteKeyIfEmpty(HKCU, 'Software\S. Tech Studio\FlashCopy');
    end;
end;
