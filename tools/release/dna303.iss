; Inno Setup script for the DNA-303 Windows installer. Built by .github/workflows/dna303-windows-installer.yml
; Pass /DAppVersion=x.y.z /DStageDir=<folder holding the .vst3 folder, .exe, README, LICENSE, NOTICES> /DOutDir=<folder>
; Optional: /DPresetsDir=<folder of .ro303 presets> adds them to %APPDATA%\Lemus\Presets\tb303 (never overwrites a preset that is already there).
#ifndef AppVersion
  #define AppVersion "0.4.0"
#endif
#define PluginName "ro-mono-303"
[Setup]
AppId={{6B0E2C1B-3E0B-4A55-9D0B-D2A303D2A303}
AppName=DNA-303
AppVersion={#AppVersion}
AppPublisher=DNA
DefaultDirName={autopf}\DNA-303
DefaultGroupName=DNA-303
OutputDir={#OutDir}
OutputBaseFilename=DNA-303-{#AppVersion}-windows-setup
Compression=lzma2
SolidCompression=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
LicenseFile={#StageDir}\LICENSE.txt
DisableProgramGroupPage=yes
[Types]
Name: "full"; Description: "Full installation (VST3 plugin and standalone app)"
Name: "custom"; Description: "Custom installation"; Flags: iscustom
[Components]
Name: "vst3"; Description: "VST3 plugin (for Ableton Live, FL Studio, Reaper, Cubase...)"; Types: full custom; Flags: fixed
Name: "app"; Description: "Standalone app"; Types: full
[Files]
Source: "{#StageDir}\{#PluginName}.vst3\*"; DestDir: "{commoncf64}\VST3\{#PluginName}.vst3"; Components: vst3; Flags: recursesubdirs ignoreversion
Source: "{#StageDir}\{#PluginName}.exe"; DestDir: "{app}"; Components: app; Flags: ignoreversion skipifsourcedoesntexist
Source: "{#StageDir}\README.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#StageDir}\LICENSE.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#StageDir}\NOTICES.txt"; DestDir: "{app}"; Flags: ignoreversion
#ifdef PresetsDir
Source: "{#PresetsDir}\*"; DestDir: "{userappdata}\Lemus\Presets\tb303"; Flags: onlyifdoesntexist uninsneveruninstall recursesubdirs createallsubdirs
Source: "{#PresetsDir}\categories.txt"; DestDir: "{userappdata}\Lemus\Presets\tb303"; Flags: onlyifdoesntexist uninsneveruninstall skipifsourcedoesntexist
#endif
[Icons]
Name: "{group}\DNA-303"; Filename: "{app}\{#PluginName}.exe"; Components: app
[Code]
procedure CurPageChanged(CurPageID: Integer);
begin
  if CurPageID = wpFinished then
    MsgBox('Remember: DNA-303 needs your own TB-303 ROM dump. Put it in %APPDATA%\Lemus\ROMs (the plugin shows the folder in the bar above its panel). Then rescan plugins in your DAW.', mbInformation, MB_OK);
end;
