@echo off
setlocal
cd /d "%~dp0"
where cl >nul 2>nul && goto ready
for /f "usebackq tokens=*" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do call "%%i\VC\Auxiliary\Build\vcvars64.bat"
:ready
if not exist out mkdir out
"%WINDIR%\Microsoft.NET\Framework64\v4.0.30319\csc.exe" /nologo /target:winexe /optimize+ /out:out\DriveXShare.exe /reference:System.Security.dll /reference:System.IO.Compression.dll /reference:out\deps\qr\lib\net40\QRCoder.dll /resource:out\deps\qr\lib\net40\QRCoder.dll,qr.dll Share.cs Library.cs SharePanel.cs Previews.cs || exit /b 1
rc /nologo /fo out\app.res app.rc || exit /b 1
cl /nologo /std:c++17 /utf-8 /EHsc /O2 /MT /W4 /DUNICODE /D_UNICODE /DNOMINMAX /Fo:out\ /Fe:out\DriveX-0.7.exe main.cpp out\app.res user32.lib gdi32.lib gdiplus.lib winmm.lib shell32.lib shlwapi.lib comdlg32.lib bcrypt.lib dwmapi.lib ole32.lib advapi32.lib /link /SUBSYSTEM:WINDOWS /DYNAMICBASE /NXCOMPAT
exit /b %errorlevel%
