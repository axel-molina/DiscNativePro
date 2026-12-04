; Inno Setup Script for DiscNativePro (Windows x64)
; Produces DiscNativePro-Windows-x64-Setup.exe

#ifndef MyAppVersion
#error MyAppVersion must be supplied by the release build with /DMyAppVersion=...
#endif

#define MyAppName "DiscNativePro"
#define MyAppPublisher "DiscNativePro"
#define MyAppURL "https://github.com/axel-molina/DiscNativePro"
#define MyAppExeName "DiscNativePro.exe"

[Setup]
; Unique GUID for DiscNativePro
AppId={{D37E9E8C-4F71-4A59-8809-5D8840BA031F}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppVerName={#MyAppName} {#MyAppVersion}
AppPublisher={#MyAppPublisher}
AppPublisherURL={#MyAppURL}
AppSupportURL={#MyAppURL}
AppUpdatesURL={#MyAppURL}
DefaultDirName={autopf}\{#MyAppName}
DisableProgramGroupPage=yes
UninstallDisplayIcon={app}\{#MyAppExeName}
SetupIconFile=..\..\assets\icon.ico
Compression=lzma2/ultra64
SolidCompression=yes
WizardStyle=modern
OutputDir=..\..\
OutputBaseFilename=DiscNativePro-Windows-x64-Setup
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequiredOverridesAllowed=dialog commandline

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"
Name: "spanish"; MessagesFile: "compiler:Languages\Spanish.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[Files]
Source: "..\..\dist\DiscNativePro.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\..\dist\WebView2Loader.dll"; DestDir: "{app}"; Flags: ignoreversion
; ONNX Runtime: dependencia de carga (link-time) del ejecutable. Si falta
; onnxruntime.dll junto al .exe, la app no arranca (0xc000007b / 0xc0000135).
Source: "..\..\dist\onnxruntime.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\..\dist\onnxruntime_providers_shared.dll"; DestDir: "{app}"; Flags: ignoreversion
; Ambos modelos son obligatorios en el instalador oficial.
Source: "..\..\dist\models\uvr_mdxnet_voc_ft_fp16.onnx"; DestDir: "{app}\models"; Flags: ignoreversion
Source: "..\..\dist\models\htdemucs_fp32.onnx"; DestDir: "{app}\models"; Flags: ignoreversion

[Icons]
Name: "{autoprograms}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"
Name: "{autodesktop}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; Tasks: desktopicon

[Run]
Filename: "{app}\{#MyAppExeName}"; Description: "{cm:LaunchProgram,{#StringChange(MyAppName, '&', '&&')}}"; Flags: nowait postinstall skipifsilent
