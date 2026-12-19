; Inno Setup script for the Athanor Windows VST3 installer.
; Build with:
;   ISCC /DAppVersion=<x.y.z> /DSourceDir=<dir containing Athanor.vst3> /DRepoDir=<repo root> /O<outdir> installer\Athanor.iss

#ifndef AppVersion
  #error AppVersion must be defined
#endif
#ifndef SourceDir
  #error SourceDir must be defined
#endif
#ifndef RepoDir
  #error RepoDir must be defined
#endif

[Setup]
AppId={{49D6DD99-696A-45CD-A30C-6275A7D5C859}
AppName=Athanor
AppVersion={#AppVersion}
AppVerName=Athanor {#AppVersion}
AppPublisher=Latticeworks1
AppPublisherURL=https://github.com/Latticeworks1/Athanor
AppSupportURL=https://github.com/Latticeworks1/Athanor/issues
; The plugin goes into the shared VST3 folder; {app} only holds the uninstaller.
DefaultDirName={autopf}\Athanor
DisableDirPage=yes
DisableProgramGroupPage=yes
UninstallFilesDir={app}
UninstallDisplayName=Athanor {#AppVersion} (VST3)
LicenseFile={#RepoDir}\LICENSE
PrivilegesRequired=admin
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputBaseFilename=Athanor-windows-setup
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
CloseApplications=no

[Files]
Source: "{#SourceDir}\Athanor.vst3\*"; DestDir: "{commoncf64}\VST3\Athanor.vst3"; Flags: recursesubdirs createallsubdirs ignoreversion

[UninstallDelete]
Type: filesandordirs; Name: "{commoncf64}\VST3\Athanor.vst3"

[Messages]
FinishedLabel=Athanor has been installed to the shared VST3 folder. Rescan plugins in your DAW to find it.
