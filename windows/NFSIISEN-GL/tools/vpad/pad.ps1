# Appends commands for the running vpad.exe and waits (max 60 s) until they have been executed.
# Example: pad.ps1 'tap A 300' 'wait 1000' 'rt 1'
$cmd = Join-Path $PSScriptRoot 'cmd.txt'
$log = "$cmd.log"
function CountLines { try { $fs = [IO.File]::Open($log, 'Open', 'Read', 'ReadWrite'); $sr = New-Object IO.StreamReader($fs); $n = 0; while ($null -ne $sr.ReadLine()) { $n++ }; $sr.Close(); $n } catch { 0 } }
$before = CountLines
$lines = @($args | ForEach-Object { "$_" })
$text = [Text.Encoding]::ASCII.GetBytes((($lines -join "`n") + "`n"))
for ($i = 0; $i -lt 50; $i++) {
  try { $fs = [IO.File]::Open($cmd, 'Append', 'Write', 'ReadWrite'); $fs.Write($text, 0, $text.Length); $fs.Close(); break } catch { Start-Sleep -Milliseconds 50 }
}
$deadline = (Get-Date).AddSeconds(60)
while ((Get-Date) -lt $deadline) {
  if ((CountLines) -ge $before + $lines.Count) { break }
  Start-Sleep -Milliseconds 100
}
