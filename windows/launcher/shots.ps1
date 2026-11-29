# Copies the screenshots used by the launcher into <game>\launcher\shots as JPG (max 1280 px wide).
# Screenshots are of the user's own game and stay out of this repository.
param([string]$Game = 'B:\DEV\NFSIISE 1.4.0', [string]$Src = 'B:\DEV\src-zaps\NFSIISEN-GL\shots')
Add-Type -AssemblyName System.Drawing
$dst = Join-Path $Game 'launcher\shots'
New-Item -ItemType Directory -Force $dst | Out-Null

# launcher image name = source file (relative to $Src); later captures live in $Src\launcher
$map = [ordered]@{
    'exe_sw'           = 'sw169_after.png'
    'exe_swgl'         = 'hp169_after.png'
    'exe_glide'        = 'sea169_drive1.png'
    'exe_glidegl'      = 'launcher\glidegl_race.png'
    'aspect_43'        = 'sw43_after.png'
    'aspect_43_glidegl' = 'launcher\glidegl_43.png'
    'aspect_43_glide'  = 'launcher\glide_43.png'
    'aspect_43s'       = 'hp43s_after.png'
    'aspect_169'       = 'hp169_after.png'
    'aspect_169_sw'    = 'sw169_after.png'
    'aspect_169_swgl'  = 'hp169_after.png'
    'aspect_169_glide' = 'sea169_drive1.png'
    'aspect_169_glidegl' = 'launcher\glidegl_race.png'
    'aspect_219'       = 'gl219b_after.png|0,53,800,344'
    'aspect_219_sw'    = 'sw219b_after.png|0,53,800,344'
    'aspect_219_swgl'  = 'gl219b_after.png|0,53,800,344'
    'aspect_219_glide' = 'sea219_full.png|0,258,3840,1644'
    'aspect_219_glidegl' = 'launcher\glidegl_219.png'
    'display_full'     = 'hp169_after.png'
    # "file|x,y,w,h" = crop of a full-desktop capture around the game window
    'display_window_sw' = 'launcher\win_sw.png|853,455,2133,1200'
    'display_window_swgl' = 'launcher\win_gl.png|853,455,2133,1200'
    'display_window_glidegl' = 'launcher\win_glidegl.png|960,540,1920,1080'
    'display_window_glide' = 'launcher\win_glide.png|0,0,1920,1080'
    'cockpit_1'        = 'gl_cockpit_full.png'
    'cockpit_1_glidegl' = 'launcher\cockpit_1_glidegl.png'
    'cockpit_0_glidegl' = 'launcher\cockpit_0_glidegl.png'
    'cockpit_1_glide'  = 'launcher\cockpit_1_glide.png'
    'cockpit_0_glide'  = 'launcher\cockpit_0_glide.png'
    'horizon_0_glidegl' = 'launcher\horizon_0_glidegl.png'
    'filter_1_glidegl' = 'launcher\filter_1_glidegl.png'
    'filter_0_glidegl' = 'launcher\filter_0_glidegl.png'
    'section_cockpit_sw'   = 'sw169_cam2.png'
    'section_cockpit_swgl' = 'hpd_cam2.png'
    'detail_3'         = 'z1_cars.png'
    'detail_1'         = 'z0_cars.png'
    'lang_english'     = 'launcher\lang_english.png'
    'lang_french'      = 'launcher\lang_french.png'
    'lang_german'      = 'launcher\lang_german.png'
    'lang_italian'     = 'launcher\lang_italian.png'
    'lang_spanish'     = 'launcher\lang_spanish.png'
    'lang_swedish'     = 'launcher\lang_swedish.png'
}

