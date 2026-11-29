# DS2 SoundCloud Walkman

Adds SoundCloud playlists, profiles and tracks to the Death Stranding 2 music player, next to the OG soundtrack. Audio streams through SoundCloud's official player. Nothing is downloaded.

Based on [plyrthn's SD Card mod](https://github.com/plyrthn/ds2_sd_card_music_player) (MIT), so audio files in `sd_music\` still work.

## Requirements

- Death Stranding 2, Steam PC version
- Windows 10 or 11, 64-bit
- Internet connection while you play
- [.NET Framework 4.8](https://dotnet.microsoft.com/download/dotnet-framework/net48) and the [WebView2 Runtime](https://go.microsoft.com/fwlink/p/?LinkId=2124703). Windows 11 and current Windows 10 already have both.

No other mods are needed. The zip already contains both mods this one depends on:

- [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader), as `version.dll`. If another mod already provides `version.dll`, keep that file.
- plyrthn's [SD Card mod](https://github.com/plyrthn/ds2_sd_card_music_player). This mod is a fork of it and ships as the same `ds2_musicplayer.asi`, so the original would be overwritten. Do not install it separately.

## Install

1. Unzip into the game folder, next to `DS2.exe` (Steam: Manage > Browse local files).
2. Start the game once and close it. This creates `sd_music\soundcloud.txt`.
3. Paste SoundCloud links into that file, one per line (on SoundCloud: Share > Copy link).
4. Start the game and open the music player. Each link is a group at the end of the list.

Edits to `soundcloud.txt` apply on the next game start. `sd_music\soundcloud_status.txt` shows what loaded and why a link failed.

## Volume

SoundCloud tracks follow Master Volume (Options > Audio Settings) and the music player's volume slider, and start near the level of the game's music. To adjust, add `volume=50` (half) or `volume=200` (double) to `soundcloud.txt`. Range 0 to 400, default 100. It applies within seconds, without a restart.

## Go+ tracks

Signed out, Go+ tracks play as 30 second previews. Run `Ds2ScHelper\DS2SoundCloud.exe`, sign in with a Go+ account, then start the game.

## How it works

- At launch the mod reads `soundcloud.txt` and starts `Ds2ScHelper\DS2SoundCloud.exe`, a small WebView2 app that hosts SoundCloud's widget.
- Each SoundCloud track becomes a normal music player entry, backed by a silent audio file of the right length. The game plays the silence; the helper plays the music.
- A named pipe connects the two. When you pick a track the mod sends play, and pause, resume and position follow the game's player. A hook on the game's volume settings sets the helper's level.
- Track titles and lengths are cached in `sd_music\.cache`, so the list is there at launch. The helper exits with the game.

## Limits

- 142 custom tracks in total (the music player's slot limit).
- The game's album art is shown, not SoundCloud's.
- The helper's entry in the Windows volume mixer sits near 0%. That is how the level is set. Leave it.
- A game update can break the mod.

## Troubleshooting

- No SoundCloud tracks: read `sd_music\soundcloud_status.txt`. Check that `Ds2ScHelper` sits next to `DS2.exe`.
- Tracks show but stay silent: look for `[SC]` lines in `ds2_musicplayer.DS2.log` (game folder) and in `Ds2ScHelper\helper.log`.

## Uninstall

Delete `version.dll`, `ds2_musicplayer.asi`, `avcodec-63.dll`, `avformat-63.dll`, `avutil-61.dll`, `swresample-7.dll` and `Ds2ScHelper\`. `sd_music\` holds your files and settings.

## Build

Needs Visual Studio Build Tools (C++) and the .NET SDK. `tools\package.ps1` builds the mod and helper and writes `out\release\DS2-SoundCloud-Walkman-<version>.zip`. `tests\run_tests.bat` runs the unit tests. Pushing a `v*` tag publishes that zip as a GitHub release; upload the same zip to Nexus.

## Credits and license

[plyrthn](https://github.com/plyrthn/ds2_sd_card_music_player) (SD Card mod), [ShadelessFox](https://github.com/ShadelessFox/odradek) (Odradek, which that mod builds on), [ThirteenAG](https://github.com/ThirteenAG/Ultimate-ASI-Loader) (Ultimate ASI Loader), FFmpeg (LGPL, `LICENSE-FFmpeg.txt`). MIT licensed, see `LICENSE`. SoundCloud content is for personal listening under SoundCloud's terms.
