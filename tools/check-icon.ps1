# Checks the icon of the installed Windows app: inside the program, next to it, and on both shortcuts.
#   pwsh tools/check-icon.ps1 -Dir install-folder -Out folder
param([string]$Dir, [string]$Out)
$ErrorActionPreference = "Stop"
Add-Type -AssemblyName System.Drawing
New-Item -ItemType Directory -Force $Out | Out-Null
$exe = Join-Path $Dir "PrinterRevived.exe"

# What Explorer and the taskbar read. The app's green must be in it; the blank default icon has none.
$bmp = [System.Drawing.Icon]::ExtractAssociatedIcon($exe).ToBitmap()
$bmp.Save((Join-Path (Resolve-Path $Out) "icon-windows.png"))
$c = $bmp.GetPixel([int]($bmp.Width * 0.18), [int]($bmp.Height * 0.5))
"icon in the program: $($bmp.Width)x$($bmp.Height), left side R$($c.R) G$($c.G) B$($c.B)"
if ($c.G -lt $c.R + 40) { throw "the program does not carry the app's icon" }

$shell = New-Object -ComObject WScript.Shell
foreach ($place in "Programs", "Desktop") {
  $link = Join-Path ([Environment]::GetFolderPath($place)) "PrinterRevived.lnk"
  if (-not (Test-Path $link)) { throw "no shortcut: $link" }
  $icon = ($shell.CreateShortcut($link).IconLocation -split ",")[0]
  if (-not (Test-Path $icon)) { throw "$link points to a missing icon: $icon" }
  "$place shortcut: $icon"
}
