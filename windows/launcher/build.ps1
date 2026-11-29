# Builds "NFS2SE Launcher.exe" with the C# compiler of .NET Framework 4 (comes with Windows) and installs it
# in the game folder. -NoInstall only builds. Screenshots: see shots.ps1.
param([string]$Game = 'B:\DEV\NFSIISE 1.4.0', [switch]$NoInstall)
$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$csc = "$env:WINDIR\Microsoft.NET\Framework\v4.0.30319\csc.exe"
$out = Join-Path $here 'build'
New-Item -ItemType Directory -Force $out | Out-Null
$exe = Join-Path $out 'NFS2SE Launcher.exe'
$args = @('/nologo', '/target:winexe', '/optimize+', '/platform:anycpu', "/out:$exe", '/codepage:65001',
          '/r:System.dll', '/r:System.Drawing.dll', '/r:System.Windows.Forms.dll')
# icon of the user's own game (not stored in this repository)
$ico = @((Join-Path $Game 'NFS2SEN.ICO'), (Join-Path $Game 'tools\cd-original\NFS2SEN.ICO')) | Where-Object { Test-Path $_ } | Select-Object -First 1
if ($ico) { $args += "/win32icon:$ico" } else { Write-Warning 'NFS2SEN.ICO not found: building without an icon' }
$args += (Get-ChildItem $here -Filter *.cs | ForEach-Object FullName)
& $csc @args 2>&1 | Tee-Object (Join-Path $out 'build.log')
if ($LASTEXITCODE -ne 0) { throw "csc failed ($LASTEXITCODE), see build\build.log" }
if (-not $NoInstall) {
    Copy-Item $exe (Join-Path $Game 'NFS2SE Launcher.exe') -Force
    Write-Host "installed: $(Join-Path $Game 'NFS2SE Launcher.exe')"
}
