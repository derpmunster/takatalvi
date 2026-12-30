; The Windows installer of Takatalvi and Takatalvi FX (Inno Setup 6.7 or later). Adapted from TapparSAW's, MIT licence, see LICENSE.txt.
;
;   ISCC /DVersion=1.2.3 /DFiles=<gathered folder> /O<where to> setup.iss
;
; The gathered folder is the one that a test build's download is packed from:
;   FL Studio\Generators\Takatalvi\   FL Studio\Effects\Takatalvi FX\
;   Takatalvi.vst3\   Takatalvi FX.vst3\   Takatalvi.exe   Takatalvi FX.exe   and the guide and the licences
;
; Silent use:  Setup.exe /VERYSILENT /SUPPRESSMSGBOXES [/COMPONENTS="fl,vst3,app"] [/TASKS="desktopicon"] [/FL="C:\one|D:\two"] [/LOG="file"]
; Exit codes: 0 done, 7 nothing was changed (the log says why, a file in use for one), others as in Inno Setup's manual.

#ifndef Version
  #error Give the version: /DVersion=1.2.3
#endif
#ifndef Files
  #error Give the gathered folder: /DFiles=...
#endif
#define Name "Takatalvi"
#define FX Name + " FX"
#define Guide Name + " guide.html"
#define Pictures AddBackslash(SourcePath) + "pictures\"
#define List "Installed files.txt"
#define Slots 20
#define Copying "ignoreversion overwritereadonly uninsremovereadonly"

