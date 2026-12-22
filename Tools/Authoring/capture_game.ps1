param(
    [string]$OutFile = "Docs\screenshots\game_shot.png",
    [int]$WaitSec = 22,
    [string]$Actions = "",
    [int]$HoldSec = 0
)
Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Drawing
Add-Type @"
using System;
using System.Runtime.InteropServices;
public class WinCap {
    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left, Top, Right, Bottom; }
    [StructLayout(LayoutKind.Sequential)] public struct POINT { public int X, Y; }
    [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr hWnd, out RECT r);
    [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr hWnd, ref POINT p);
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr hWnd);
    [DllImport("user32.dll")] public static extern bool SetCursorPos(int X, int Y);
    [DllImport("user32.dll")] public static extern void mouse_event(uint flags, uint dx, uint dy, uint data, UIntPtr extra);
    [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr hWnd, int cmd);
    [DllImport("user32.dll")] public static extern bool BringWindowToTop(IntPtr hWnd);
    [DllImport("user32.dll")] public static extern IntPtr SetActiveWindow(IntPtr hWnd);
    [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr hWnd, IntPtr hWndAfter, int X, int Y, int cx, int cy, uint flags);
    [DllImport("user32.dll")] public static extern void keybd_event(byte vk, byte scan, uint flags, UIntPtr extra);
    [DllImport("user32.dll")] public static extern bool GetCursorPos(out POINT p);
    [DllImport("user32.dll", CharSet=CharSet.Auto)] public static extern int GetWindowText(IntPtr hWnd, System.Text.StringBuilder sb, int max);
}
"@
$proj = $PSScriptRoot
while (-not (Test-Path (Join-Path $proj 'Inventory.uproject'))) { $proj = Split-Path $proj -Parent }
$log = Join-Path $proj 'Saved\Logs\game.log'
if (Test-Path $log) { Remove-Item $log -Force -ErrorAction SilentlyContinue }
$args = @("`"$proj\Inventory.uproject`"", '-game', '-windowed', '-ResX=1600', '-ResY=900', '-nosplash', '-log', "-abslog=`"$log`"")
$p = Start-Process -FilePath 'C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe' -ArgumentList $args -PassThru
$deadline = (Get-Date).AddSeconds($WaitSec)
$hwnd = [IntPtr]::Zero
while ((Get-Date) -lt $deadline) {
    Start-Sleep -Milliseconds 800
    $proc = Get-Process -Id $p.Id -ErrorAction SilentlyContinue
    if (-not $proc) { break }
    if ($proc.MainWindowHandle -ne [IntPtr]::Zero -and $proc.MainWindowTitle -match 'Inventory') { $hwnd = $proc.MainWindowHandle; if ((Get-Date) -gt $deadline.AddSeconds(-8)) { break } }
}
if ($hwnd -eq [IntPtr]::Zero) { Write-Output "NO_WINDOW"; if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force }; exit 1 }
[WinCap]::ShowWindow($hwnd, 5) | Out-Null
[WinCap]::keybd_event(0x12, 0, 0, [UIntPtr]::Zero)
[WinCap]::keybd_event(0x12, 0, 2, [UIntPtr]::Zero)
[WinCap]::BringWindowToTop($hwnd) | Out-Null
[WinCap]::SetForegroundWindow($hwnd) | Out-Null
[WinCap]::SetActiveWindow($hwnd) | Out-Null
[WinCap]::SetWindowPos($hwnd, [IntPtr](-1), 0, 0, 0, 0, 0x0003) | Out-Null
Start-Sleep -Seconds 3
$fg = [WinCap]::GetForegroundWindow()
$sb = New-Object System.Text.StringBuilder 256
[WinCap]::GetWindowText($fg, $sb, 256) | Out-Null
Write-Output "FOREGROUND=$fg TITLE=$($sb.ToString()) HWND=$hwnd"

function Get-ClientOrigin([IntPtr]$h) {
    $pt = New-Object WinCap+POINT
    $pt.X = 0; $pt.Y = 0
    [WinCap]::ClientToScreen($h, [ref]$pt) | Out-Null
    return $pt
}
function Capture([string]$path) {
    $r = New-Object WinCap+RECT
    [WinCap]::GetClientRect($hwnd, [ref]$r) | Out-Null
    $o = Get-ClientOrigin $hwnd
    $w = $r.Right - $r.Left; $h = $r.Bottom - $r.Top
    $bmp = New-Object System.Drawing.Bitmap $w, $h
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.CopyFromScreen($o.X, $o.Y, 0, 0, (New-Object System.Drawing.Size($w, $h)))
    $outPath = Join-Path $proj $path
    $bmp.Save($outPath, [System.Drawing.Imaging.ImageFormat]::Png)
    $g.Dispose(); $bmp.Dispose()
    Write-Output "CAPTURED $path ${w}x${h} at $($o.X),$($o.Y)"
}
function MoveMouse([double]$rx, [double]$ry) {
    $r = New-Object WinCap+RECT
    [WinCap]::GetClientRect($hwnd, [ref]$r) | Out-Null
    $o = Get-ClientOrigin $hwnd
    $w = $r.Right - $r.Left; $h = $r.Bottom - $r.Top
    [WinCap]::SetCursorPos([int]($o.X + $rx * $w), [int]($o.Y + $ry * $h)) | Out-Null
    $cp = New-Object WinCap+POINT
    [WinCap]::GetCursorPos([ref]$cp) | Out-Null
    Start-Sleep -Milliseconds 60
    [WinCap]::mouse_event(0x0001, 2, 1, 0, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 60
    [WinCap]::mouse_event(0x0001, 1, 0, 0, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 60
    [WinCap]::mouse_event(0x0001, 0, 0, 0, [UIntPtr]::Zero)
    Write-Output "MOUSE to $( [int]($o.X + $rx * $w) ),$( [int]($o.Y + $ry * $h) ) actual $($cp.X),$($cp.Y)"
}
function Click() {
    [WinCap]::mouse_event(0x0002, 0, 0, 0, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 80
    [WinCap]::mouse_event(0x0004, 0, 0, 0, [UIntPtr]::Zero)
}

if ($Actions -ne "") {
    Write-Output "ACTIONS=$Actions"
    $items = $Actions.Split('|')
    foreach ($item in $items) {
        $parts = $item.Split(':')
        if ($parts[0] -eq 'move') { MoveMouse ([double]$parts[1]) ([double]$parts[2]); Start-Sleep -Milliseconds 500 }
        elseif ($parts[0] -eq 'click') { Click; Start-Sleep -Milliseconds 900 }
        elseif ($parts[0] -eq 'wait') { Start-Sleep -Milliseconds ([int]$parts[1]) }
        elseif ($parts[0] -eq 'shot') { Capture $parts[1] }
    }
} else {
    Capture $OutFile
}

if ($HoldSec -le 0) {
    Start-Sleep -Milliseconds 300
    if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue }
} else {
    Start-Sleep -Seconds $HoldSec
    if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue }
}
Write-Output "DONE"

