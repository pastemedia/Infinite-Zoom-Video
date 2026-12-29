; Legacy Inno Setup recipe for older development builds. Current MSI builds use build.sh and msi.py.
; Compile from repository root after staging audited binaries and notices.
[Setup]
AppId=OmegaInfiniteZoomStudio
AppName=Omega Infinite Zoom Studio
AppVersion=0.1.0
DefaultDirName={localappdata}\Programs\OmegaInfiniteZoom
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputBaseFilename=OmegaZoom-Setup
Compression=lzma2
SolidCompression=yes
ChangesAssociations=yes
[Files]
Source: "..\..\stage\ffmpeg.exe"; DestDir: "{app}"
Source: "..\..\stage\ffprobe.exe"; DestDir: "{app}"
Source: "..\..\stage\NOTICE.txt"; DestDir: "{app}"
Source: "..\..\stage\*"; Excludes: "ffmpeg.exe,ffprobe.exe,NOTICE.txt"; DestDir: "{app}"; Flags: recursesubdirs
[Icons]
Name: "{userprograms}\Omega Infinite Zoom Studio"; Filename: "{app}\omegazoom.exe"
[Registry]
Root: HKCU; Subkey: "Software\Classes\.ozmp\OpenWithProgids"; ValueType: string; ValueName: "OmegaZoom.Package"; ValueData: ""; Flags: uninsdeletevalue
Root: HKCU; Subkey: "Software\Classes\OmegaZoom.Package\shell\open\command"; ValueType: string; ValueData: """{app}\omegazoom.exe"" ""%1"""; Flags: uninsdeletekey
