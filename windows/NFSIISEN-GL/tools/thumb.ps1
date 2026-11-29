# thumb.ps1 out.png in1.png [in2.png ...]: contact sheet (2 columns, 640 px wide each) to look at captures quickly
param([string]$OutFile, [string[]]$In, [int]$W = 640, [string]$Crop = '')
Add-Type -AssemblyName System.Drawing
$In = @($In | ForEach-Object { $_ -split ';' } | Where-Object { $_ })
$cols = [math]::Min(2, $In.Count); $rows = [math]::Ceiling($In.Count / $cols)
$ims = $In | ForEach-Object { [Drawing.Image]::FromFile($_) }
$c = $null; if ($Crop) { $c = $Crop -split ',' | ForEach-Object { [double]$_ } }   # fractions x,y,w,h
$ar = if ($c) { ($ims[0].Height * $c[3]) / ($ims[0].Width * $c[2]) } else { $ims[0].Height / $ims[0].Width }
$H = [int]($W * $ar)
$b = New-Object Drawing.Bitmap ($W * $cols), (($H + 18) * $rows)
$g = [Drawing.Graphics]::FromImage($b); $g.Clear([Drawing.Color]::Gray); $g.InterpolationMode = 'HighQualityBicubic'
$f = New-Object Drawing.Font 'Arial', 10
for ($i = 0; $i -lt $ims.Count; $i++) {
  $im = $ims[$i]; $x = ($i % $cols) * $W; $y = [math]::Floor($i / $cols) * ($H + 18)
  $src = if ($c) { New-Object Drawing.Rectangle ([int]($im.Width * $c[0])), ([int]($im.Height * $c[1])), ([int]($im.Width * $c[2])), ([int]($im.Height * $c[3])) } else { New-Object Drawing.Rectangle 0, 0, $im.Width, $im.Height }
  $g.DrawImage($im, (New-Object Drawing.Rectangle $x, ($y + 18), $W, $H), $src, 'Pixel')
  $g.DrawString([IO.Path]::GetFileName($In[$i]), $f, [Drawing.Brushes]::White, $x + 2, $y + 2)
  $im.Dispose()
}
$b.Save($OutFile, [Drawing.Imaging.ImageFormat]::Png)
