# Uses the installed Windows app like a person would: real window, real mouse clicks, pictures
# of the desktop. Needs an unlocked desktop session; CI runs it.
#   pwsh tools/click-through.ps1 -App path\PrinterRevived.exe -Out folder
param([string]$App, [string]$Out)
$ErrorActionPreference = "Stop"
Add-Type -AssemblyName System.Windows.Forms, System.Drawing
Add-Type @"
using System; using System.Runtime.InteropServices;
public static class U {
  public struct P { public int X, Y; } public struct R { public int L, T, Rt, B; }
  [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
  [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out R r);
  [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr h, ref P p);
  [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
  [DllImport("user32.dll")] public static extern void mouse_event(uint f, uint x, uint y, uint d, UIntPtr e);
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
  [DllImport("user32.dll")] public static extern uint GetDpiForWindow(IntPtr h);
}
"@
$null = [U]::SetProcessDPIAware()
New-Item -ItemType Directory -Force $Out | Out-Null
$p = Start-Process $App -ArgumentList "--demo" -PassThru
Start-Sleep 8
$p.Refresh()
if ($p.HasExited) { throw "the app closed by itself ($($p.ExitCode))" }
if ($p.MainWindowTitle -ne "PrinterRevived") { throw "no window, title '$($p.MainWindowTitle)'" }
$h = $p.MainWindowHandle
$null = [U]::SetForegroundWindow($h)

# Points are measured from the window's right edge, where the settings are.
function Click($fromRight, $top) {
  $r = New-Object U+R; $null = [U]::GetClientRect($h, [ref]$r)
  $k = [U]::GetDpiForWindow($h) / 96
  $q = New-Object U+P; $q.X = $r.Rt - $fromRight * $k; $q.Y = $top * $k
  $null = [U]::ClientToScreen($h, [ref]$q)
  $null = [U]::SetCursorPos($q.X, $q.Y); Start-Sleep -Milliseconds 200
  [U]::mouse_event(2, 0, 0, 0, [UIntPtr]::Zero); Start-Sleep -Milliseconds 80
  [U]::mouse_event(4, 0, 0, 0, [UIntPtr]::Zero); Start-Sleep -Milliseconds 400
}
function Shot($name) {
  $b = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
  $i = New-Object System.Drawing.Bitmap $b.Width, $b.Height
  [System.Drawing.Graphics]::FromImage($i).CopyFromScreen(0, 0, 0, 0, $i.Size)
  $i.Save((Join-Path $Out "$name.png"))
}
Shot "desktop-1-ready"
Click 142 325; Start-Sleep 1; Shot "desktop-2-scanning"     # Scan
Start-Sleep 12; Shot "desktop-3-page"
$null = $p.CloseMainWindow(); Start-Sleep 2; Shot "desktop-4-closing"
if ($p.HasExited) { throw "closed without asking about the unsaved page" }
"asks before closing with an unsaved page"
Click 85 477                                                # Close
if (-not $p.WaitForExit(15000)) { Shot "desktop-5-stuck"; throw "the window did not close" }
"closed with exit $($p.ExitCode)"
if ($p.ExitCode -ne 0) { exit 1 }
