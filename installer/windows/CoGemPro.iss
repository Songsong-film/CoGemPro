; Inno Setup script  (https://jrsoftware.org/isinfo.php)
; Compile:  iscc installer\windows\CoGemPro.iss
#define AppVersion "1.5.0.1"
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

// DaVinci Resolve caches each plug-in's parameters and menus (OFXPluginCacheV2.xml) and may not re-read them while the
// plug-in's version (major.minor) stays the same, so a changed menu would keep its old entries. Deleting the file only makes
// Resolve scan the plug-ins again at its next start.
procedure CurStepChanged(CurStep: TSetupStep);
begin
  if CurStep = ssPostInstall then
    DeleteFile(ExpandConstant('{userappdata}\Blackmagic Design\DaVinci Resolve\Support\OFXPluginCacheV2.xml'));
end;
