param([string]$Name = 'NFS2SEN-GL')
# Prints window and client rectangles of the game's main window (DPI aware).
Add-Type @'
using System; using System.Runtime.InteropServices;
public static class WI {
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern int GetWindowLong(IntPtr h, int i);
  [DllImport("user32.dll")] public static extern void SetProcessDPIAware();
  [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; }
}
'@
[WI]::SetProcessDPIAware()
$p = Get-Process $Name -ErrorAction SilentlyContinue | Select -First 1
if (-not $p) { 'GAME NOT RUNNING'; exit 1 }
$h = $p.MainWindowHandle
$r = New-Object WI+RECT
[WI]::GetWindowRect($h, [ref]$r) | Out-Null
$w = "window $($r.L),$($r.T)-$($r.R),$($r.B)"
[WI]::GetClientRect($h, [ref]$r) | Out-Null
"$w client $($r.R)x$($r.B) style 0x{0:x8}" -f [WI]::GetWindowLong($h, -16)
