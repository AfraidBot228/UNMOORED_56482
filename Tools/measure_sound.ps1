# Measures the game's sound in one state. Runs the game through capture_screenshot.ps1 with the debug key
# -RecordSound=<seconds> (the game writes everything it plays to Saved\BouncedWavFiles\Sound.wav), then ffmpeg
# measures the last seconds of the recording: peak (dBFS), RMS (dBFS) and loudness (LUFS, EBU R128 integrated:
# it weighs highs the way the ear does, so a hiss reads louder than a hum of the same RMS).
#
#   powershell -ExecutionPolicy Bypass -File Tools\measure_sound.ps1 -Name radio_noise -ExtraArgs "-SkipMenu"
#
# The recording is kept as Saved\SoundCaptures\<Name>.wav, the frame as Saved\Frames\sound_<Name>.png.
# -Drag "x,y,x,y" clicks inside the recording (points of a 1280x720 window, as in capture_screenshot.ps1).
# Development builds only: Shipping has no debug keys.
param(
    [Parameter(Mandatory)] [string]$Name,
    [string]$ExtraArgs = '',
    [int]$Seconds = 10,         # recording length, real seconds from the start of play
    [double]$LastSeconds = 4,   # how many last seconds of the recording are measured
    [string]$Drag,
    [string]$PackagedExe
)
$ErrorActionPreference = 'Stop'
$Root = Split-Path $PSScriptRoot -Parent
$SavedDir = if ($PackagedExe) { Join-Path (Split-Path (Resolve-Path $PackagedExe).Path -Parent) 'Unmoored\Saved' } else { Join-Path $Root 'Saved' }
$Wav = Join-Path $SavedDir 'BouncedWavFiles\Sound.wav'
if (Test-Path $Wav) { Remove-Item $Wav }

# Unfocused, the engine mutes itself: the measure must not depend on which window is in front.
# -unattended: if the game crashes, no crash window pops up over the user's screen. Unattended, the engine also turns
# off high-DPI awareness, Windows rescales the window and -Drag clicks miss; bAllowHighDpiWhenUnattended keeps it on.
# AsyncShaders: the frame does not matter here, and forced synchronous shader compiling now and then crashes the engine.
$Capture = @{ SaveAs = "sound_$Name"; AsyncShaders = $true; ExtraArgs = "$ExtraArgs -RecordSound=$Seconds -ini:Engine:[Audio]:UnfocusedVolumeMultiplier=1.0 -unattended -ini:Engine:[/Script/Engine.UserInterfaceSettings]:bAllowHighDpiWhenUnattended=True" }
if ($PackagedExe) { $Capture.PackagedExe = $PackagedExe }
if ($Drag) {
    # The click lands about 2.5 s before the recording ends; the frame is shot after it ends.
    $Capture.WarmupSeconds = $Seconds - 3
    $Capture.Drag = $Drag
    $Capture.AfterDragSeconds = 5
} else {
    # The script's own click on the window centre comes after the recording ends.
    $Capture.WarmupSeconds = $Seconds + 2
}
& (Join-Path $PSScriptRoot 'capture_screenshot.ps1') @Capture | Out-Host

if (-not (Test-Path $Wav)) { throw "No recording at $Wav" }
$KeptDir = Join-Path $SavedDir 'SoundCaptures'
[void](New-Item -ItemType Directory -Force $KeptDir)
$Kept = Join-Path $KeptDir "$Name.wav"
Copy-Item $Wav $Kept -Force

# The engine mixes into as many channels as the device has (7.1 on the machine this was written on);
# our sound is two-dimensional and plays in the front pair, so the front pair is measured.
# astats prints an "Overall" block (peak and RMS), ebur128 a summary with the integrated loudness "I:".
# ffmpeg reports to stderr: with 'Stop' PowerShell would take its first line for an error.
$ErrorActionPreference = 'Continue'
$Report = & ffmpeg -hide_banner -nostats -sseof (-$LastSeconds) -i $Kept -af 'pan=stereo|c0=c0|c1=c1,astats=measure_perchannel=none,ebur128' -f null - 2>&1 | Out-String
$Peak = [regex]::Matches($Report, 'Peak level dB: (\S+)') | Select-Object -Last 1
$Rms = [regex]::Matches($Report, 'RMS level dB: (\S+)') | Select-Object -Last 1
$Lufs = [regex]::Matches($Report, '\s+I:\s+(\S+) LUFS') | Select-Object -Last 1
Write-Output ("Sound {0}: peak {1} dBFS, RMS {2} dBFS, loudness {3} LUFS (last {4} s of {5})" -f $Name, $Peak.Groups[1].Value, $Rms.Groups[1].Value, $Lufs.Groups[1].Value, $LastSeconds, $Kept)

# The sound is stereo and directional (headphones): the ear facing the source is louder. RMS of each ear.
$Ears = [regex]::Matches((& ffmpeg -hide_banner -nostats -sseof (-$LastSeconds) -i $Kept -af 'pan=stereo|c0=c0|c1=c1,astats=measure_overall=none:measure_perchannel=RMS_level' -f null - 2>&1 | Out-String), 'RMS level dB: (\S+)')
Write-Output ("Ears {0}: left RMS {1} dBFS, right RMS {2} dBFS" -f $Name, $Ears[0].Groups[1].Value, $Ears[1].Groups[1].Value)
