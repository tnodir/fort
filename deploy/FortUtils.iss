{ The [Code] functions independent of the application, included by FortFirewall.iss }

function ParamExists(const Value: string): Boolean;
var
  I: Integer;  
begin
  Result := False;
  for I := 1 to ParamCount do
    if CompareText(ParamStr(I), Value) = 0 then
    begin
      Result := True;
      Exit;
    end;
end;

function IsSilentInstall: Boolean;
begin
  Result := ParamExists('/SILENT') or ParamExists('/VERYSILENT');
end;

function IsNoCancel: Boolean;
begin
  Result := ParamExists('/NOCANCEL');
end;

function SetEnvironmentVariable(lpName, lpValue: String): Boolean;
external 'SetEnvironmentVariableW@kernel32.dll stdcall';

#if CHECK_WIN10 == "Y"
function IsProcessorFeaturePresent(Feature: Integer): Boolean;
external 'IsProcessorFeaturePresent@kernel32.dll stdcall';

function IsSSE4Supported(): Boolean;
begin
  Result := IsProcessorFeaturePresent(38); // PF_SSE4_2_INSTRUCTIONS_AVAILABLE
end;
#endif

function IsWindows10OrNewer(): Boolean;
var
  Version: TWindowsVersion;
begin
  GetWindowsVersionEx(Version);
  Result := (Version.Major > 10) or ((Version.Major = 10) and (Version.Build >= 17763));
end;

function IsWindows7(): Boolean;
var
  Version: TWindowsVersion;
begin
  GetWindowsVersionEx(Version);
  Result := (Version.Major = 6) and (Version.Minor = 1);
end;

type
  TWinTrustFileInfo = record
    cbStruct: LongWord;
    pcwszFilePath: String;
    hFile: LongWord;
    pgKnownSubject: LongWord;
  end;

  TWinTrustData = record
    cbStruct: LongWord;
    pPolicyCallbackData: LongWord;
    pSIPClientData: LongWord;
    dwUIChoice: LongWord;
    fdwRevocationChecks: LongWord;
    dwUnionChoice: LongWord;
    pFile: LongWord;
    dwStateAction: LongWord;
    hWVTStateData: LongWord;
    pwszURLReference: LongWord;
    dwProvFlags: LongWord;
    dwUIContext: LongWord;
  end;

function WinVerifyTrust(hwnd: LongInt; var ActionId: TGUID; var Data: TWinTrustData): LongInt;
external 'WinVerifyTrust@wintrust.dll stdcall';

{ Returns the first argument: with zero Count, only gets the record's address }
function FileInfoAddress(var Dest, Src: TWinTrustFileInfo; Count: LongWord): LongWord;
external 'memmove@msvcrt.dll cdecl';

function IsFileSignatureValid(const FilePath: String): Boolean;
var
  ActionId: TGUID;
  FileInfo: TWinTrustFileInfo;
  Data: TWinTrustData;
  ErrorCode: LongInt;
begin
  FileInfo.cbStruct := 16;
  FileInfo.pcwszFilePath := FilePath;

  Data.cbStruct := 48;
  Data.dwUIChoice := 2; // WTD_UI_NONE
  Data.dwUnionChoice := 1; // WTD_CHOICE_FILE
  Data.pFile := FileInfoAddress(FileInfo, FileInfo, 0);

  { WINTRUST_ACTION_GENERIC_VERIFY_V2 }
  ActionId := StringToGUID('{00AAC56B-CD44-11D0-8CC2-00C04FC295EE}');

  ErrorCode := WinVerifyTrust(-1, ActionId, Data);

  Log(Format('Signature of "%s": 0x%.8x', [FilePath, ErrorCode]));

  Result := ErrorCode = 0;
end;

function ExecErrorMessage(const Filename: String; ErrorCode: Integer): String;
begin
  Result := FmtMessage(SetupMessage(msgErrorExecutingProgram), [Filename])
      + #13#10#13#10 + SysErrorMessage(ErrorCode);
end;

function ExecWithLog(const Filename, Params: String; var ResultCode: Integer): Boolean;
begin
  { Setup logs only the [Run] entries itself }
  Log('-- Exec --');
  Log('Filename: ' + Filename);
  Log('Parameters: ' + Params);

  { A 32-bit installer's Exec() runs a .bat by the 32-bit cmd (unlike a [Run] entry) }
  Result := ExecWithNativeSysDir(Filename, Params, '', SW_HIDE, ewWaitUntilTerminated, ResultCode);

  if Result then
    Log('Process exit code: ' + IntToStr(ResultCode));
end;

procedure ShowInstallError(const ErrorMsg: String);
begin
  Log(ErrorMsg);
  SuppressibleMsgBox(ErrorMsg, mbError, MB_OK, IDOK);
end;

function OpenUrl(Url: String): Boolean;
var
  ErrCode: Integer;
begin
  Result := ShellExec('open', Url, '', '', SW_SHOW, ewNoWait, ErrCode);
end;
