$ErrorActionPreference = 'Stop'
$env:DOTNET_CLI_TELEMETRY_OPTOUT = '1'
$env:DOTNET_SKIP_FIRST_TIME_EXPERIENCE = '1'
$root = Split-Path $PSScriptRoot -Parent
dotnet build "$root\helper\Ds2ScHelper.csproj" -c Release -o "$root\out\helper" --no-restore
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
$p = Start-Process "$root\out\helper\DS2SoundCloud.exe" -ArgumentList '--selfcheck' -Wait -PassThru -NoNewWindow
if ($p.ExitCode -ne 0) { exit $p.ExitCode }
Write-Output 'HELPER CHECK OK'
