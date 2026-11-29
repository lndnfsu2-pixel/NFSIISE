param([string]$Exe = 'NFS2SEN-GL.EXE', [string]$Tag = 'fkt', [string[]]$Keys = @('f1','f2','f3','f4','f5','f6','f7','f8','f9','f10','f11','f12'), [switch]$Drive)
# Function-key test: starts a race (race.ps1), then for each key: screenshot, press, screenshot,
# audio peak (peak.exe), press again (toggle back). Shots: shots\<Tag>_<key>_a/_b.png. Log: shots\<Tag>.log
$name = [IO.Path]::GetFileNameWithoutExtension($Exe)
$d = Join-Path $PSScriptRoot 'drive.ps1'
$peak = Join-Path $PSScriptRoot 'peak.exe'
$log = Join-Path $PSScriptRoot "..\shots\$Tag.log"
& (Join-Path $PSScriptRoot 'race.ps1') -Exe $Exe -Tag $Tag -Keep | Out-Null
if ($Drive) { & $d -Name $name -Keys 'up:4' -Out "..\shots\${Tag}_go" | Out-Null }
function Peak { $p = Get-Process $name -ErrorAction SilentlyContinue | Select -First 1; if ($p) { (& $peak $p.Id 15) -join ' ' } }
"start peak: $(Peak)" | Set-Content $log
foreach ($k in $Keys) {
  & $d -Name $name -Keys $(if ($Drive) {'up:1.0'} else {'wait:0.5'}) -Out "..\shots\${Tag}_${k}_a" | Out-Null
  & $d -Name $name -Keys "${k}:0.3 wait:1.5" -Out "..\shots\${Tag}_${k}_b" | Out-Null
  "$k peak after 1st press: $(Peak)" | Add-Content $log
  if ($k -eq 'f1') { & $d -Name $name -Keys "f1:0.3 wait:1.5" -Out "..\shots\${Tag}_${k}_c" | Out-Null }
  elseif ($k -ne 'f11') { & $d -Name $name -Keys "${k}:0.3 wait:1.2" -Out "..\shots\${Tag}_${k}_c" | Out-Null }
  "$k peak after 2nd press: $(Peak)" | Add-Content $log
}
Get-Process $name -ErrorAction SilentlyContinue | Stop-Process -Force
Get-Content $log
