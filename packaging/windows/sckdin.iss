; Inno Setup 6 script for SckdIn (Windows x64)
; Build via: iscc packaging\windows\sckdin.iss
; Or with custom version: iscc /DMyAppVersion=0.0.2 packaging\windows\sckdin.iss

#ifndef MyAppName
  #define MyAppName "SckdIn"
#endif
#ifndef MyAppVersion
  #define MyAppVersion "0.0.1"
#endif
#ifndef MyAppPublisher
  #define MyAppPublisher "amachi.in"
#endif
#ifndef MyAppURL
  #define MyAppURL "https://github.com/varunamachi/SckdIn"
#endif
#ifndef MyAppExeName
  #define MyAppExeName "SckdIn.exe"
#endif
#ifndef StageDir
  #define StageDir "stage"
#endif

[Setup]
AppId={{8F3D9E2B-7B41-4A6D-9C12-5D4E1B2A7C90}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppVerName={#MyAppName} {#MyAppVersion}
AppPublisher={#MyAppPublisher}
AppPublisherURL={#MyAppURL}
AppSupportURL={#MyAppURL}
AppUpdatesURL={#MyAppURL}/releases
DefaultDirName={autopf}\{#MyAppName}
DefaultGroupName={#MyAppName}
AllowNoIcons=yes
OutputDir=Output
OutputBaseFilename=SckdIn-Setup-{#MyAppVersion}-x64
SetupIconFile=sckdin.ico
UninstallDisplayIcon={app}\{#MyAppExeName}
Compression=lzma2/ultra64
SolidCompression=yes
WizardStyle=modern
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequiredOverridesAllowed=dialog

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked
Name: "firewallrule"; Description: "Allow LAN casting & discovery (DIAL / Chromecast / mDNS) through Windows Firewall"; GroupDescription: "Networking:"; Flags: checkedonce

[Files]
Source: "{#StageDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"
Name: "{group}\Uninstall {#MyAppName}"; Filename: "{uninstallexe}"
Name: "{autodesktop}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; Tasks: desktopicon

[Run]
Filename: "netsh"; Parameters: "advfirewall firewall add rule name=""SckdIn LAN Casting"" dir=in action=allow program=""{app}\{#MyAppExeName}"" enable=yes profile=private"; Flags: runhidden; Tasks: firewallrule; StatusMsg: "Configuring Windows Firewall rule..."
Filename: "{app}\{#MyAppExeName}"; Description: "{cm:LaunchProgram,{#StringChange(MyAppName, '&', '&&')}}"; Flags: nowait postinstall skipifsilent

[UninstallRun]
Filename: "netsh"; Parameters: "advfirewall firewall delete rule name=""SckdIn LAN Casting"" program=""{app}\{#MyAppExeName}"""; Flags: runhidden; RunOnceId: "RemoveFirewallRule"
