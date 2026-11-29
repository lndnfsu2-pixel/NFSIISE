# Builds "NFS2SE Setup.exe" (installer) with the C# compiler of .NET Framework 4 (comes with Windows).
# Payload = our files from the working game folder + deltas against the CD and zaps166's release zips.
#   powershell -ExecutionPolicy Bypass -File build.ps1 -Cd J:\ [-Game "B:\DEV\NFSIISE 1.4.0"] [-ZapsDir <dir with the 2 zips>]
# The zips are downloaded from zaps166's GitHub when -ZapsDir does not have them.
param([string]$Game = 'B:\DEV\NFSIISE 1.4.0', [Parameter(Mandatory = $true)][string]$Cd, [string]$ZapsDir = '')
$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$out = Join-Path $here 'build'
New-Item -ItemType Directory -Force $out | Out-Null
$csc = "$env:WINDIR\Microsoft.NET\Framework\v4.0.30319\csc.exe"
$refs = @('/r:System.dll', '/r:System.Drawing.dll', '/r:System.Windows.Forms.dll', '/r:System.IO.Compression.dll', '/r:System.IO.Compression.FileSystem.dll')

if (-not $ZapsDir) { $ZapsDir = Join-Path $out 'zaps' }
New-Item -ItemType Directory -Force $ZapsDir | Out-Null
$se = Join-Path $ZapsDir 'nfs2se-win32-v1.4.0.zip'; $sen = Join-Path $ZapsDir 'Need.For.Speed.II.SE.zip'
if (-not (Test-Path $se))  { curl.exe -sL -o $se  https://github.com/zaps166/NFSIISE/releases/download/v1.4.0/nfs2se-win32-v1.4.0.zip }
if (-not (Test-Path $sen)) { curl.exe -sL -o $sen https://github.com/zaps166/NFSIISEN/releases/download/rel-03/Need.For.Speed.II.SE.zip }

& $csc /nologo /optimize+ "/out:$out\pack.exe" @refs "$here\Pack.cs" "$here\Delta.cs" "$here\Qfs.cs"
if ($LASTEXITCODE -ne 0) { throw 'pack.exe build failed' }
& "$out\pack.exe" $Game $Cd $se $sen "$out\payload"
if ($LASTEXITCODE -ne 0) { throw 'pack failed' }

$exe = Join-Path $out 'NFS2SE Setup.exe'
# the payload goes next to the programs as NFS2SE-data.dat (embedded, the 16 MB blob made antivirus ML call it a dropper)
Copy-Item "$out\payload.zip" (Join-Path $out 'NFS2SE-data.dat') -Force
$args = @('/nologo', '/target:winexe', '/optimize+', '/platform:anycpu', "/out:$exe", '/codepage:65001') + $refs
# icon of the user's own CD (not stored in this repository)
$ico = @((Join-Path $Cd 'NFS2SEN.ICO'), (Join-Path $Game 'tools\cd-original\NFS2SEN.ICO')) | Where-Object { Test-Path $_ } | Select-Object -First 1
if ($ico) { $args += "/win32icon:$ico" }
$args += @("$here\Installer.cs", "$here\Iso.cs", "$here\Update.cs", "$here\Delta.cs", "$here\Qfs.cs")
& $csc @args 2>&1 | Tee-Object (Join-Path $out 'build.log')
if ($LASTEXITCODE -ne 0) { throw "csc failed ($LASTEXITCODE), see build\build.log" }
Write-Host "built: $exe ($((Get-Item $exe).Length) bytes)"

# "NFS2SE Update.exe": same payload, only updates an installed game (no CD, no zaps zips; Update.cs)
$upd = Join-Path $out 'NFS2SE Update.exe'
$uargs = ($args | ForEach-Object { if ($_ -like '/out:*') { "/out:$upd" } else { $_ } }) + @('/define:UPDATE', '/nowarn:162')
& $csc @uargs 2>&1 | Tee-Object (Join-Path $out 'build-update.log')
if ($LASTEXITCODE -ne 0) { throw "csc (update) failed ($LASTEXITCODE), see build\build-update.log" }
Write-Host "built: $upd ($((Get-Item $upd).Length) bytes)"

# Release zip for GitHub / RecompLauncher: recomplauncher.json at the top, next to the setup program it runs.
# Name = system + processor (32-bit game), see RecompLauncher docs/DEVELOPERS.md "Releases that install cleanly".
$ver = (Get-Item $exe).VersionInfo.FileVersion -replace '^(\d+\.\d+)\.0\.0$', '$1'
$stage = Join-Path $out 'release\stage'
Remove-Item -Recurse -Force (Join-Path $out 'release') -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force $stage | Out-Null
Copy-Item $exe, $upd, (Join-Path $out 'NFS2SE-data.dat'), (Join-Path $here 'recomplauncher.json'), (Join-Path $Game 'LICENSE.txt'), (Join-Path $Game 'CREDITS.txt') $stage
$zip = Join-Path $out "release\NFS2SE-v$ver-Windows-x86.zip"
Add-Type -AssemblyName System.IO.Compression.FileSystem
[IO.Compression.ZipFile]::CreateFromDirectory($stage, $zip)
Remove-Item -Recurse -Force $stage
Write-Host "release: $zip ($((Get-Item $zip).Length) bytes)"

# Ready files: only our own files (as installed), no installer and nothing made from EA files, to paste into a
# folder built by hand from the CD and zaps166's zips. No "Windows-x86" in the name: RecompLauncher picks by it.
$stage = Join-Path $out 'release\stage-files'
Copy-Item -Recurse (Join-Path $out 'payload\files') $stage
Copy-Item (Join-Path $here 'release-files\*') $stage
$fzip = Join-Path $out "release\NFS2SE-v$ver-ready-files.zip"
# entries named with '/' (CreateFromDirectory on .NET Framework writes '\', which other unzippers take as part of the name)
Add-Type -AssemblyName System.IO.Compression
$fz = [IO.Compression.ZipFile]::Open($fzip, 'Create')
try {
    foreach ($f in Get-ChildItem $stage -Recurse -File) {
        $name = $f.FullName.Substring($stage.Length + 1).Replace('\', '/')
        [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($fz, $f.FullName, $name, 'Optimal')
    }
} finally { $fz.Dispose() }
Remove-Item -Recurse -Force $stage
Write-Host "ready files: $fzip ($((Get-Item $fzip).Length) bytes)"
