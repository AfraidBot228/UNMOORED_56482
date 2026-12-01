# Which Windows output device carries the game's sound (settings row "Output device", task 41). Every half second, for
# every active render endpoint, the peak of the audio sessions that belong to the game process (Core Audio meters, the
# same as in the Windows volume mixer). Run it next to the game. One line per sample: UTC time (as in the engine log),
# then "<pid>@<end of endpoint id>=<peak>" for every session of the game; the endpoint id is the one the log prints in
# "Sound: output device <Id>" lines. When the game moves to another device, the peak moves to another endpoint.
# An unfocused game mutes itself: start it with -ini:Engine:[Audio]:UnfocusedVolumeMultiplier=1.0 (Development) or keep
# its window in front (Shipping has no log: -ProcessName Unmoored-Win64-Shipping).
param([int]$Seconds = 60, [string]$ProcessName = 'UnrealEditor', [string]$Out = '')
$ErrorActionPreference = 'Stop'
Add-Type -TypeDefinition @'
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
public static class DevicePeaks
{
    [ComImport, Guid("BCDE0395-E52F-467C-8E3D-C4579291692E")] class MMDeviceEnumerator {}
    [Guid("A95664D2-9614-4F35-A746-DE8DB63617E6"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface IMMDeviceEnumerator { int EnumAudioEndpoints(int flow, int mask, out IMMDeviceCollection devices); }
    [Guid("0BD7A1BE-7A1A-44DB-8397-CC5392387B5E"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface IMMDeviceCollection { int GetCount(out uint count); int Item(uint index, out IMMDevice device); }
    [Guid("D666063F-1587-4E43-81F1-B948E807363F"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface IMMDevice
    {
        int Activate(ref Guid iid, int context, IntPtr parameters, [MarshalAs(UnmanagedType.IUnknown)] out object result);
        int OpenPropertyStore(int access, out IntPtr store);
        int GetId([MarshalAs(UnmanagedType.LPWStr)] out string id);
    }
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

    // Endpoint id -> peak of the loudest session of the processes (only endpoints where they have a session).
    public static Dictionary<string, float> Peaks(uint[] processIds)
    {
        var result = new Dictionary<string, float>();
        var enumerator = (IMMDeviceEnumerator)new MMDeviceEnumerator();
        IMMDeviceCollection devices;
        enumerator.EnumAudioEndpoints(0, 1, out devices);
        uint count;
        devices.GetCount(out count);
        for (uint d = 0; d < count; d++)
        {
            IMMDevice device;
            devices.Item(d, out device);
            string id;
            device.GetId(out id);
            Guid iid = typeof(IAudioSessionManager2).GUID;
            object manager;
            if (device.Activate(ref iid, 23, IntPtr.Zero, out manager) != 0) continue;
            IAudioSessionEnumerator sessions;
            ((IAudioSessionManager2)manager).GetSessionEnumerator(out sessions);
            int n;
            sessions.GetCount(out n);
            for (int i = 0; i < n; i++)
            {
                object session;
                sessions.GetSession(i, out session);
                uint pid;
                ((IAudioSessionControl2)session).GetProcessId(out pid);
                if (Array.IndexOf(processIds, pid) < 0) continue;
                float peak;
                ((IAudioMeterInformation)session).GetPeakValue(out peak);
                string key = pid + "@" + id.Substring(Math.Max(0, id.Length - 13));
                float best;
                result[key] = result.TryGetValue(key, out best) ? Math.Max(best, peak) : peak;
            }
        }
        return result;
    }
}
'@
$Start = Get-Date
$Lines = @()
while (((Get-Date) - $Start).TotalSeconds -lt $Seconds) {
    $Ids = [uint32[]]@(Get-Process -Name $ProcessName -ErrorAction SilentlyContinue | ForEach-Object { $_.Id })
    if ($Ids.Count -gt 0) {
        $Peaks = [DevicePeaks]::Peaks($Ids)
        $Parts = $Peaks.GetEnumerator() | Sort-Object Key | ForEach-Object { "{0}={1:N3}" -f $_.Key, $_.Value }
        $Line = '{0} {1}' -f (Get-Date).ToUniversalTime().ToString('HH:mm:ss.f'), ($Parts -join ' ')
        $Lines += $Line
        Write-Output $Line
    }
    Start-Sleep -Milliseconds 500
}
if ($Out) { $Lines | Set-Content -Path $Out -Encoding UTF8 }