# 2026-11-22 captures (NFSIISEN-GL tools\lshot_batch.ps1): Mystic Peaks + McLaren F1 in every version, one race per
# option value, files lshot2\<tag>_<shot>.png (go = 9 s, a = 6.5 s, brake = while braking). Options that change only
# part of the picture are cropped there (fractions x,y,w,h). These replace the older entries above.
$rules = @(
    @('^display_window_', 'desk', ''),             # NFSIISEN-GL tools\deskblur.ps1: window sharp, desktop blurred
    @('^(exe|aspect|cockpit|horizon)_', 'go', ''),
    @('^detail_',    'go', '0.3,0.15,0.45,0.4'),     # draw distance: the far end of the street
    @('^filter_',    'go', '0.3,0.42,0.4,0.3'),      # texture filter: cobbles in the distance
    @('^(sharpen|texscale)_', 'go', '0.0,0.15,0.42,0.42'),   # wall and tree texture
    @('^cardist_',   'a', '0.43,0.36,0.26,0.2'),    # AI cars ahead
    @('^aa_',        'go', '0.0,0.45,0.4,0.35'),    # railing edges
    @('^brakeglow_', 'brake', '0.36,0.55,0.26,0.3') # rear of the player's car
)
function Rule($tag) { foreach ($r in $rules) { if ($tag -match $r[0]) { return $r } }; return $null }
$new = Join-Path $Src 'lshot2'
Get-ChildItem $new -Filter '*_go.png' | ForEach-Object {
    $tag = $_.Name -replace '_go\.png$', ''
    $r = Rule $tag; if (-not $r) { return }
    $f = "lshot2\${tag}_$($r[1]).png"; if ($r[2]) { $f += '|' + $r[2] }
    $map[$tag] = $f
}
# values equal to the common base of the batch: the picture is the base race of that version
# (base value, picture it equals, versions that have the option)
$same = @(
    @('detail_3', 'exe', 'sw swgl glide glidegl'), @('aspect_169', 'exe', 'sw swgl glide glidegl'),
    @('display_full', 'exe', 'sw swgl glide glidegl'), @('filter_af16', 'exe', 'swgl glidegl'), @('filter_1', 'exe', 'glide'),
    @('sharpen_0', 'exe', 'swgl glidegl'), @('cardist_25', 'exe', 'sw swgl'), @('texscale_1', 'exe', 'glidegl'),
    @('aa_4x', 'exe', 'glide'), @('horizon_76', 'cockpit_1', 'glidegl'))
foreach ($s in $same) {
    foreach ($e in $s[2] -split ' ') {
        $from = "$($s[1])_$e"; if (-not (Test-Path (Join-Path $new "${from}_go.png"))) { continue }
        $r = if ($s[0] -eq 'display_full') { Rule 'exe_' } else { Rule $s[0] }
        $f = "lshot2\${from}_$($r[1]).png"; if ($r[2]) { $f += '|' + $r[2] }
        $map["$($s[0])_$e"] = $f
    }
}

$enc = [System.Drawing.Imaging.ImageCodecInfo]::GetImageEncoders() | Where-Object MimeType -eq 'image/jpeg'
$ep = New-Object System.Drawing.Imaging.EncoderParameters 1
$ep.Param[0] = New-Object System.Drawing.Imaging.EncoderParameter ([System.Drawing.Imaging.Encoder]::Quality), 88L
$missing = @()
foreach ($k in $map.Keys) {
    $parts = $map[$k] -split '\|'
    $p = Join-Path $Src $parts[0]
    if (-not (Test-Path $p)) { $missing += "$k <- $($map[$k])"; continue }
    $im = [System.Drawing.Image]::FromFile($p)
    $rect = New-Object System.Drawing.Rectangle 0, 0, $im.Width, $im.Height
    if ($parts.Count -gt 1) {
        # crop in pixels "x,y,w,h", or in fractions of the picture "0.25,0.3,0.5,0.4" (any resolution)
        $c = $parts[1] -split ',' | ForEach-Object { [double]::Parse($_, [Globalization.CultureInfo]::InvariantCulture) }
        if ($parts[1].Contains('.')) { $c = @(($c[0] * $im.Width), ($c[1] * $im.Height), ($c[2] * $im.Width), ($c[3] * $im.Height)) }
        $rect = New-Object System.Drawing.Rectangle ([int]$c[0]), ([int]$c[1]), ([int]$c[2]), ([int]$c[3])
    }
    $w = [math]::Min(1280, $rect.Width); $h = [int]($rect.Height * $w / $rect.Width)
    $bmp = New-Object System.Drawing.Bitmap $w, $h
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.InterpolationMode = 'HighQualityBicubic'
    $g.DrawImage($im, (New-Object System.Drawing.Rectangle 0, 0, $w, $h), $rect, [System.Drawing.GraphicsUnit]::Pixel)
    $bmp.Save((Join-Path $dst "$k.jpg"), $enc, $ep)
    $g.Dispose(); $bmp.Dispose(); $im.Dispose()
}
Write-Host "shots in $dst"
if ($missing) { Write-Host "missing:"; $missing | ForEach-Object { Write-Host "  $_" } }
