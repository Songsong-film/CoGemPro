; Inno Setup script  (https://jrsoftware.org/isinfo.php)
; Compile:  iscc installer\windows\CoGemPro.iss
#define AppVersion "1.1.0"
#define BundleDir "..\..\build\CoGemPro.ofx.bundle"

[Setup]
AppId={{7B0E6C1A-3C4D-4E58-9A51-0F11F11B0A01}
AppName=CoGem Pro
AppVersion={#AppVersion}
AppPublisher=CoGem Pro
DefaultDirName={commoncf64}\OFX\Plugins
DisableDirPage=yes
DisableProgramGroupPage=yes
PrivilegesRequired=admin
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputDir=..\..\dist
OutputBaseFilename=CoGemPro-Setup-{#AppVersion}
Compression=lzma2
SolidCompression=yes
UninstallDisplayName=CoGem Pro (OpenFX)

[Files]
Source: "{#BundleDir}\*"; DestDir: "{commoncf64}\OFX\Plugins\CoGemPro.ofx.bundle"; Flags: recursesubdirs createallsubdirs ignoreversion

[Code]
function InitializeSetup(): Boolean;
begin
  MsgBox('Please close DaVinci Resolve before installing.', mbInformation, MB_OK);
  Result := True;
end;
