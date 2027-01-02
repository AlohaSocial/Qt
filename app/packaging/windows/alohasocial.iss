; SPDX-License-Identifier: GPL-3.0-or-later
; 09 §2, 11 §7 — the Windows installer (Inno Setup 6.3 or later). package.ps1
; runs it. For the person alone by default, without administrator rights.
#ifndef Version
  #error Version is not defined
#endif

#ifndef Architecture
  #define Architecture "x64"
#endif
#if Architecture == "arm64"
  #define Architectures "arm64"
#else
  #define Architectures "x64compatible"
#endif

[Setup]
AppId={{6E0B9E0C-3D0B-4F57-9B0E-6C1A7A5E2D41}
AppName=Aloha Social
AppVersion={#Version}
AppPublisher=Nextcloud
AppPublisherURL=https://github.com/AlohaSocial/Desktop
AppSupportURL=https://github.com/AlohaSocial/Desktop/issues
AppUpdatesURL=https://github.com/AlohaSocial/Desktop/releases
DefaultDirName={autopf}\Aloha Social
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
ArchitecturesAllowed={#Architectures}
ArchitecturesInstallIn64BitMode={#Architectures}
MinVersion=10.0.17763
LicenseFile={#Source}\LICENSES\GPL-3.0-or-later.txt
SetupIconFile={#Icon}
UninstallDisplayIcon={app}\alohasocial.exe
WizardStyle=modern
Compression=lzma2/max
SolidCompression=yes
OutputDir={#OutputDir}
OutputBaseFilename={#OutputName}
CloseApplications=yes

[Languages]
Name: "en"; MessagesFile: "compiler:Default.isl"
Name: "de"; MessagesFile: "compiler:Languages\German.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; Flags: unchecked

[InstallDelete]
; What an older version brought and this one no longer does.
Type: filesandordirs; Name: "{app}\qml"
Type: filesandordirs; Name: "{app}\plugins"

[Files]
Source: "{#Source}\*"; DestDir: "{app}"; Flags: recursesubdirs ignoreversion

[Icons]
; The id is how Windows knows whose toasts it shows (AppIdentity.h).
Name: "{autoprograms}\Aloha Social"; Filename: "{app}\alohasocial.exe"; AppUserModelID: "com.nextcloud.AlohaSocial"
Name: "{autodesktop}\Aloha Social"; Filename: "{app}\alohasocial.exe"; AppUserModelID: "com.nextcloud.AlohaSocial"; Tasks: desktopicon

[Registry]
; alohasocial:// links open the app.
Root: HKA; Subkey: "Software\Classes\alohasocial"; ValueType: string; ValueData: "URL:Aloha Social"; Flags: uninsdeletekey
Root: HKA; Subkey: "Software\Classes\alohasocial"; ValueType: string; ValueName: "URL Protocol"; ValueData: ""
Root: HKA; Subkey: "Software\Classes\alohasocial\DefaultIcon"; ValueType: string; ValueData: """{app}\alohasocial.exe"",0"
Root: HKA; Subkey: "Software\Classes\alohasocial\shell\open\command"; ValueType: string; ValueData: """{app}\alohasocial.exe"" ""%1"""
; "Open at login" is the app's own switch; without the app it goes.
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueType: none; ValueName: "AlohaSocial"; Flags: uninsdeletevalue dontcreatekey

[Run]
Filename: "{app}\alohasocial.exe"; Description: "{cm:LaunchProgram,Aloha Social}"; Flags: nowait postinstall skipifsilent
