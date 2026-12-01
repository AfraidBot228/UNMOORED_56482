# Проверка запуском: открывает игру в окне, проверяет правило «только мышь» (после клика курсор виден
# и не заперт в окне), снимает кадр средствами движка и закрывает игру.
#
# Игра из исходников:   powershell -ExecutionPolicy Bypass -File Tools\capture_screenshot.ps1
# Упакованный билд:     powershell -ExecutionPolicy Bypass -File Tools\capture_screenshot.ps1 -PackagedExe <путь к Unmoored.exe>
#
# Скрипт на несколько секунд выводит окно игры вперёд и один раз щёлкает по его центру.
# Кадр снимает клавиша F9: в сборках Development движок сам привязывает к ней команду «shot».
# В Shipping этой привязки нет, поэтому скрипт годится только для Development.
param(
    [string]$PackagedExe,
    [string]$Engine = 'C:\Program Files\Epic Games\UE_5.8',
    [int]$WarmupSeconds = 5,
    # Дополнительные ключи запуска игры одной строкой, например "-HoldSignal=24 -Station=Radio" (см. Source/Unmoored/Debug/DebugKeys.h).
    [string]$ExtraArgs,
    # Имя кадра: снимок копируется в Saved\Frames\<имя>.png и не стирается следующим запуском.
    [string]$SaveAs,
    # Протяжка мышью перед снимком: строка "x1,y1,x2,y2" в точках окна 1280x720. Проверяет, что прибор ловит нажатие.
    # Одинаковые точки начала и конца — обычный щелчок, например по кнопке экрана итога. Точек может быть больше
    # (ломаная: курсор проходит их по очереди), протяжек — несколько через «;»: "x1,y1,x1,y1;x2,y2,x3,y3,x4,y4".
    [string]$Drag,
    # Сколько ждать после протяжки до снимка: за это время видно, к чему привёл щелчок.
    [int]$AfterDragSeconds = 0,
    # Размер окна игры, например для замера частоты кадров при 1920x1080. Точки -Drag рассчитаны на 1280x720.
    [int]$ResX = 1280,
    [int]$ResY = 720,
    # Не заставлять движок собирать шейдеры до показа сцены: для замера звука кадр не важен, а синхронная сборка
    # шейдеров изредка роняет движок (Assertion NumPendingJobs, см. CLAUDE.md).
    [switch]$AsyncShaders,
    # Навести курсор на точку окна "x,y" (1280x720) без щелчка перед снимком: подсветка прибора под курсором.
    # Рядом с кадром кладётся снимок окна с экрана с самим курсором (<имя>_cursor.png), скрипт пишет форму курсора.
    [string]$Hover,
    # Клавиша перед снимком, после протяжки и наведения: Escape (меню поверх кабины), S или Down (шаг назад из приближения).
    [string]$Key,
    # Сколько ещё ждать после клавиши до снимка: например, стоит ли время под меню по Esc.
    [int]$AfterKeySeconds = 0
)
$ErrorActionPreference = 'Stop'
$Root = Split-Path $PSScriptRoot -Parent

