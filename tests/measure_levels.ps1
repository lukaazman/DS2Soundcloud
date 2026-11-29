# Compares OG vs SoundCloud loudness in game: E = next track (OG), Q = back (SoundCloud).
# Prints the Walkman slider value (from helper.log) and per-process levels from AudioMeter.
param([int]$Seconds = 8, [string[]]$SliderKeys = @())
$root = Split-Path $PSScriptRoot -Parent
$g = 'D:\SteamLibrary\steamapps\common\DEATH STRANDING 2 - ON THE BEACH'
$keys = "$root\tests\game_keys.ps1"; $meter = "$root\out\audiometer\AudioMeter.exe"
function Measure-Now($label) {
  $o = "$env:TEMP\ds2meter.txt"
  $p = Start-Process $meter -ArgumentList $Seconds -NoNewWindow -PassThru -RedirectStandardOutput $o; $p.WaitForExit()
  "[$label]"; Get-Content $o
}
if ($SliderKeys.Count) { & $keys -Keys $SliderKeys -GapMs 120 -HoldMs 60 | Out-Null }
Start-Sleep 1
$vol = (Select-String -Path "$g\Ds2ScHelper\helper.log" -Pattern 'cmd":"volume","value":(\d+)' | Select-Object -Last 1).Matches[0].Groups[1].Value
"slider=$vol"
& $keys -Keys E -GapMs 2500 | Out-Null; Measure-Now 'after E (OG)'
& $keys -Keys Q -GapMs 2500 | Out-Null; Measure-Now 'after Q (SoundCloud)'
