param([string]$Name, [string]$Out)
# Screenshot of the game window downscaled to 1280x720 (shots\<Out>.png).
$t = Split-Path $PSScriptRoot
& "$t\shotfull.ps1" -Name $Name -Out "${Out}_full" | Out-Null
Add-Type -AssemblyName System.Drawing
$src = "$t\..\shots\${Out}_full.png"
$b = [Drawing.Bitmap]::FromFile($src); $s = New-Object Drawing.Bitmap 1280, 720
$g = [Drawing.Graphics]::FromImage($s); $g.InterpolationMode = 'HighQualityBicubic'; $g.DrawImage($b, 0, 0, 1280, 720)
$s.Save("$t\..\shots\$Out.png"); $g.Dispose(); $s.Dispose(); $b.Dispose(); Remove-Item $src