if ($PackagedExe) {
    $Exe = (Resolve-Path $PackagedExe).Path
    $GameArgs = @()
    $SavedDir = Join-Path (Split-Path $Exe -Parent) 'Unmoored\Saved'
} else {
    $Exe = Join-Path $Engine 'Engine\Binaries\Win64\UnrealEditor.exe'
    $GameArgs = @("`"$Root\Unmoored.uproject`"", '/Game/Maps/Bridge', '-game')
    $SavedDir = Join-Path $Root 'Saved'
}
$GameArgs += '-windowed', "-ResX=$ResX", "-ResY=$ResY", '-log'
# Этот ключ заставляет движок дособрать шейдеры до показа сцены, чтобы на снимке не было временного материала.
if (-not $AsyncShaders) { $GameArgs += '-ini:Engine:[DevOptions.Shaders]:bAllowAsynchronousShaderCompiling=False' }
if ($ExtraArgs) { $GameArgs += $ExtraArgs }

$ShotDir = Join-Path $SavedDir 'Screenshots'
if (Test-Path $ShotDir) { Get-ChildItem $ShotDir -Recurse -Filter '*.png' | Remove-Item }
$Log = Join-Path $SavedDir 'Logs\Unmoored.log'
if (Test-Path $Log) { Remove-Item $Log }

Add-Type -Namespace Win32 -Name User32 -MemberDefinition @'
[StructLayout(LayoutKind.Sequential)] public struct POINT { public int X, Y; }
[StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left, Top, Right, Bottom; }
[StructLayout(LayoutKind.Sequential)] public struct CURSORINFO { public int Size, Flags; public IntPtr Cursor; public POINT Position; }
[DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern IntPtr FindWindowEx(IntPtr parent, IntPtr after, string windowClass, string title);
[DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr window, out uint processId);
[DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr window);
[DllImport("user32.dll")] public static extern int GetWindowTextLength(IntPtr window);
[DllImport("user32.dll")] public static extern bool PostMessage(IntPtr window, uint message, IntPtr wParam, IntPtr lParam);
[DllImport("user32.dll")] public static extern bool GetCursorInfo(ref CURSORINFO info);
[DllImport("user32.dll")] public static extern bool GetClipCursor(out RECT rect);
[DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr window, out RECT rect);
[DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr window, ref POINT point);
[DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr window, IntPtr insertAfter, int x, int y, int width, int height, uint flags);
[DllImport("user32.dll")] public static extern IntPtr WindowFromPoint(POINT point);
[DllImport("user32.dll")] public static extern IntPtr GetAncestor(IntPtr window, uint flags);
[DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
[DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
[DllImport("user32.dll")] public static extern void mouse_event(int flags, int dx, int dy, int data, IntPtr extra);
[DllImport("user32.dll")] public static extern IntPtr LoadCursor(IntPtr instance, int name);
[DllImport("user32.dll")] public static extern bool DrawIconEx(IntPtr dc, int x, int y, IntPtr icon, int width, int height, int step, IntPtr brush, int flags);
'@

# Окно игры — видимое окно класса UnrealWindow с заголовком. У упакованного билда им владеет дочерний процесс.
function Find-GameWindow([int]$RootProcessId) {
    $Ids = @($RootProcessId) + @(Get-CimInstance Win32_Process -Filter "ParentProcessId=$RootProcessId" | ForEach-Object { $_.ProcessId })
    $Window = [IntPtr]::Zero
    while ($true) {
        $Window = [Win32.User32]::FindWindowEx([IntPtr]::Zero, $Window, 'UnrealWindow', [NullString]::Value)
        if ($Window -eq [IntPtr]::Zero) { return $Window }
        $OwnerId = 0
        [void][Win32.User32]::GetWindowThreadProcessId($Window, [ref]$OwnerId)
        if ($Ids -contains $OwnerId -and [Win32.User32]::IsWindowVisible($Window) -and [Win32.User32]::GetWindowTextLength($Window) -gt 0) { return $Window }
    }
}

$Game = Start-Process -FilePath $Exe -ArgumentList $GameArgs -PassThru
try {
    # Игра готова, когда движок записал в лог, что карта загружена; после этого даём картинке устояться.
    $Deadline = (Get-Date).AddSeconds(240)
    while (-not ((Test-Path $Log) -and (Select-String -Path $Log -Pattern 'Load map complete /Game/Maps/Bridge' -Quiet))) {
        if ($Game.HasExited) { throw 'Игра закрылась, не загрузив карту' }
        if ((Get-Date) -gt $Deadline) { throw 'Карта не загрузилась за 4 минуты' }
        Start-Sleep -Seconds 1
    }
    Start-Sleep -Seconds $WarmupSeconds
    $Window = Find-GameWindow $Game.Id
    if ($Window -eq [IntPtr]::Zero) { throw 'Окно игры не найдено' }

    # Поднимаем окно поверх остальных (без активации) и щёлкаем по его центру, как это сделал бы игрок.
    [void][Win32.User32]::SetWindowPos($Window, [IntPtr](-1), 0, 0, 0, 0, 0x13)
    $Area = New-Object Win32.User32+RECT
    [void][Win32.User32]::GetClientRect($Window, [ref]$Area)
    $Center = New-Object Win32.User32+POINT
    $Center.X = $Area.Right / 2
    $Center.Y = $Area.Bottom / 2
    [void][Win32.User32]::ClientToScreen($Window, [ref]$Center)
    if ([Win32.User32]::GetAncestor([Win32.User32]::WindowFromPoint($Center), 2) -ne $Window) {
        Write-Output 'Курсор: НЕ ПРОВЕРЕН — центр окна игры закрыт другим окном'
    } else {
        [void][Win32.User32]::SetCursorPos($Center.X, $Center.Y)
        [Win32.User32]::mouse_event(2, 0, 0, 0, [IntPtr]::Zero)   # левая кнопка нажата
        [Win32.User32]::mouse_event(4, 0, 0, 0, [IntPtr]::Zero)   # левая кнопка отпущена
        Start-Sleep -Milliseconds 500

        $Info = New-Object Win32.User32+CURSORINFO
        $Info.Size = [Runtime.InteropServices.Marshal]::SizeOf($Info)
        [void][Win32.User32]::GetCursorInfo([ref]$Info)
        $Clip = New-Object Win32.User32+RECT
        [void][Win32.User32]::GetClipCursor([ref]$Clip)

        $Active = [Win32.User32]::GetForegroundWindow() -eq $Window
        $Visible = ($Info.Flags -band 1) -eq 1
        # Запертый курсор ограничен областью окна; свободный — всем рабочим столом.
        $Locked = ($Clip.Right - $Clip.Left) -le $Area.Right -and ($Clip.Bottom - $Clip.Top) -le $Area.Bottom
        Write-Output "Курсор после клика по окну $($Area.Right)x$($Area.Bottom): окно активно = $Active, курсор виден = $Visible, заперт в окне = $Locked"
        if (-not $Active -or -not $Visible -or $Locked) { throw 'Курсор пропал или захвачен — нарушено правило «только мышь»' }
    }

    if ($Drag) {
        # Протяжки через «;», в каждой — точки окна «x,y,x,y,...»: зажимаем левую кнопку в первой точке, ведём курсор
        # от точки к точке за шесть шагов (по 0,1 с) и отпускаем. Ломаной можно обвести круг (ручка лебёдки).
        foreach ($Stroke in $Drag -split ';') {
            $Path = $Stroke -split ',' | ForEach-Object { [int]$_ }
            $Origin = New-Object Win32.User32+POINT
            [void][Win32.User32]::ClientToScreen($Window, [ref]$Origin)
            [void][Win32.User32]::SetCursorPos($Origin.X + $Path[0], $Origin.Y + $Path[1])
            Start-Sleep -Milliseconds 200
            [Win32.User32]::mouse_event(2, 0, 0, 0, [IntPtr]::Zero)
            for ($Next = 2; $Next + 1 -lt $Path.Count; $Next += 2) {
                foreach ($Step in 1..6) {
                    Start-Sleep -Milliseconds 100
                    [void][Win32.User32]::SetCursorPos($Origin.X + $Path[$Next - 2] + ($Path[$Next] - $Path[$Next - 2]) * $Step / 6,
                        $Origin.Y + $Path[$Next - 1] + ($Path[$Next + 1] - $Path[$Next - 1]) * $Step / 6)
                }
            }
            Start-Sleep -Milliseconds 200
            [Win32.User32]::mouse_event(4, 0, 0, 0, [IntPtr]::Zero)
            Start-Sleep -Milliseconds 300
        }
        Start-Sleep -Seconds $AfterDragSeconds
    }

    if ($Hover) {
        $Point = $Hover -split ',' | ForEach-Object { [int]$_ }
        $At = New-Object Win32.User32+POINT
        $At.X = $Point[0]; $At.Y = $Point[1]
        [void][Win32.User32]::ClientToScreen($Window, [ref]$At)
        [void][Win32.User32]::SetCursorPos($At.X, $At.Y)
        Start-Sleep -Milliseconds 1500
        $Info = New-Object Win32.User32+CURSORINFO
        $Info.Size = [Runtime.InteropServices.Marshal]::SizeOf($Info)
        [void][Win32.User32]::GetCursorInfo([ref]$Info)
        $Kind = if ($Info.Cursor -eq [Win32.User32]::LoadCursor([IntPtr]::Zero, 32649)) { 'рука' } elseif ($Info.Cursor -eq [Win32.User32]::LoadCursor([IntPtr]::Zero, 32512)) { 'стрелка' } else { 'другой' }
        Write-Output "Курсор над $Hover`: $Kind"
        if ($SaveAs) {
            # Снимок окна с экрана: в кадре F9 курсора нет, а здесь он дорисован поверх в своём месте.
            Add-Type -AssemblyName System.Drawing
            $Area = New-Object Win32.User32+RECT
            [void][Win32.User32]::GetClientRect($Window, [ref]$Area)
            $Corner = New-Object Win32.User32+POINT
            [void][Win32.User32]::ClientToScreen($Window, [ref]$Corner)
            $Bitmap = New-Object System.Drawing.Bitmap($Area.Right, $Area.Bottom)
            $Graphics = [System.Drawing.Graphics]::FromImage($Bitmap)
            $Graphics.CopyFromScreen($Corner.X, $Corner.Y, 0, 0, $Bitmap.Size)
            $Dc = $Graphics.GetHdc()
            [void][Win32.User32]::DrawIconEx($Dc, $At.X - $Corner.X, $At.Y - $Corner.Y, $Info.Cursor, 0, 0, 0, [IntPtr]::Zero, 3)
            $Graphics.ReleaseHdc($Dc)
            $FrameDir = Join-Path $SavedDir 'Frames'
            [void](New-Item -ItemType Directory -Force $FrameDir)
            $Bitmap.Save((Join-Path $FrameDir "$($SaveAs)_cursor.png"), [System.Drawing.Imaging.ImageFormat]::Png)
        }
    }

    if ($Key) {
        # Код клавиши и её скан-код — как у F9 ниже: нажатие и отпускание уходят прямо окну игры.
        $Codes = @{ Escape = @(0x1B, 0x01); S = @(0x53, 0x1F); Down = @(0x28, 0x50) }
        if (-not $Codes.ContainsKey($Key)) { throw "Клавиша $Key не поддерживается: Escape, S или Down" }
        $Param = [IntPtr](($Codes[$Key][1] -shl 16) -bor 1)
        [void][Win32.User32]::PostMessage($Window, 0x100, [IntPtr]$Codes[$Key][0], $Param)
        [void][Win32.User32]::PostMessage($Window, 0x101, [IntPtr]$Codes[$Key][0], $Param)
        Start-Sleep -Milliseconds 800
        Start-Sleep -Seconds $AfterKeySeconds
    }

    # F9: нажатие и отпускание клавиши отправляются прямо окну игры.
    [void][Win32.User32]::PostMessage($Window, 0x100, [IntPtr]0x78, [IntPtr]0x00430001)
    [void][Win32.User32]::PostMessage($Window, 0x101, [IntPtr]0x78, [IntPtr]0x00430001)
    $Shot = $null
    $Deadline = (Get-Date).AddSeconds(30)
    while (-not $Shot -and (Get-Date) -lt $Deadline) {
        Start-Sleep -Seconds 1
        if (Test-Path $ShotDir) { $Shot = Get-ChildItem $ShotDir -Recurse -Filter '*.png' | Select-Object -First 1 }
    }
    if (-not $Shot) { throw "Снимок не появился в $ShotDir" }
    if ($SaveAs) {
        $FrameDir = Join-Path $SavedDir 'Frames'
        [void](New-Item -ItemType Directory -Force $FrameDir)
        Start-Sleep -Seconds 1   # движок дописывает файл
        $Shot = Copy-Item $Shot.FullName (Join-Path $FrameDir "$SaveAs.png") -PassThru
    }
    Write-Output "Снимок: $($Shot.FullName)"

    # Закрываем окно штатно (WM_CLOSE), чтобы движок дописал лог.
    [void][Win32.User32]::PostMessage($Window, 0x10, [IntPtr]::Zero, [IntPtr]::Zero)
    if (-not $Game.WaitForExit(60000)) { Write-Output 'ВНИМАНИЕ: игра не закрылась сама за минуту' }
} finally {
    # Если игра ещё жива, снимаем только её: соседние процессы движка (кэш шейдеров, трассировка) не трогаем.
    if (-not $Game.HasExited) {
        $Leftover = @($Game.Id) + @(Get-CimInstance Win32_Process -Filter "ParentProcessId=$($Game.Id) AND Name LIKE 'Unmoored%'" | ForEach-Object { $_.ProcessId })
        Get-Process -Id $Leftover -ErrorAction SilentlyContinue | Stop-Process -Force
    }
}

$Problems = @(Select-String -Path $Log -Pattern 'Error:', 'LogUnmoored: Warning:')
Write-Output "Лог: $Log — строк с ошибками и нашими предупреждениями: $($Problems.Count)"
$Problems | ForEach-Object { Write-Output $_.Line }
