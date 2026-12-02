$ErrorActionPreference = 'Stop'
$env:DOTNET_CLI_TELEMETRY_OPTOUT = '1'
$env:DOTNET_SKIP_FIRST_TIME_EXPERIENCE = '1'
$root = Split-Path $PSScriptRoot -Parent
dotnet build "$root\tests\audio_session_test.csproj" -c Release -o "$root\out\audio-test" -p:NuGetAudit=false
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& "$root\out\audio-test\audio_session_test.exe"
exit $LASTEXITCODE