[Setup]
; Windows knows an installed version by it. PERMANENT
AppId={{A993A8D2-6AF6-43BE-96FF-63F741570AF2}
AppName={#Name}
AppVersion={#Version}
AppVerName={#Name} {#Version}
AppPublisher={#Name}
VersionInfoVersion={#Version}
VersionInfoDescription={#Name} installer
OutputBaseFilename={#Name}-{#Version}-Windows-Setup
SetupMutex={#Name} installer
MinVersion=10.0
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
Compression=lzma2/max
SolidCompression=yes
; One page of our own holds every choice
DefaultDirName={commonpf64}\{#Name}
DefaultGroupName={#Name}
DisableWelcomePage=yes
DisableDirPage=yes
DisableProgramGroupPage=yes
DisableReadyPage=yes
AlwaysShowComponentsList=no
ShowComponentSizes=no
UninstallDisplayName={#Name}
UninstallDisplayIcon={uninstallexe}
; A program that holds our files is named, never closed: FL Studio may have an unsaved song open. See Busy below
CloseApplications=no
RestartApplications=no
RestartIfNeededByRun=no
; Everything goes under Program Files, where only an administrator can plant a link. Left on, 6.7.1 also hands the guard to the app it opens on the last page
RedirectionGuard=no
SetupLogging=yes
SetupIconFile={#Pictures}takatalvi.ico
WizardStyle=modern dark hidebevels includetitlebar
WizardBackColor=#0D1424
WizardImageFile={#Pictures}wizard-*.png
WizardImageBackColor=none
WizardSmallImageFile={#Pictures}corner-*.png
WizardSmallImageBackColor=none

[Messages]
SetupWindowTitle=%1 installer
SetupAppTitle={#Name} {#Version} installer
UninstallAppTitle=Remove {#Name}
UninstallAppFullTitle=Remove %1
InstallingLabel=This takes a few seconds.
SetupAppRunningError=%1 is already open. Close it, then press OK.
FinishedHeadingLabel={#Name} is installed
ClickFinish=
ConfirmUninstall=Remove %1 from this computer?%n%nYour own presets, riffs and settings stay.
WizardUninstalling=Removing {#Name}
UninstallStatusLabel=This takes a few seconds.
StatusUninstalling=Removing files...
UninstalledAll=%1 was removed from this computer.

[Types]
Name: "all"; Description: "Everything"; Flags: iscustom

[Components]
Name: "fl"; Description: "FL Studio plugin"; Types: all
Name: "vst3"; Description: "VST3 plugin"; Types: all
Name: "app"; Description: "Standalone apps"; Types: all

[Tasks]
Name: "desktopicon"; Description: "Desktop shortcut"; Components: app; Flags: unchecked

; A folder that was there before us, such as a copy made by hand, is also taken away with our files, if nothing else is in it
[Dirs]
Name: "{app}"; Flags: uninsalwaysuninstall
Name: "{commoncf64}\VST3\{#Name}.vst3"; Components: vst3; Flags: uninsalwaysuninstall
Name: "{commoncf64}\VST3\{#Name}.vst3\Contents"; Components: vst3; Flags: uninsalwaysuninstall
Name: "{commoncf64}\VST3\{#Name}.vst3\Contents\x86_64-win"; Components: vst3; Flags: uninsalwaysuninstall
Name: "{commoncf64}\VST3\{#Name}.vst3\Contents\Resources"; Components: vst3; Flags: uninsalwaysuninstall
Name: "{commoncf64}\VST3\{#FX}.vst3"; Components: vst3; Flags: uninsalwaysuninstall
Name: "{commoncf64}\VST3\{#FX}.vst3\Contents"; Components: vst3; Flags: uninsalwaysuninstall
Name: "{commoncf64}\VST3\{#FX}.vst3\Contents\x86_64-win"; Components: vst3; Flags: uninsalwaysuninstall
Name: "{commoncf64}\VST3\{#FX}.vst3\Contents\Resources"; Components: vst3; Flags: uninsalwaysuninstall
#define I
#sub FLDir
Name: "{code:FLTarget|{#I}}\Generators\{#Name}"; Components: fl; Check: HasFL({#I}); Flags: uninsalwaysuninstall
Name: "{code:FLTarget|{#I}}\Effects\{#FX}"; Components: fl; Check: HasFL({#I}); Flags: uninsalwaysuninstall
#endsub
#for {I = 0; I < Slots; I++} FLDir

[Files]
#sub FLFiles
Source: "{#Files}\FL Studio\*"; DestDir: "{code:FLTarget|{#I}}"; Components: fl; Check: HasFL({#I}); Flags: {#Copying} recursesubdirs
#endsub
#for {I = 0; I < Slots; I++} FLFiles
Source: "{#Files}\{#Name}.vst3\*"; DestDir: "{commoncf64}\VST3\{#Name}.vst3"; Components: vst3; Flags: {#Copying} recursesubdirs
Source: "{#Files}\{#FX}.vst3\*"; DestDir: "{commoncf64}\VST3\{#FX}.vst3"; Components: vst3; Flags: {#Copying} recursesubdirs
Source: "{#Files}\*.exe"; DestDir: "{app}"; Components: app; Flags: {#Copying}
Source: "{#Files}\*"; DestDir: "{app}"; Excludes: "*.exe"; BeforeInstall: Remember; Flags: {#Copying}

[UninstallDelete]
Type: files; Name: "{app}\{#List}"

[Icons]
Name: "{group}\{#Name}"; Filename: "{app}\{#Name}.exe"; Components: app
Name: "{group}\{#FX}"; Filename: "{app}\{#FX}.exe"; Components: app
Name: "{group}\{#Name} guide"; Filename: "{app}\{#Guide}"
Name: "{commondesktop}\{#Name}"; Filename: "{app}\{#Name}.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\{#Name}.exe"; Description: "Open the app"; Components: app; Flags: postinstall nowait skipifsilent unchecked
Filename: "{app}\{#Guide}"; Description: "Open the guide"; Flags: postinstall shellexec nowait skipifsilent unchecked

[Code]
const
  Uninst = 'SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall';
var
  Page: TWizardPage;
  Choices: TNewCheckListBox;
  FLs, Chosen: TStringList;   // the FL Studio folders on the page in its order, and the ticked ones
  Shipped: TArrayOfString;    // what this version puts in our own folder

function CreateFile(Name: String; Access, Share, Security, Disposition, Flags: Cardinal; Template: THandle): THandle; external 'CreateFileW@kernel32.dll stdcall';
function CloseHandle(H: THandle): Boolean; external 'CloseHandle@kernel32.dll stdcall';
function RmStartSession(var Session: Cardinal; Flags: Cardinal; Key: String): Cardinal; external 'RmStartSession@rstrtmgr.dll stdcall delayload';
function RmEndSession(Session: Cardinal): Cardinal; external 'RmEndSession@rstrtmgr.dll stdcall delayload';
function RmRegisterResources(Session, Files: Cardinal; const Names: TArrayOfString; Apps, NoApps, Services, NoServices: Cardinal): Cardinal; external 'RmRegisterResources@rstrtmgr.dll stdcall delayload';
function RmGetList(Session: Cardinal; var Needed, Count: Cardinal; Infos: String; var Reasons: Cardinal): Cardinal; external 'RmGetList@rstrtmgr.dll stdcall delayload';

{ ---- FL Studio's folders ---- }

function IsFL(Dir: String): Boolean;
begin
  Result := FileExists(Dir + '\FL64.exe') and DirExists(Dir + '\Plugins\Fruity\Generators');
end;

function FLTarget(Slot: String): String;
begin
  Result := Chosen[StrToInt(Slot)] + '\Plugins\Fruity';
end;

function HasFL(Slot: Integer): Boolean;
begin
  Result := Slot < Chosen.Count;
end;

procedure AddFL(Dir: String);
begin
  Dir := RemoveBackslashUnlessRoot(Dir);
  if (FLs.Count < {#Slots}) and (FLs.IndexOf(Dir) < 0) and IsFL(Dir) then FLs.Add(Dir);
end;

procedure AddFLs(Dirs: String);
var A: TArrayOfString; N: Integer;
begin
  A := StringSplit(Dirs, ['|'], stExcludeEmpty);
  for N := 0 to GetArrayLength(A) - 1 do AddFL(A[N]);
end;

procedure FindFLs(Root: Integer);  // where FL Studio's own installer wrote down its folder
var Keys: TArrayOfString; N: Integer; S: String;
begin
  if RegGetSubkeyNames(Root, Uninst, Keys) then
    for N := 0 to GetArrayLength(Keys) - 1 do
      if (Pos('fl studio', Lowercase(Keys[N])) = 1) and RegQueryStringValue(Root, Uninst + '\' + Keys[N], 'UninstallString', S) then
        AddFL(ExtractFileDir(RemoveQuotes(S)));
end;

{ ---- Files in use ---- }

function InUse(Name: String): Boolean;  // could the file be replaced now? Asked by opening it for writing and deleting, which changes nothing
var H: THandle;
begin
  H := CreateFile(Name, $40010000, 7, 0, 3, 0, 0);
  Result := (H = THandle(-1)) and (DLLGetLastError = 32);
  if H <> THandle(-1) then CloseHandle(H);
end;

procedure FindInUse(Dir: String; Found: TStringList);
var R: TFindRec;
begin
  if FindFirst(Dir + '\*', R) then
  try
    repeat
      if R.Attributes and FILE_ATTRIBUTE_DIRECTORY = 0 then begin
        if (Pos('unins', R.Name) <> 1) and InUse(Dir + '\' + R.Name) then Found.Add(Dir + '\' + R.Name);  // the uninstaller itself is no hindrance
      end else if (R.Name <> '.') and (R.Name <> '..') then FindInUse(Dir + '\' + R.Name, Found);
    until not FindNext(R);
  finally
    FindClose(R);
  end;
end;

function Users(Files: TStringList): String;  // the names of the programs that use the files, as Windows knows them
var Names: TArrayOfString; Session, Needed, Count, Reasons: Cardinal; Infos, S: String; N: Integer;
begin
  Result := '';
  SetArrayLength(Names, Files.Count);
  for N := 0 to Files.Count - 1 do Names[N] := Files[N];
  try
    if RmStartSession(Session, 0, StringOfChar(#0, 33)) <> 0 then Exit;
    try
      Count := 16;
      Infos := StringOfChar(#0, 334 * Count);  // 334 characters to a program, its name from the 7th on
      if (RmRegisterResources(Session, Files.Count, Names, 0, 0, 0, 0) = 0) and (RmGetList(Session, Needed, Count, Infos, Reasons) = 0) then
        for N := 0 to Count - 1 do begin
          S := Copy(Infos, 334 * N + 7, 256);
          S := Copy(S, 1, Pos(#0, S) - 1);
          if (S <> '') and (Pos(S, Result) = 0) then begin
            if Result <> '' then Result := Result + ' and ';
            Result := Result + S;
          end;
        end;
    finally
      RmEndSession(Session);
    end;
  except
    Log('Windows could not say who uses the files: ' + GetExceptionMessage);
  end;
end;

function VST3Path(N: Integer): String;
begin
  if N = 0 then Result := '{#Name}' else Result := '{#FX}';
  Result := ExpandConstant('{commoncf64}\VST3\') + Result + '.vst3';
end;

function Busy(Home: String; FLDirs: TStringList; VST3: Boolean): String;  // which program must be closed first, or nothing
var Found: TStringList; N: Integer; S: String;
begin
  Result := '';
  Found := TStringList.Create;
  try
    FindInUse(Home, Found);
    for N := 0 to FLDirs.Count - 1 do begin
      FindInUse(FLDirs[N] + '\Plugins\Fruity\Generators\{#Name}', Found);
      FindInUse(FLDirs[N] + '\Plugins\Fruity\Effects\{#FX}', Found);
    end;
    if VST3 then
      for N := 0 to 1 do begin
        S := VST3Path(N);
        FindInUse(S, Found);
        if FileExists(S) and InUse(S) then Found.Add(S);
      end;
    if Found.Count > 0 then begin
      for N := 0 to Found.Count - 1 do Log('In use: ' + Found[N]);
      S := Users(Found);
      if S <> '' then
        Result := S + ' is using {#Name}. Save your work there and close it, then try again.'
      else
        Result := 'Another program is using this file:' #13#10 + Found[0] + #13#10 #13#10 'Close that program, then try again.';
      Log(Result);
    end;
  finally
    Found.Free;
  end;
end;

{ ---- The page with the choices ---- }

procedure Fill(Ticked: TStringList; VST3, App, Icon: Boolean);
var N: Integer; S: String;
begin
  Choices.Items.Clear;
  for N := 0 to FLs.Count - 1 do begin
    S := ExtractFileName(FLs[N]);
    if CompareText(ExtractFileDir(FLs[N]), ExpandConstant('{commonpf64}\Image-Line')) <> 0 then S := FLs[N];
    Choices.AddCheckBox('Instrument and effect for ' + S, '', 0, Ticked.IndexOf(FLs[N]) >= 0, True, False, False, nil);
  end;
  if FLs.Count = 0 then Choices.AddCheckBox('Instrument and effect for FL Studio: no FL Studio was found on this computer', '', 0, False, False, False, False, nil);
  Choices.AddCheckBox('VST3 plugins for other music programs', '', 0, VST3, True, False, False, nil);
  Choices.AddCheckBox('Standalone apps, which need no music program', '', 0, App, True, False, False, nil);
  Choices.AddCheckBox('Desktop shortcut for the instrument', '', 0, App and Icon, App, False, False, nil);
end;

function Ticked(FromEnd: Integer): Boolean;  // the lines after FL Studio's: 3 VST3, 2 app, 1 shortcut
begin
  Result := Choices.Checked[Choices.Items.Count - FromEnd];
end;

procedure Take;  // the page's ticks into Inno Setup's own components and tasks
var N: Integer; S: String;
begin
  Chosen.Clear;
  for N := 0 to FLs.Count - 1 do if Choices.Checked[N] then Chosen.Add(FLs[N]);
  if Chosen.Count > 0 then S := 'fl' else S := '!fl';
  if Ticked(3) then S := S + ',vst3' else S := S + ',!vst3';
  if Ticked(2) then S := S + ',app' else S := S + ',!app';
  WizardSelectComponents(S);
  if Ticked(2) and Ticked(1) then WizardSelectTasks('desktopicon') else WizardSelectTasks('!desktopicon');
end;

procedure Clicked(Sender: TObject);  // no app, no shortcut to it
var N: Integer;
begin
  N := Choices.Items.Count - 1;
  Choices.ItemEnabled[N] := Ticked(2);
  if not Ticked(2) then Choices.Checked[N] := False;
end;

procedure Browse(Sender: TObject);
var Dir: String;
begin
  Dir := ExpandConstant('{commonpf64}');
  while BrowseForFolder('Choose the folder of your FL Studio.', Dir, False) do begin
    Dir := RemoveBackslashUnlessRoot(Dir);
    if IsFL(Dir) then begin
      Take;
      AddFL(Dir);
      if Chosen.IndexOf(Dir) < 0 then Chosen.Add(Dir);
      Fill(Chosen, WizardIsComponentSelected('vst3'), WizardIsComponentSelected('app'), WizardIsTaskSelected('desktopicon'));
      Exit;
    end;
    MsgBox('There is no FL Studio in that folder. Choose the one that holds FL64.exe.', mbError, MB_OK);
  end;
end;

procedure InitializeWizard;
var R: TFindRec; Base, Left, Given: String; N: Integer; B: TNewButton;
begin
  FLs := TStringList.Create;
  Chosen := TStringList.Create;
  Base := ExpandConstant('{commonpf64}\Image-Line');
  if FindFirst(Base + '\*', R) then
  try
    repeat AddFL(Base + '\' + R.Name); until not FindNext(R);
  finally
    FindClose(R);
  end;
  FindFLs(HKLM64);
  FindFLs(HKLM32);
  AddFLs(GetPreviousData('FL', ''));
  AddFLs(ExpandConstant('{param:FL|}'));

  { Ticked: what the command line asks for, or else all but those left out the last time }
  Left := '|' + GetPreviousData('FLLeftOut', '') + '|';
  Given := ExpandConstant('{param:FL|}');
  for N := 0 to FLs.Count - 1 do
    if Given <> '' then begin
      if Pos('|' + Lowercase(FLs[N]) + '|', '|' + Lowercase(Given) + '|') > 0 then Chosen.Add(FLs[N]);
    end else if ExpandConstant('{param:COMPONENTS|}') <> '' then begin
      if WizardIsComponentSelected('fl') then Chosen.Add(FLs[N]);
    end else if Pos('|' + Lowercase(FLs[N]) + '|', Lowercase(Left)) = 0 then Chosen.Add(FLs[N]);

  WizardForm.PageNameLabel.Left := WizardForm.PageDescriptionLabel.Left;
  WizardForm.RunList.Offset := ScaleX(6);
  WizardForm.RunList.Left := WizardForm.RunList.Left - WizardForm.RunList.Offset;
  Page := CreateCustomPage(wpWelcome, '{#Name} {#Version}', 'Choose what to install, then press Install.');
  B := TNewButton.Create(Page);
  B.Parent := Page.Surface;
  B.Caption := '&Browse for another FL Studio...';
  B.Width := WizardForm.CalculateButtonWidth([B.Caption]);
  B.Height := WizardForm.NextButton.Height;
  B.Top := Page.SurfaceHeight - B.Height;
  B.OnClick := @Browse;
  Choices := TNewCheckListBox.Create(Page);
  Choices.Parent := Page.Surface;
  Choices.Offset := ScaleX(6);
  Choices.SetBounds(-Choices.Offset, 0, Page.SurfaceWidth + Choices.Offset, B.Top - ScaleY(12));
  Choices.BorderStyle := bsNone;
  Choices.ParentColor := True;
  Choices.ShowLines := False;
  Choices.WantTabs := True;
  Choices.MinItemHeight := ScaleY(24);
  Choices.OnClickCheck := @Clicked;
  Fill(Chosen, WizardIsComponentSelected('vst3'), WizardIsComponentSelected('app'), WizardIsTaskSelected('desktopicon'));
end;

function ShouldSkipPage(ID: Integer): Boolean;
begin
  Result := (ID = wpSelectComponents) or (ID = wpSelectTasks);
end;

procedure CancelButtonClick(ID: Integer; var Cancel, Confirm: Boolean);
begin
  if ID = Page.ID then Confirm := False;  // nothing has happened yet, so there is nothing to ask
end;

function NextButtonClick(ID: Integer): Boolean;
var S: String;
begin
  Result := True;
  if ID <> Page.ID then Exit;
  Take;
  if not WizardSilent then
    repeat
      S := Busy(WizardDirValue, Chosen, Ticked(3));
      Result := S = '';
    until Result or (MsgBox(S, mbError, MB_RETRYCANCEL) <> IDRETRY);
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
var A: TArrayOfString; N: Integer;
begin
  A := StringSplit(ExpandConstant('{param:FL|}'), ['|'], stExcludeEmpty);
  for N := 0 to GetArrayLength(A) - 1 do
    if not IsFL(RemoveBackslashUnlessRoot(A[N])) then Result := 'There is no FL Studio in ' + A[N] + '.';
  if Result = '' then Result := Busy(ExpandConstant('{app}'), Chosen, WizardIsComponentSelected('vst3'));
end;

{ ---- Installing ---- }

procedure Remember;
begin
  SetArrayLength(Shipped, GetArrayLength(Shipped) + 1);
  Shipped[GetArrayLength(Shipped) - 1] := Copy(CurrentFilename, Length('{app}\') + 1, 1000);
end;

procedure RemoveOld;  // what an earlier version put in our own folder and this one no longer has
var Old: TArrayOfString; New: TStringList; N: Integer; F, App: String;
begin
  App := ExpandConstant('{app}\');
  New := TStringList.Create;
  try
    New.Sorted := True;
    for N := 0 to GetArrayLength(Shipped) - 1 do New.Add(Shipped[N]);
    if LoadStringsFromFile(App + '{#List}', Old) then
      for N := 0 to GetArrayLength(Old) - 1 do
        if (Old[N] <> '') and (Pos('..', Old[N]) = 0) and (New.IndexOf(Old[N]) < 0) then begin
          F := App + Old[N];
          Log('No longer part of {#Name}: ' + F);
          DeleteFile(F);
          RemoveDir(ExtractFileDir(F));  // only if it is empty
        end;
  finally
    New.Free;
  end;
  SaveStringsToUTF8FileWithoutBOM(App + '{#List}', Shipped, False);
end;

procedure CurStepChanged(Step: TSetupStep);
var N: Integer;
begin
  if (Step = ssInstall) and WizardIsComponentSelected('vst3') then
    for N := 0 to 1 do
      if FileExists(VST3Path(N)) then DeleteFile(VST3Path(N));  // a copy by hand of the inner file alone, where our folder goes
  if Step = ssPostInstall then RemoveOld;
end;

procedure RegisterPreviousData(Key: Integer);
var N: Integer; Used: TStringList; Left: String;
begin
  Used := TStringList.Create;  // every FL Studio that ever got the plugin from us
  try
    for N := 0 to Chosen.Count - 1 do Used.Add(Chosen[N]);
    for N := 0 to FLs.Count - 1 do
      if (Used.IndexOf(FLs[N]) < 0) and (Pos('|' + Lowercase(FLs[N]) + '|', '|' + Lowercase(GetPreviousData('FL', '')) + '|') > 0) then Used.Add(FLs[N]);
    for N := 0 to FLs.Count - 1 do if Chosen.IndexOf(FLs[N]) < 0 then Left := Left + '|' + FLs[N];
    Used.Delimiter := '|';
    Used.StrictDelimiter := True;
    Used.QuoteChar := #0;
    SetPreviousData(Key, 'FL', Used.DelimitedText);
    SetPreviousData(Key, 'FLLeftOut', Copy(Left, 2, Length(Left)));
  finally
    Used.Free;
  end;
end;

procedure CurPageChanged(ID: Integer);
var S: String;
begin
  if ID = Page.ID then begin
    WizardForm.NextButton.Caption := SetupMessage(msgButtonInstall);
    WizardForm.ActiveControl := WizardForm.NextButton;
  end;
  if ID <> wpFinished then Exit;
  if Chosen.Count > 0 then S := 'In FL Studio: Options > Manage plugins > Find installed plugins. Then add {#Name} like any other instrument, and {#FX} on a mixer track.' #13#10 #13#10;
  if WizardIsComponentSelected('vst3') then S := S + 'In another music program: let it scan for new VST3 plugins.' #13#10 #13#10;
  if S = '' then S := 'The guide is in the Start menu.';
  with WizardForm do begin
    FinishedLabel.Caption := TrimRight(S);
    FinishedLabel.Top := FinishedHeadingLabel.Top + FinishedHeadingLabel.Height + ScaleY(12);
    AdjustLabelHeight(FinishedLabel);
    RunList.Top := FinishedLabel.Top + FinishedLabel.Height + ScaleY(20);
  end;
end;

{ ---- Removing ---- }

procedure InitializeUninstallProgressForm;
begin
  with UninstallProgressForm do begin
    PageNameLabel.Left := PageDescriptionLabel.Left;
    WizardSmallBitmapImage.Visible := False;
  end;
end;

function InitializeUninstall: Boolean;
var A: TArrayOfString; L: TStringList; N: Integer; S: String;
begin
  L := TStringList.Create;
  try
    A := StringSplit(GetPreviousData('FL', ''), ['|'], stExcludeEmpty);
    for N := 0 to GetArrayLength(A) - 1 do L.Add(A[N]);
    repeat
      S := Busy(ExpandConstant('{app}'), L, True);
      Result := S = '';
    until Result or (SuppressibleMsgBox(S, mbError, MB_RETRYCANCEL, IDCANCEL) <> IDRETRY);
  finally
    L.Free;
  end;
end;
