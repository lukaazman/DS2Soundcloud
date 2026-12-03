$ErrorActionPreference = 'Stop'
$env:DOTNET_CLI_TELEMETRY_OPTOUT = '1'
$env:DOTNET_SKIP_FIRST_TIME_EXPERIENCE = '1'
$root = Split-Path $PSScriptRoot -Parent
dotnet build "$root\helper\Ds2ScHelper.csproj" -c Release -o "$root\out\helper" --no-restore
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
# Windows PowerShell (.NET Framework) loads the net48 helper DLL
Add-Type -Path "$root\out\helper\DS2SoundCloud.dll"
if ([SelfCheck]::Run() -ne 0) { exit 1 }
Write-Output 'HELPER CHECK OK'
