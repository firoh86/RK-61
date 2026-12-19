; Instalador de Rubikeys RK-61 (Inno Setup 6)
; Compilar: abre este archivo con Inno Setup y pulsa Build > Compile (Ctrl+F9).
; Antes hay que compilar el RK-61 en Release con el preset "Windows x64 (MSVC + Ninja)".
; Resultado: build\installer\RK-61-0.2.0-windows-x64-setup.exe

#define AppName      "Rubikeys RK-61"
#define AppVersion   "0.2.0"
#define AppPublisher "Rubikeys"
#define AppURL       "https://firoh86.github.io/#/sonido/rk-61/guia"
#define ReleaseDir   "..\..\build\windows-x64\RK61_artefacts\Release"

[Setup]
; Identificador fijo: no lo cambies, permite actualizar sobre una instalación anterior.
AppId={{6C1D6F0A-3B7E-4B52-9E0D-5A2F8C4E71B3}
AppName={#AppName}
AppVersion={#AppVersion}
AppPublisher={#AppPublisher}
AppPublisherURL={#AppURL}
AppSupportURL={#AppURL}
DefaultDirName={autopf}\{#AppName}
DefaultGroupName={#AppName}
DisableProgramGroupPage=yes
LicenseFile=..\..\LICENSE
OutputDir=..\..\build\installer
OutputBaseFilename=RK-61-{#AppVersion}-windows-x64-setup
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
; Icono del instalador y de los accesos directos (D-092), con todos los tamaños dibujados a mano.
SetupIconFile=..\..\Resources\Icons\RK61.ico
UninstallDisplayName={#AppName}
UninstallDisplayIcon={app}\RK61.ico

[Languages]
Name: "spanish"; MessagesFile: "compiler:Languages\Spanish.isl"
Name: "english"; MessagesFile: "compiler:Default.isl"

[Types]
Name: "full";   Description: "Instalación completa (Standalone y VST3)"
Name: "custom"; Description: "Personalizada"; Flags: iscustom

[Components]
Name: "standalone"; Description: "RK-61 Standalone (programa independiente)"; Types: full custom
Name: "vst3";       Description: "RK-61 VST3 (plugin para tu DAW)";            Types: full custom

[Tasks]
Name: "desktopicon"; Description: "Crear un acceso directo en el escritorio"; Components: standalone; Flags: unchecked

[Files]
Source: "{#ReleaseDir}\Standalone\RK-61.exe"; DestDir: "{app}"; Components: standalone; Flags: ignoreversion
Source: "..\..\LICENSE"; DestDir: "{app}"; Components: standalone; Flags: ignoreversion
Source: "..\..\Resources\Icons\RK61.ico"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#ReleaseDir}\VST3\RK-61.vst3\*"; DestDir: "{commoncf64}\VST3\RK-61.vst3"; Components: vst3; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{autoprograms}\{#AppName}"; Filename: "{app}\RK-61.exe"; IconFilename: "{app}\RK61.ico"; Components: standalone
Name: "{autodesktop}\{#AppName}"; Filename: "{app}\RK-61.exe"; IconFilename: "{app}\RK61.ico"; Components: standalone; Tasks: desktopicon

[Run]
Filename: "{app}\RK-61.exe"; Description: "Abrir RK-61 ahora"; Components: standalone; Flags: nowait postinstall skipifsilent

; Al desinstalar se quitan el programa y el VST3. Tus presets y ajustes de
; %APPDATA%\Rubikeys\RK-61 no se tocan.
