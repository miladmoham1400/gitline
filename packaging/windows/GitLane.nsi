Unicode true
!include "LogicLib.nsh"
!include "x64.nsh"
RequestExecutionLevel user
Name "GitLane"
InstallDir "$LOCALAPPDATA\Programs\GitLane"
SetCompressor /SOLID lzma
OutFile "${OUTPUT_FILE}"
ShowInstDetails show
ShowUninstDetails show


Page directory
Page instfiles
UninstPage uninstConfirm
UninstPage instfiles

!define UNINSTALL_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\GitLane"

Function .onInit
    ${IfNot} ${RunningX64}
        MessageBox MB_OK|MB_ICONSTOP "GitLane requires 64-bit Windows."
        Abort
    ${EndIf}
FunctionEnd

Section "GitLane"
    SetRegView 64
    SetShellVarContext current
    !include "${MANIFEST_DIR}\install.nsh"
    WriteUninstaller "$INSTDIR\Uninstall.exe"
    CreateDirectory "$SMPROGRAMS\GitLane"
    CreateShortcut "$SMPROGRAMS\GitLane\GitLane.lnk" "$INSTDIR\gitlane.exe"

    WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayName" "GitLane"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayVersion" "${APP_VERSION}"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "InstallLocation" "$INSTDIR"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
    WriteRegDWORD HKCU "${UNINSTALL_KEY}" "NoModify" 1
    WriteRegDWORD HKCU "${UNINSTALL_KEY}" "NoRepair" 1
SectionEnd

Section "Uninstall"
    SetRegView 64
    SetShellVarContext current
    Delete "$SMPROGRAMS\GitLane\GitLane.lnk"
    RMDir "$SMPROGRAMS\GitLane"
    DeleteRegKey HKCU "${UNINSTALL_KEY}"
    !include "${MANIFEST_DIR}\uninstall.nsh"
    Delete "$INSTDIR\Uninstall.exe"
    RMDir "$INSTDIR"
SectionEnd
