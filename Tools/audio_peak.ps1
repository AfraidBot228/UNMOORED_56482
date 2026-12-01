# Starts a packaged exe in a window, waits, then reads the loudness of the game's own audio session from Windows
# (Core Audio, the same meter as in the Windows volume mixer) and closes the game.
# For Shipping builds: they have no log, so this is how we see that the sound started and is playing.
# Prints "Audio session: yes/no" and the peak level (0..1). The game window must stay in front: unfocused, the engine mutes itself.
param([string]$Exe, [int]$WaitSeconds = 20, [int]$SampleSeconds = 5)
$ErrorActionPreference = 'Stop'
Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class GameAudio
{
    [ComImport, Guid("BCDE0395-E52F-467C-8E3D-C4579291692E")] class MMDeviceEnumerator {}
    [Guid("A95664D2-9614-4F35-A746-DE8DB63617E6"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface IMMDeviceEnumerator { int EnumAudioEndpoints(int flow, int mask, out IntPtr devices); int GetDefaultAudioEndpoint(int flow, int role, out IMMDevice device); }
    [Guid("D666063F-1587-4E43-81F1-B948E807363F"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface IMMDevice { int Activate(ref Guid iid, int context, IntPtr parameters, [MarshalAs(UnmanagedType.IUnknown)] out object result); }
    [Guid("77AA99A0-1BD6-484F-8BC7-2C654C9A9B6F"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface IAudioSessionManager2 { int GetAudioSessionControl(IntPtr a, int b, out IntPtr c); int GetSimpleAudioVolume(IntPtr a, int b, out IntPtr c); int GetSessionEnumerator(out IAudioSessionEnumerator sessions); }
    [Guid("E2F5BB11-0570-40CA-ACDD-3AA01277DEE8"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface IAudioSessionEnumerator { int GetCount(out int count); int GetSession(int index, [MarshalAs(UnmanagedType.IUnknown)] out object session); }
    [Guid("bfb7ff88-7239-4fc9-8fa2-07c950be9c6d"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface IAudioSessionControl2
    {
        int GetState(out int state); int GetDisplayName(out IntPtr name); int SetDisplayName(IntPtr a, IntPtr b);
        int GetIconPath(out IntPtr path); int SetIconPath(IntPtr a, IntPtr b); int GetGroupingParam(out Guid param); int SetGroupingParam(IntPtr a, IntPtr b);
        int RegisterAudioSessionNotification(IntPtr a); int UnregisterAudioSessionNotification(IntPtr a);
        int GetSessionIdentifier(out IntPtr id); int GetSessionInstanceIdentifier(out IntPtr id); int GetProcessId(out uint pid);
    }
    [Guid("C02216F6-8C67-4B5B-9D00-D008E73E0064"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface IAudioMeterInformation { int GetPeakValue(out float peak); }

    // Peak of the loudest session that belongs to one of the processes; -1 if they have no audio session.
    public static float Peak(uint[] processIds)
    {
        var devices = (IMMDeviceEnumerator)new MMDeviceEnumerator();
        IMMDevice speakers;
        devices.GetDefaultAudioEndpoint(0, 1, out speakers);
        Guid iid = typeof(IAudioSessionManager2).GUID;
        object manager;
        speakers.Activate(ref iid, 23, IntPtr.Zero, out manager);
        IAudioSessionEnumerator sessions;
        ((IAudioSessionManager2)manager).GetSessionEnumerator(out sessions);
        int count;
        sessions.GetCount(out count);
        float best = -1;
        for (int i = 0; i < count; i++)
        {
            object session;
            sessions.GetSession(i, out session);
            uint pid;
            ((IAudioSessionControl2)session).GetProcessId(out pid);
            if (Array.IndexOf(processIds, pid) < 0) continue;
            float peak;
            ((IAudioMeterInformation)session).GetPeakValue(out peak);
            best = Math.Max(best, peak);
        }
        return best;
    }
}
'@
$Game = Start-Process -FilePath $Exe -ArgumentList '-windowed', '-ResX=1280', '-ResY=720' -PassThru
Start-Sleep -Seconds $WaitSeconds
# Unmoored.exe only starts the real game exe and waits for it: the sound belongs to the child process.
$Ids = [uint32[]](@($Game.Id) + @(Get-CimInstance Win32_Process -Filter "ParentProcessId=$($Game.Id)" | ForEach-Object { $_.ProcessId }))
$Max = -1.0
for ($Step = 0; $Step -lt $SampleSeconds * 10; $Step++) {
    $Max = [Math]::Max($Max, [GameAudio]::Peak($Ids))
    Start-Sleep -Milliseconds 100
}
Get-Process -Id $Ids -ErrorAction SilentlyContinue | Stop-Process -Force
if ($Max -lt 0) { Write-Output 'Audio session: no' } else { Write-Output ('Audio session: yes, peak {0:N4}' -f $Max) }
