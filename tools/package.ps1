# Builds the mod and helper, assembles the release folder and zip.
# Output: out\release\DS2-SoundCloud-Walkman-<version>.zip
param([string]$Version = '1.0.0')
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$stage = "$root\out\release\stage"
$zip = "$root\out\release\DS2-SoundCloud-Walkman-$Version.zip"

cmd /c "$root\build_local.bat" | Select-String 'SUCCESS|FAILED'
if ($LASTEXITCODE -ne 0) { throw 'mod build failed' }
Remove-Item "$root\out\helper" -Recurse -Force -ErrorAction SilentlyContinue
dotnet build "$root\helper\Ds2ScHelper.csproj" -c Release -o "$root\out\helper" | Select-String 'Error\(s\)'
if ($LASTEXITCODE -ne 0) { throw 'helper build failed' }

Remove-Item "$root\out\release" -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory "$stage\Ds2ScHelper" -Force | Out-Null
Copy-Item "$root\out\ds2_musicplayer.asi" $stage
Copy-Item "$root\out\*.dll" $stage                               # ffmpeg runtime
Copy-Item "$root\_ual\x64\dinput8.dll" "$stage\version.dll"      # Ultimate ASI Loader, loads the .asi
Copy-Item "$root\_ual\LICENSE-UltimateASILoader.txt" $stage
Copy-Item "$root\vendor\ffmpeg\LICENSE.txt" "$stage\LICENSE-FFmpeg.txt"
Copy-Item "$root\LICENSE" "$stage\LICENSE.txt"
Copy-Item "$root\README.txt", "$root\CHANGELOG.md" $stage
foreach ($f in 'DS2SoundCloud.exe', 'DS2SoundCloud.exe.config', 'Microsoft.Web.WebView2.Core.dll',
               'Microsoft.Web.WebView2.WinForms.dll', 'WebView2Loader.dll') {
  Copy-Item "$root\out\helper\$f" "$stage\Ds2ScHelper\"
}
Compress-Archive -Path "$stage\*" -DestinationPath $zip -Force
Get-ChildItem $stage -Recurse -File | ForEach-Object { $_.FullName.Substring($stage.Length + 1) }
"zip: $zip ({0:N1} MB)" -f ((Get-Item $zip).Length / 1MB)
