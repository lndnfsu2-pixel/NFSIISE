@echo off
echo Isto apaga a pasta do jogo (inclusive saves e configuracoes):
echo   "{DEST}"
choice /M "Continuar"
if errorlevel 2 exit /b
{LINKS}
reg delete "HKCU\Software\Microsoft\Windows\CurrentVersion\Uninstall\NFS2SE" /f >nul 2>nul
cd /d "%TEMP%"
(goto) 2>nul & rd /s /q "{DEST}"
