; Qualitron by DarthPoti - instalador para Windows (NSIS)
; Copyright (C) 2026 DarthPoti
; SPDX-License-Identifier: GPL-3.0-or-later
;
; makensis -DVERSION=1.0.0 -DPKG=<carpeta del paquete> -DOUTFILE=<exe> qualitron.nsi

Unicode true
!include "MUI2.nsh"
!include "LogicLib.nsh"
!include "StrFunc.nsh"
${StrLoc}
${UnStrLoc}

!ifndef VERSION
  !define VERSION "2.0.0"
!endif

Name "Qualitron by DarthPoti ${VERSION}"
OutFile "${OUTFILE}"
RequestExecutionLevel admin
InstallDir "$PROGRAMFILES64\obs-studio"
InstallDirRegKey HKLM "SOFTWARE\OBS Studio" ""
BrandingText "Qualitron by DarthPoti"
SetCompressor /SOLID lzma

!ifndef VIVERSION
  !define VIVERSION "${VERSION}"
!endif
VIProductVersion "${VIVERSION}.0"
VIAddVersionKey "ProductName" "Qualitron"
VIAddVersionKey "CompanyName" "DarthPoti"
VIAddVersionKey "LegalCopyright" "Copyright (C) 2026 DarthPoti - GPL-3.0-or-later"
VIAddVersionKey "FileDescription" "Instalador de Qualitron by DarthPoti"
VIAddVersionKey "FileVersion" "${VERSION}"
VIAddVersionKey "ProductVersion" "${VERSION}"

!define MUI_ABORTWARNING
!define MUI_ICON "${__FILEDIR__}\qualitron.ico"
!define MUI_UNICON "${__FILEDIR__}\qualitron.ico"
!define MUI_WELCOMEFINISHPAGE_BITMAP "${__FILEDIR__}\instalador-bienvenida.bmp"
!define MUI_UNWELCOMEFINISHPAGE_BITMAP "${__FILEDIR__}\instalador-bienvenida.bmp"
!define MUI_HEADERIMAGE
!define MUI_HEADERIMAGE_RIGHT
!define MUI_HEADERIMAGE_BITMAP "${__FILEDIR__}\instalador-cabecera.bmp"
!define MUI_HEADERIMAGE_UNBITMAP "${__FILEDIR__}\instalador-cabecera.bmp"
!define MUI_WELCOMEPAGE_TITLE "Qualitron by DarthPoti ${VERSION}"
!define MUI_WELCOMEPAGE_TEXT "Este asistente instalará Qualitron, el plugin de OBS que te avisa con un semáforo si tu directo de Twitch tiene calidades y te deja cambiar el título y la categoría desde un panel.$\r$\n$\r$\nSi OBS está abierto, te pedirá que lo cierres antes de copiar los archivos."
!define MUI_DIRECTORYPAGE_TEXT_TOP "Elige la carpeta donde está instalado OBS Studio (la que contiene bin, data y obs-plugins)."
!define MUI_FINISHPAGE_RUN
!define MUI_FINISHPAGE_RUN_TEXT "Abrir OBS Studio"
!define MUI_FINISHPAGE_RUN_FUNCTION AbrirOBS

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_LICENSE "${PKG}\LICENSE"
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "Spanish"

; Espera a que OBS este cerrado (necesario para sustituir la DLL)
!macro EsperarOBS
  esperar_obs:
    nsExec::ExecToStack 'tasklist /FI "IMAGENAME eq obs64.exe" /NH'
    Pop $0
    Pop $1
    ${StrLoc} $2 $1 "obs64.exe" ">"
    ${If} $2 != ""
      MessageBox MB_RETRYCANCEL|MB_ICONEXCLAMATION "OBS Studio está abierto.$\r$\n$\r$\nCiérralo y pulsa Reintentar para continuar." /SD IDCANCEL IDRETRY esperar_obs
      Abort
    ${EndIf}
!macroend
!macro UnEsperarOBS
  un_esperar_obs:
    nsExec::ExecToStack 'tasklist /FI "IMAGENAME eq obs64.exe" /NH'
    Pop $0
    Pop $1
    ${UnStrLoc} $2 $1 "obs64.exe" ">"
    ${If} $2 != ""
      MessageBox MB_RETRYCANCEL|MB_ICONEXCLAMATION "OBS Studio está abierto.$\r$\n$\r$\nCiérralo y pulsa Reintentar para continuar." /SD IDCANCEL IDRETRY un_esperar_obs
      Abort
    ${EndIf}
!macroend


Function .onVerifyInstDir
  IfFileExists "$INSTDIR\bin\64bit\obs64.exe" +2
    Abort
FunctionEnd

Function AbrirOBS
  SetOutPath "$INSTDIR\bin\64bit"
  Exec '"$INSTDIR\bin\64bit\obs64.exe"'
FunctionEnd

Section "Qualitron" SecMain
  !insertmacro EsperarOBS
  SetOutPath "$INSTDIR\obs-plugins\64bit"
  File "${PKG}\obs-plugins\64bit\*.dll"
  SetOutPath "$INSTDIR\data\obs-plugins\qualitron"
  File /r "${PKG}\data\obs-plugins\qualitron\*.*"
  SetOutPath "$INSTDIR\data\obs-plugins\qualitron"
  File "${PKG}\LICENSE"

  WriteUninstaller "$INSTDIR\data\obs-plugins\qualitron\desinstalar-qualitron.exe"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\Qualitron" "DisplayName" "Qualitron by DarthPoti (plugin de OBS)"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\Qualitron" "DisplayVersion" "${VERSION}"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\Qualitron" "Publisher" "DarthPoti"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\Qualitron" "InstallLocation" "$INSTDIR"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\Qualitron" "UninstallString" '"$INSTDIR\data\obs-plugins\qualitron\desinstalar-qualitron.exe"'
  WriteRegDWORD HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\Qualitron" "NoModify" 1
  WriteRegDWORD HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\Qualitron" "NoRepair" 1
SectionEnd

Section "Uninstall"
  !insertmacro UnEsperarOBS
  ; $INSTDIR aqui es la carpeta del desinstalador
  StrCpy $3 "$INSTDIR\..\..\.."
  Delete "$3\obs-plugins\64bit\qualitron.dll"
  RMDir /r "$3\data\obs-plugins\qualitron"
  DeleteRegKey HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\Qualitron"
SectionEnd
