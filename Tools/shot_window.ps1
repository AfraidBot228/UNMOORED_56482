# Starts a packaged exe in a window, waits, saves a picture of the game window from the screen, closes the game.
# For Shipping builds: they have no F9 screenshot key and no log. The mouse is not touched, so it also shoots what a click
# would close (the advice screen before the menu): -Exe UnrealEditor.exe -Arguments "<.uproject> /Game/Maps/Bridge -game".
param([string]$Exe, [string]$Out, [int]$WaitSeconds = 20, [string]$Arguments = '')
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
Add-Type -Namespace Win32 -Name U -MemberDefinition @'
[StructLayout(LayoutKind.Sequential)] public struct POINT { public int X, Y; }
[StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left, Top, Right, Bottom; }
[DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern IntPtr FindWindowEx(IntPtr parent, IntPtr after, string windowClass, string title);
[DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr window, out uint processId);
[DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr window);
[DllImport("user32.dll")] public static extern int GetWindowTextLength(IntPtr window);
[DllImport("user32.dll")] public static extern bool PostMessage(IntPtr window, uint message, IntPtr wParam, IntPtr lParam);
[DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr window, out RECT rect);
[DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr window, ref POINT point);
[DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr window, IntPtr insertAfter, int x, int y, int width, int height, uint flags);
'@
$Game = Start-Process -FilePath $Exe -ArgumentList (@($Arguments -split ' ' | Where-Object { $_ }) + @('-windowed', '-ResX=1280', '-ResY=720')) -PassThru
Start-Sleep -Seconds $WaitSeconds
$Ids = @($Game.Id) + @(Get-CimInstance Win32_Process -Filter "ParentProcessId=$($Game.Id)" | ForEach-Object { $_.ProcessId })
$Window = [IntPtr]::Zero
$Found = [IntPtr]::Zero
while ($true) {
    $Window = [Win32.U]::FindWindowEx([IntPtr]::Zero, $Window, 'UnrealWindow', [NullString]::Value)
    if ($Window -eq [IntPtr]::Zero) { break }
    $OwnerId = 0
    [void][Win32.U]::GetWindowThreadProcessId($Window, [ref]$OwnerId)
    if ($Ids -contains $OwnerId -and [Win32.U]::IsWindowVisible($Window) -and [Win32.U]::GetWindowTextLength($Window) -gt 0) { $Found = $Window; break }
}
if ($Found -eq [IntPtr]::Zero) { Get-Process -Id $Ids -ErrorAction SilentlyContinue | Stop-Process -Force; throw 'Game window not found' }
[void][Win32.U]::SetWindowPos($Found, [IntPtr](-1), 0, 0, 0, 0, 0x13)
Start-Sleep -Seconds 1
$Area = New-Object Win32.U+RECT
[void][Win32.U]::GetClientRect($Found, [ref]$Area)
$Corner = New-Object Win32.U+POINT
[void][Win32.U]::ClientToScreen($Found, [ref]$Corner)
$Bitmap = New-Object System.Drawing.Bitmap($Area.Right, $Area.Bottom)
$Graphics = [System.Drawing.Graphics]::FromImage($Bitmap)
$Graphics.CopyFromScreen($Corner.X, $Corner.Y, 0, 0, $Bitmap.Size)
$Bitmap.Save($Out, [System.Drawing.Imaging.ImageFormat]::Png)
Write-Output "Window $($Area.Right)x$($Area.Bottom) saved to $Out"
[void][Win32.U]::PostMessage($Found, 0x10, [IntPtr]::Zero, [IntPtr]::Zero)
if (-not $Game.WaitForExit(30000)) { Get-Process -Id $Ids -ErrorAction SilentlyContinue | Stop-Process -Force }
