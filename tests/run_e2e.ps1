# Builds the helper and the e2e test, runs it against real SoundCloud links. Exit code = test result.
param([string[]]$Urls = @('https://soundcloud.com/jen-toreno/sets/ncs-slowed', 'https://soundcloud.com/flume'))
$env:DOTNET_CLI_TELEMETRY_OPTOUT = '1'
$env:DOTNET_SKIP_FIRST_TIME_EXPERIENCE = '1'
$root = Split-Path $PSScriptRoot -Parent
$fake = "$root\out\e2e"
Remove-Item "$root\out\helper", "$fake\Ds2ScHelper" -Recurse -Force -ErrorAction SilentlyContinue
Remove-Item "$fake\sd_music\.cache\scart" -Recurse -Force -ErrorAction SilentlyContinue
Push-Location "$root\helper"
dotnet build -c Release -o "$root\out\helper" --no-restore
$buildExit = $LASTEXITCODE
Pop-Location
if ($buildExit -ne 0) { 'HELPER BUILD FAILED'; exit $buildExit }
New-Item -ItemType Directory "$fake\Ds2ScHelper" -Force | Out-Null
Copy-Item "$root\out\helper\*" "$fake\Ds2ScHelper\" -Recurse -Force
cmd /c "$root\tests\build_e2e.bat" 2>&1 | Select-String 'error' | Select-Object -First 5
if ($LASTEXITCODE -ne 0) { 'E2E BUILD FAILED'; exit 1 }
Remove-Item "$fake\Ds2ScHelper\helper.log" -ErrorAction SilentlyContinue
$p = Start-Process "$root\obj\sc_e2e_test.exe" -ArgumentList (@($fake) + $Urls) -PassThru -NoNewWindow -RedirectStandardOutput "$root\out\e2e.txt"
$null = $p.Handle # makes ExitCode available later
if (-not $p.WaitForExit(180000)) { $p.Kill(); 'TIMEOUT' }
Get-Content "$root\out\e2e.txt" | Where-Object { $_ -match 'reported|added|groups|artwork:|FAIL|first:|play p=|connected=|e2e done|pos after|ev":"error' } | ForEach-Object { if ($_.Length -gt 200) { $_.Substring(0, 200) } else { $_ } }
if ($p.ExitCode -eq 0 -and -not (Select-String -Path "$fake\Ds2ScHelper\helper.log" -Pattern 'gain .* -> [1-9][0-9]* session\(s\)' -Quiet)) { 'FAIL: no player audio session'; exit 1 }
Get-Process DS2SoundCloud -ErrorAction SilentlyContinue | Where-Object { $_.Path -like "$fake*" } | Stop-Process -Force
"exit=$($p.ExitCode)"
exit $p.ExitCode
