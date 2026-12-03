; Mania - Windows installer (Inno Setup 6)
;
; Built by .github/workflows/mania-installers.yml. To build by hand on Windows, after a Release build:
;   python plugins\Mania\Installer\make-docs.py build\mania-docs
;   "%ProgramFiles(x86)%\Inno Setup 6\ISCC.exe" /DAppVersion=0.3.0 ^
;       /DArtefactsDir=build\plugins\Mania\Mania_artefacts\Release /DDocsDir=build\mania-docs ^
;       /DOutputDir=dist plugins\Mania\Installer\Windows\Mania.iss
; Relative paths are relative to this .iss file's folder unless absolute, so pass absolute paths.
;
; Installs:
;   VST3        C:\Program Files\Common Files\VST3\Mania.vst3   (always)
;   Standalone  C:\Program Files\Manix Entertainment\Mania\Mania.exe   (optional)
;   Manual + third-party notices in the same folder, Start menu shortcuts, uninstaller.

#ifndef AppVersion
  #error Pass /DAppVersion=x.y.z
#endif
#ifndef ArtefactsDir
  #error Pass /DArtefactsDir=<...\Mania_artefacts\Release>
#endif
#ifndef DocsDir
  #error Pass /DDocsDir=<folder made by make-docs.py>
#endif
#ifndef OutputDir
  #define OutputDir "."
#endif

[Setup]
; Never change AppId: it is how Windows knows a new version replaces the old one.
AppId={{12F83B62-C80D-4966-BFAB-F679DF48E9B5}
AppName=Mania
AppVersion={#AppVersion}
AppVerName=Mania {#AppVersion}
AppPublisher=Manix Entertainment
VersionInfoVersion={#AppVersion}
VersionInfoCompany=Manix Entertainment
VersionInfoDescription=Mania installer
VersionInfoProductName=Mania
DefaultDirName={autopf}\Manix Entertainment\Mania
DisableDirPage=yes
DefaultGroupName=Mania
DisableProgramGroupPage=yes
UninstallDisplayName=Mania {#AppVersion}
OutputDir={#OutputDir}
OutputBaseFilename=Mania-{#AppVersion}-Windows-Setup
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
; Windows 10 1809 or newer (WebView2 and the VST3 Common Files folder)
MinVersion=10.0.17763
; The VST3 folder is under Program Files, so this needs an administrator.
PrivilegesRequired=admin
CloseApplications=yes

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Types]
Name: "full"; Description: "Full (VST3 plug-in, standalone app, manual)"
Name: "compact"; Description: "VST3 plug-in only"
Name: "custom"; Description: "Custom"; Flags: iscustom

[Components]
Name: "vst3"; Description: "VST3 plug-in (Ableton Live, Bitwig, Reaper, Cubase, FL Studio ...)"; Types: full compact custom; Flags: fixed
Name: "standalone"; Description: "Standalone app (plays without a DAW)"; Types: full custom
Name: "manual"; Description: "User manual"; Types: full custom

[InstallDelete]
; Start from a clean bundle so files from an older build never linger.
Type: filesandordirs; Name: "{commoncf64}\VST3\Mania.vst3"

[Files]
Source: "{#ArtefactsDir}\VST3\Mania.vst3\*"; DestDir: "{commoncf64}\VST3\Mania.vst3"; Components: vst3; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#ArtefactsDir}\Standalone\Mania.exe"; DestDir: "{app}"; Components: standalone; Flags: ignoreversion
Source: "{#DocsDir}\Mania User Manual.html"; DestDir: "{app}"; Components: manual; Flags: ignoreversion
Source: "{#DocsDir}\Third-party notices.txt"; DestDir: "{app}"; Flags: ignoreversion

[UninstallDelete]
Type: filesandordirs; Name: "{commoncf64}\VST3\Mania.vst3"

[Icons]
Name: "{group}\Mania"; Filename: "{app}\Mania.exe"; Components: standalone
Name: "{group}\Mania User Manual"; Filename: "{app}\Mania User Manual.html"; Components: manual
Name: "{group}\Uninstall Mania"; Filename: "{uninstallexe}"

[Run]
Filename: "{app}\Mania User Manual.html"; Description: "Open the user manual"; Components: manual; Flags: postinstall shellexec skipifsilent unchecked nowait

[Messages]
WelcomeLabel2=This will install [name/ver] on your computer.%n%nMania is a VST3 instrument. It installs to the standard VST3 folder, where Ableton Live and other DAWs find it.%n%nPlease close your DAW before continuing.
FinishedLabel=Mania is installed.%n%nIn Ableton Live: Settings > Plug-Ins, turn on "Use VST3 Plug-in System Folders" and click Rescan. Mania is under Plug-ins > VST3 > Manix Entertainment. Put it on a MIDI track.

[Code]
const
  WebView2Key = '\Microsoft\EdgeUpdate\Clients\{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}';

function HasVersion(Root: Integer; Key: String): Boolean;
var
  V: String;
begin
  Result := RegQueryStringValue(Root, Key, 'pv', V) and (V <> '') and (V <> '0.0.0.0');
end;

{ Mania draws its screen with the Microsoft Edge WebView2 Runtime. Windows 11 always has it;
  some Windows 10 PCs don't. }
function WebView2Installed(): Boolean;
begin
  Result := HasVersion(HKLM, 'SOFTWARE\WOW6432Node' + WebView2Key)
         or HasVersion(HKLM, 'SOFTWARE' + WebView2Key)
         or HasVersion(HKCU, 'Software' + WebView2Key);
end;

procedure CurStepChanged(CurStep: TSetupStep);
begin
  if (CurStep = ssPostInstall) and (not WebView2Installed()) then
    SuppressibleMsgBox('Mania needs the Microsoft Edge WebView2 Runtime to show its window, and this PC does not seem to have it.' + #13#10#13#10 +
                       'Download the "Evergreen Bootstrapper" from Microsoft:' + #13#10 +
                       'https://developer.microsoft.com/microsoft-edge/webview2/',
                       mbInformation, MB_OK, IDOK);
end;
