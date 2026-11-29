@echo off
echo This deletes the game folder (saves and settings included):
echo   "{DEST}"
choice /M "Continue"
if errorlevel 2 exit /b
{LINKS}
reg delete "HKCU\Software\Microsoft\Windows\CurrentVersion\Uninstall\NFS2SE" /f >nul 2>nul
cd /d "%TEMP%"
(goto) 2>nul & rd /s /q "{DEST}"
