; What CPack doesn't write by itself into the setup program's script: the two options, PATH, and what goes with the app.

[Tasks]
Name: path; Description: "Run it as imlui_git in every terminal (adds it to your PATH)"
Name: menu; Description: "Add ""Open in imlui git"" to the right-click menu of folders"

[Registry]
; Of a folder, and of the empty space in an open one. The dot: in "C:\" the \ would take the quote along.
Root: HKCU; Subkey: "Software\Classes\Directory\shell\imlui_git"; ValueType: string; ValueData: "Open in imlui git"; Tasks: menu; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\Directory\shell\imlui_git"; ValueType: string; ValueName: "Icon"; ValueData: "{app}\imlui_git.exe"; Tasks: menu
Root: HKCU; Subkey: "Software\Classes\Directory\shell\imlui_git\command"; ValueType: string; ValueData: """{app}\imlui_git.exe"" ""%V."""; Tasks: menu
Root: HKCU; Subkey: "Software\Classes\Directory\Background\shell\imlui_git"; ValueType: string; ValueData: "Open in imlui git"; Tasks: menu; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\Directory\Background\shell\imlui_git"; ValueType: string; ValueName: "Icon"; ValueData: "{app}\imlui_git.exe"; Tasks: menu
Root: HKCU; Subkey: "Software\Classes\Directory\Background\shell\imlui_git\command"; ValueType: string; ValueData: """{app}\imlui_git.exe"" ""%V."""; Tasks: menu
; An update without the option takes away what the older one had.
Root: HKCU; Subkey: "Software\Classes\Directory\shell\imlui_git"; Tasks: not menu; Flags: deletekey
Root: HKCU; Subkey: "Software\Classes\Directory\Background\shell\imlui_git"; Tasks: not menu; Flags: deletekey

[Messages]
WizardSelectTasks=Install imlui git
SelectTasksDesc=Git in your terminal
SelectTasksLabel2=It is installed for you alone, and Windows Settings > Apps removes it again.
FinishedHeadingLabel=imlui git is installed
FinishedLabelNoIcons=Open a new terminal in a git repository and type imlui_git, or right-click the repository's folder and choose "Open in imlui git" (on Windows 11 under "Show more options").%n%nIt needs git itself: git-scm.com

[Code]
const
  Environment = 'Environment';

{ Takes `folder` out of `path`, wherever it is in it. The other entries stay as they are. }
function Without(path, folder: String): String;
var
  entry: String;
  at: Integer;
  isFirst: Boolean;
begin
  Result := '';
  isFirst := True;
  repeat
    at := Pos(';', path);
    if at = 0 then entry := path else entry := Copy(path, 1, at - 1);
    if CompareText(RemoveBackslash(entry), RemoveBackslash(folder)) <> 0 then
    begin
      if not isFirst then Result := Result + ';';
      Result := Result + entry;
      isFirst := False;
    end;
    path := Copy(path, at + 1, Length(path));
  until at = 0;
end;

{ Puts the app's folder at the end of the user's PATH, or takes it out. }
procedure SetInPath(isWanted: Boolean);
var
  old, new: String;
begin
  if not RegQueryStringValue(HKCU, Environment, 'Path', old) then
  begin
    if RegValueExists(HKCU, Environment, 'Path') then Exit; { it can't be read, so it isn't written either }
    old := '';
  end;
  new := Without(old, ExpandConstant('{app}'));
  if isWanted then
  begin
    if (new <> '') and (new[Length(new)] <> ';') then new := new + ';';
    new := new + ExpandConstant('{app}');
  end;
  if new <> old then RegWriteExpandStringValue(HKCU, Environment, 'Path', new);
end;

{ This page is the only one before it installs. }
procedure CurPageChanged(page: Integer);
begin
  if page = wpSelectTasks then WizardForm.NextButton.Caption := SetupMessage(msgButtonInstall);
end;

procedure CurStepChanged(step: TSetupStep);
begin
  if step = ssPostInstall then SetInPath(WizardIsTaskSelected('path'));
end;

procedure CurUninstallStepChanged(step: TUninstallStep);
var
  settings: String;
begin
  if step <> usPostUninstall then Exit;
  SetInPath(False);
  settings := ExpandConstant('{userappdata}\imlui\imlui-git');
  if UninstallSilent or not DirExists(settings) then Exit;
  if MsgBox('Delete the settings of imlui git too?', mbConfirmation, MB_YESNO or MB_DEFBUTTON2) <> IDYES then Exit;
  DelTree(settings, True, True, True);
  RemoveDir(ExtractFileDir(settings)); { only when no other app has settings there }
end;
