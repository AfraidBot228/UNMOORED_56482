# Plays the game with the real mouse, step by step, like a player: starts the game in a 1280x720 window, then executes
# commands that are appended (one per line) to Saved\Remote\cmds.txt and reports each one to Saved\Remote\status.txt.
# Screenshots of the game window (with the cursor) go to Saved\Remote\shots. Used for bug hunting where a scripted
# -Drag is not enough: tutorial passes, night visits, dead-end checks (task 14, 26.11.2026). Example:
#   powershell -ExecutionPolicy Bypass -File Tools\mouse_session.ps1 -ExtraArgs "-SkipMenu -Tutorial=On"
#   echo until Tutor:.Approach 60 >> Saved\Remote\cmds.txt ; echo click 930 500 >> Saved\Remote\cmds.txt ; echo shot a1 >> ...
# Commands (coordinates are points of the 1280x720 window):
#   move X Y | glide X1 Y1 X2 Y2 ... SECONDS | click X Y | drag X1 Y1 X2 Y2 ... SECONDS | down | up | rdown | rup
#   key NAME | keydown NAME | keyup NAME (Escape, S, Down, A, D, W, Space) | wait SECONDS
#   until REGEX [TIMEOUT] (a new line of the game log matches: "Tutor: Course", "Click: IgnitionKey") | shot NAME | f9 | quit
# The mouse belongs to whoever sits at the computer: if the cursor leaves the place where the script put it, or another
# window comes to the front, the game is closed at once. Run one engine at a time (the queue of heavy operations).
# -Passive: someone is working at the computer. The mouse is not touched and nothing closes the game on foreign input:
# only wait, until, key, f9 and quit work (F9 frames do not need the window in front). Put the window out of the way
# with the engine keys in -ExtraArgs, e.g. "-WinX=-2400 -WinY=120" (second monitor).
param(
    [string]$Dir,
    [string]$ExtraArgs = '',
    [string]$PackagedExe,
    [int]$ResX = 1280,
    [int]$ResY = 720,
    [string]$Engine = 'C:\Program Files\Epic Games\UE_5.8',
    [switch]$Passive
)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
Add-Type -Namespace Win32 -Name R -MemberDefinition @'
[StructLayout(LayoutKind.Sequential)] public struct POINT { public int X, Y; }
[StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left, Top, Right, Bottom; }
[StructLayout(LayoutKind.Sequential)] public struct CURSORINFO { public int Size, Flags; public IntPtr Cursor; public POINT Position; }
[DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern IntPtr FindWindowEx(IntPtr parent, IntPtr after, string windowClass, string title);
[DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr window, out uint processId);
[DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr window);
[DllImport("user32.dll")] public static extern int GetWindowTextLength(IntPtr window);
[DllImport("user32.dll")] public static extern bool PostMessage(IntPtr window, uint message, IntPtr wParam, IntPtr lParam);
[DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr window, out RECT rect);
[DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr window, ref POINT point);
[DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr window, IntPtr insertAfter, int x, int y, int width, int height, uint flags);
[DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
[DllImport("user32.dll")] public static extern void mouse_event(int flags, int dx, int dy, int data, IntPtr extra);
[DllImport("user32.dll")] public static extern bool GetCursorInfo(ref CURSORINFO info);
[DllImport("user32.dll")] public static extern bool DrawIconEx(IntPtr dc, int x, int y, IntPtr icon, int width, int height, int step, IntPtr brush, int flags);
[StructLayout(LayoutKind.Sequential)] public struct LASTINPUTINFO { public uint Size; public uint Time; }
[DllImport("user32.dll")] public static extern bool GetLastInputInfo(ref LASTINPUTINFO info);
[DllImport("kernel32.dll")] public static extern uint GetTickCount();
[DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
[DllImport("user32.dll")] public static extern IntPtr WindowFromPoint(POINT point);
[DllImport("user32.dll")] public static extern IntPtr GetAncestor(IntPtr window, uint flags);
[DllImport("user32.dll")] public static extern bool GetCursorPos(out POINT point);
'@
# A person at the computer moves the cursor away from where we left it or brings another window forward: stop at once.
# (Last-input time is no use: something on this machine injects input now and then without moving the cursor.)
$script:MyPos = $null
function Mark-Input {
    $P = New-Object Win32.R+POINT
    [void][Win32.R]::GetCursorPos([ref]$P)
    $script:MyPos = $P
}
function Test-Foreign {
    if (-not $script:MyPos) { return $false }
    $P = New-Object Win32.R+POINT
    [void][Win32.R]::GetCursorPos([ref]$P)
    $Moved = ([Math]::Abs($P.X - $script:MyPos.X) + [Math]::Abs($P.Y - $script:MyPos.Y)) -gt 3
    return $Moved -or ($script:Clicked -and [Win32.R]::GetForegroundWindow() -ne $Window)
}
$script:Clicked = $false  # the first click brings the game forward; after it, another window in front means a person
$Root = Split-Path $PSScriptRoot -Parent
if (-not $Dir) { $Dir = Join-Path $Root 'Saved\Remote' }
[void](New-Item -ItemType Directory -Force $Dir)
$Commands = Join-Path $Dir 'cmds.txt'
$Status = Join-Path $Dir 'status.txt'
$Shots = Join-Path $Dir 'shots'
[void](New-Item -ItemType Directory -Force $Shots)
Set-Content $Commands '' -Encoding ASCII
Set-Content $Status "start $(Get-Date -Format HH:mm:ss)" -Encoding ASCII
function Say([string]$Text) {
    # The status file is read by the other side at any moment: retry the write instead of dying on a sharing clash.
    $Line = "$(Get-Date -Format HH:mm:ss.fff) $Text`r`n"
    for ($Try = 0; $Try -lt 50; $Try++) {
        try { [IO.File]::AppendAllText($Status, $Line); return } catch { Start-Sleep -Milliseconds 20 }
    }
}

if ($PackagedExe) {
    $Exe = $PackagedExe
    $GameArgs = @()
    $Log = $null
} else {
    $Exe = Join-Path $Engine 'Engine\Binaries\Win64\UnrealEditor.exe'
    $GameArgs = @("`"$Root\Unmoored.uproject`"", '/Game/Maps/Bridge', '-game')
    $Log = Join-Path $Root 'Saved\Logs\Unmoored.log'
    if (Test-Path $Log) { Remove-Item $Log }
}
$GameArgs += '-windowed', "-ResX=$ResX", "-ResY=$ResY", '-log', '-unattended'
if ($ExtraArgs) { $GameArgs += ($ExtraArgs -split ' ' | Where-Object { $_ }) }
$Game = Start-Process -FilePath $Exe -ArgumentList $GameArgs -PassThru
Say "pid $($Game.Id)"

function Find-Window {
    $Ids = @($Game.Id) + @(Get-CimInstance Win32_Process -Filter "ParentProcessId=$($Game.Id)" | ForEach-Object { $_.ProcessId })
    $Window = [IntPtr]::Zero
    while ($true) {
        $Window = [Win32.R]::FindWindowEx([IntPtr]::Zero, $Window, 'UnrealWindow', [NullString]::Value)
        if ($Window -eq [IntPtr]::Zero) { return $Window }
        $Owner = 0
        [void][Win32.R]::GetWindowThreadProcessId($Window, [ref]$Owner)
        if ($Ids -contains $Owner -and [Win32.R]::IsWindowVisible($Window) -and [Win32.R]::GetWindowTextLength($Window) -gt 0) { return $Window }
    }
}

$LogLines = 0
function Read-Log {
    if (-not $Log -or -not (Test-Path $Log)) { return @() }
    $Stream = [IO.File]::Open($Log, 'Open', 'Read', 'ReadWrite')
    $Reader = New-Object IO.StreamReader($Stream)
    $All = $Reader.ReadToEnd() -split "`n"
    $Reader.Close()
    return $All
}

if ($Log) {
    $Deadline = (Get-Date).AddSeconds(300)
    while (-not ((Read-Log) -match 'Load map complete /Game/Maps/Bridge')) {
        if ($Game.HasExited) { Say 'game exited before map'; exit 1 }
        if ((Get-Date) -gt $Deadline) { Say 'map timeout'; exit 1 }
        Start-Sleep -Milliseconds 500
    }
} else {
    Start-Sleep -Seconds 20
}
$Window = [IntPtr]::Zero
while ($Window -eq [IntPtr]::Zero) { Start-Sleep -Milliseconds 300; $Window = Find-Window }
if (-not $Passive) { [void][Win32.R]::SetWindowPos($Window, [IntPtr](-1), 0, 0, 0, 0, 0x13) }
$Area = New-Object Win32.R+RECT
[void][Win32.R]::GetClientRect($Window, [ref]$Area)
$Scale = $Area.Right / 1280.0
Say "ready $($Area.Right)x$($Area.Bottom)"


function To-Screen([double]$X, [double]$Y) {
    $P = New-Object Win32.R+POINT
    $P.X = [int]($X * $Scale); $P.Y = [int]($Y * $Scale)
    [void][Win32.R]::ClientToScreen($Window, [ref]$P)
    return $P
}
function Stop-Run([string]$Why) {
    # Release buttons we may hold and close the game: the computer belongs to whoever is at it.
    [Win32.R]::mouse_event(4, 0, 0, 0, [IntPtr]::Zero)
    [Win32.R]::mouse_event(16, 0, 0, 0, [IntPtr]::Zero)
    Say "STOP $Why"
    [void][Win32.R]::PostMessage($Window, 0x10, [IntPtr]::Zero, [IntPtr]::Zero)
    if (-not $Game.WaitForExit(60000)) { Stop-Process -Id $Game.Id -Force }
    Say 'exited'
    exit 2
}
function Guard {
    if (-not $Passive -and (Test-Foreign)) { Stop-Run 'foreign input: someone is at the computer' }
}
function Move-To([double]$X, [double]$Y) {
    Guard
    $P = To-Screen $X $Y
    if ([Win32.R]::GetAncestor([Win32.R]::WindowFromPoint($P), 2) -ne $Window) { Stop-Run 'game window is covered' }
    [void][Win32.R]::SetCursorPos($P.X, $P.Y)
    Mark-Input
}
function Mouse([int]$Flags) { Guard; [Win32.R]::mouse_event($Flags, 0, 0, 0, [IntPtr]::Zero); Mark-Input; if ($Flags -eq 4) { Start-Sleep -Milliseconds 150; $script:Clicked = $true } }
function Pause-For([double]$Seconds) {
    $Until = (Get-Date).AddSeconds($Seconds)
    while ((Get-Date) -lt $Until) { Guard; Start-Sleep -Milliseconds 100 }
}
function Glide([double[]]$Points, [double]$Seconds) {
    $Segments = ($Points.Count / 2) - 1
    if ($Segments -lt 1) { Move-To $Points[0] $Points[1]; return }
    $Steps = [Math]::Max(1, [int]($Seconds * 60 / $Segments))
    $Pause = [int]($Seconds * 1000 / ($Segments * $Steps))
    for ($S = 0; $S -lt $Segments; $S++) {
        $X0 = $Points[2 * $S]; $Y0 = $Points[2 * $S + 1]; $X1 = $Points[2 * $S + 2]; $Y1 = $Points[2 * $S + 3]
        for ($I = 1; $I -le $Steps; $I++) {
            Move-To ($X0 + ($X1 - $X0) * $I / $Steps) ($Y0 + ($Y1 - $Y0) * $I / $Steps)
            Start-Sleep -Milliseconds $Pause
        }
    }
}
$KeyCodes = @{ Escape = @(0x1B, 0x01); S = @(0x53, 0x1F); Down = @(0x28, 0x50); A = @(0x41, 0x1E); D = @(0x44, 0x20); W = @(0x57, 0x11); Space = @(0x20, 0x39); F9 = @(0x78, 0x43) }
function Send-Key([string]$Name, [bool]$Down) {
    $Code = $KeyCodes[$Name]
    $Param = [IntPtr](($Code[1] -shl 16) -bor 1)
    if (-not $Down) { $Param = [IntPtr](($Code[1] -shl 16) -bor 1 -bor 0xC0000000) }
    [void][Win32.R]::PostMessage($Window, $(if ($Down) { 0x100 } else { 0x101 }), [IntPtr]$Code[0], $Param)
}
function Shot([string]$Name) {
    # Only the game: if anything else is in front, nothing is captured.
    if ([Win32.R]::GetForegroundWindow() -ne $Window) { Say "  shot skipped: the game is not in front"; return }
    $Corner = New-Object Win32.R+POINT
    [void][Win32.R]::ClientToScreen($Window, [ref]$Corner)
    $Bitmap = New-Object System.Drawing.Bitmap($Area.Right, $Area.Bottom)
    $Graphics = [System.Drawing.Graphics]::FromImage($Bitmap)
    $Graphics.CopyFromScreen($Corner.X, $Corner.Y, 0, 0, $Bitmap.Size)
    $Info = New-Object Win32.R+CURSORINFO
    $Info.Size = [Runtime.InteropServices.Marshal]::SizeOf($Info)
    [void][Win32.R]::GetCursorInfo([ref]$Info)
    $Dc = $Graphics.GetHdc()
    [void][Win32.R]::DrawIconEx($Dc, $Info.Position.X - $Corner.X, $Info.Position.Y - $Corner.Y, $Info.Cursor, 0, 0, 0, [IntPtr]::Zero, 3)
    $Graphics.ReleaseHdc($Dc)
    $Bitmap.Save((Join-Path $Shots "$Name.png"), [System.Drawing.Imaging.ImageFormat]::Png)
    $Graphics.Dispose(); $Bitmap.Dispose()
}

Mark-Input
$Done = 0
$Mark = 0
try {
while (-not $Game.HasExited) {
    Guard
    try { $Lines = @(Get-Content $Commands -Encoding ASCII -ErrorAction Stop | Where-Object { $_.Trim() }) } catch { Start-Sleep -Milliseconds 50; continue }
    if ($Lines.Count -le $Done) { Start-Sleep -Milliseconds 100; continue }
    $Line = $Lines[$Done].Trim()
    $Done++
    $Parts = $Line -split '\s+'
    $A = @($Parts | Select-Object -Skip 1)
    if ($Passive -and @('move', 'glide', 'click', 'drag', 'down', 'up', 'rdown', 'rup', 'shot') -contains $Parts[0]) { Say "  refused in passive mode: $Line"; continue }
    try {
        switch ($Parts[0]) {
            'move'    { Move-To $A[0] $A[1] }
            'glide'   { Glide ([double[]]$A[0..($A.Count - 2)]) ([double]$A[-1]) }
            'click'   { Move-To $A[0] $A[1]; Start-Sleep -Milliseconds 120; Mouse 2; Start-Sleep -Milliseconds 90; Mouse 4 }
            'drag'    { Move-To $A[0] $A[1]; Start-Sleep -Milliseconds 120; Mouse 2; Glide ([double[]]$A[0..($A.Count - 2)]) ([double]$A[-1]); Start-Sleep -Milliseconds 120; Mouse 4 }
            'down'    { Mouse 2 }
            'up'      { Mouse 4 }
            'rdown'   { Mouse 8 }
            'rup'     { Mouse 16 }
            'key'     { Send-Key $A[0] $true; Start-Sleep -Milliseconds 80; Send-Key $A[0] $false }
            'keydown' { Send-Key $A[0] $true }
            'keyup'   { Send-Key $A[0] $false }
            'wait'    { Pause-For ([double]$A[0]) }
            'until'   {
                $Timeout = if ($A.Count -gt 1) { [double]$A[1] } else { 120 }
                $Deadline = (Get-Date).AddSeconds($Timeout)
                $Hit = $false
                while (-not $Hit -and (Get-Date) -lt $Deadline -and -not $Game.HasExited) {
                    Guard
                    $All = Read-Log
                    for ($I = $Mark; $I -lt $All.Count; $I++) { if ($All[$I] -match $A[0]) { $Hit = $true; $Mark = $I + 1; Say "  log: $($All[$I].Trim())"; break } }
                    if (-not $Hit) { Start-Sleep -Milliseconds 200 }
                }
                if (-not $Hit) { Say "  TIMEOUT $($A[0])" }
            }
            'shot'    { Shot $A[0] }
            'f9'      { Send-Key F9 $true; Send-Key F9 $false }
            'quit'    { [void][Win32.R]::PostMessage($Window, 0x10, [IntPtr]::Zero, [IntPtr]::Zero); break }
            default   { Say "  unknown $Line" }
        }
        Say "done $Line"
    } catch {
        Say "FAIL $Line : $_"
    }
}
} finally {
    # Whatever stopped the loop, the game does not outlive its runner: the engine lock is released right after.
    if (-not $Game.HasExited) { [void][Win32.R]::PostMessage($Window, 0x10, [IntPtr]::Zero, [IntPtr]::Zero) }
    if (-not $Game.WaitForExit(60000)) { Stop-Process -Id $Game.Id -Force }
    Say 'exited'
}
