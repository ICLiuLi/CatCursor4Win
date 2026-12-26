@echo off
setlocal
cd /d "%~dp0"
if not defined VCToolsInstallDir (
  for /f "usebackq tokens=*" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do call "%%i\VC\Auxiliary\Build\vcvars64.bat"
)
set OUT=..\..\dist\native
if not exist "%OUT%" mkdir "%OUT%"
if /i not "%1"=="quick" (
  call npm ci --no-audit --no-fund || exit /b 1
  node bake.cjs "%OUT%" || exit /b 1
)
cl /nologo /O2 /std:c++17 /utf-8 /W4 /EHsc /MT /DUNICODE /D_UNICODE /Fo"%OUT%\update_install.obj" /Fe"%OUT%\CatCursorUpdate.exe" update_install.cpp user32.lib shell32.lib /link /SUBSYSTEM:WINDOWS /OPT:REF /OPT:ICF || exit /b 1
cl /nologo /O2 /MT /c /Fo"%OUT%\miniz_tinfl.obj" third_party\miniz_tinfl.c || exit /b 1
rc /nologo /fo "%OUT%\app.res" app.rc || exit /b 1
cl /nologo /O2 /std:c++17 /utf-8 /W4 /EHsc /MT /DUNICODE /D_UNICODE /I"%OUT%" /Fo"%OUT%\main.obj" /Fe"%OUT%\CatCursor.exe" main.cpp "%OUT%\app.res" "%OUT%\miniz_tinfl.obj" user32.lib gdi32.lib shell32.lib ole32.lib windowscodecs.lib shcore.lib uuid.lib winhttp.lib bcrypt.lib version.lib comctl32.lib /link /SUBSYSTEM:WINDOWS /MANIFEST:NO /OPT:REF /OPT:ICF
