# DS2 SoundCloud Walkman

Adds SoundCloud playlists, profiles and tracks to the Death Stranding 2 music player, next to the OG soundtrack. Audio streams through SoundCloud's official player. Nothing is downloaded.

Download: [Nexus Mods](https://www.nexusmods.com/deathstranding2onthebeach/mods/117) or [GitHub Releases](https://github.com/lukaazman/DS2Soundcloud/releases).

Based on [plyrthn's SD Card mod](https://github.com/plyrthn/ds2_sd_card_music_player) (MIT), so audio files in `sd_music\` still work.

## Requirements

- Death Stranding 2, Steam PC version
- Windows 10 or 11, 64-bit
- Internet connection while you play
- [.NET Framework 4.8](https://dotnet.microsoft.com/download/dotnet-framework/net48) and the [WebView2 Runtime](https://go.microsoft.com/fwlink/p/?LinkId=2124703). Windows 11 and current Windows 10 already have both.

No other mods are needed. The mod already contains both mods it depends on:

- [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader), as `version.dll`. If another mod already provides `version.dll`, keep that file.
- plyrthn's [SD Card mod](https://github.com/plyrthn/ds2_sd_card_music_player). This mod is a fork of it and ships as the same `ds2_musicplayer.asi`, so the original would be overwritten. Do not install it separately.

## Files

| File | Size | Contents |
|---|---|---|
| Main | 3 MB | the mod, the SoundCloud helper, the ASI loader and an audio-only FFmpeg build (`tools/ffmpeg-lite.sh`) |
| Full (optional) | 50 MB | the same, with the standard FFmpeg build |

Install one of them. Both have every feature and play the same files (`wav`, `mp3`, `flac`, `ogg`, `m4a`, `opus`). Full also decodes the codecs those files almost never use, such as AC-3 inside `m4a`. Both zips are laid out like the game folder, so Vortex and manual installs put the files next to `DS2.exe`.

## Install

1. Unzip into the game folder, next to `DS2.exe` (Steam: Manage > Browse local files), or install with Vortex.
2. Start the game once and close it. This creates `sd_music\soundcloud.txt`.
3. Paste SoundCloud links into that file, one per line (on SoundCloud: Share > Copy link).
4. Start the game and open the music player. Each link is a group at the end of the list.

Edits to `soundcloud.txt` apply on the next game start. `sd_music\soundcloud_status.txt` shows what loaded and why a link failed.

## Volume

SoundCloud tracks follow Master Volume (Options > Audio Settings) and the music player's volume slider through the same curves the game uses for its own music, and play near its level. In the Windows volume mixer they share the game's entry, so the game's slider and mute apply to both. To adjust, add `volume=50` (half) or `volume=200` (double) to `soundcloud.txt`. Range 0 to 400, default 100. It applies within seconds, without a restart.

## Go+ tracks

Signed out, Go+ tracks play as 30 second previews. Run `Ds2ScHelper\DS2SoundCloud.exe`, sign in with a Go+ account, then start the game.

## How it works

- At launch the mod reads `soundcloud.txt` and starts `Ds2ScHelper\DS2SoundCloud.exe`, a small WebView2 app that hosts SoundCloud's widget.
- Each SoundCloud track becomes a normal music player entry, backed by a silent audio file of the right length. The game plays the silence; the helper plays the music.
- A named pipe connects the two. When you pick a track the mod sends play, and pause, resume and position follow the game's player. A hook on the game's volume settings sets the helper's level.
- Track titles and lengths are cached in `sd_music\.cache`, so the list is there at launch. The helper exits with the game.

## Limits

- 142 custom tracks in total (the music player's slot limit).
- SoundCloud cover art needs game version 1.10.89. On other versions SoundCloud tracks show a game cover.
- A game update can break the mod.

## Troubleshooting

- No SoundCloud tracks: read `sd_music\soundcloud_status.txt`. Check that `Ds2ScHelper` sits next to `DS2.exe`.
- Tracks show but stay silent: look for `[SC]` lines in `ds2_musicplayer.DS2.log` (game folder) and in `Ds2ScHelper\helper.log`.
- "Windows protected your PC" when you start `DS2SoundCloud.exe` yourself: the files are not code-signed, so SmartScreen does not know the publisher. Click More info > Run anyway. The source code is on [GitHub](https://github.com/lukaazman/DS2Soundcloud), and the release zips are built from it by GitHub Actions.

## Uninstall

Remove the mod in Vortex, or delete `version.dll`, `ds2_musicplayer.asi`, `DS2SoundCloud-LICENSES.txt`, `Ds2ScHelper\`, `avcodec-63.dll`, `avformat-63.dll`, `avutil-61.dll` and `swresample-7.dll`. `sd_music\` holds your files and settings.

## Build

Needs Visual Studio Build Tools (C++) and the .NET SDK. `tools\package.ps1` builds the mod and helper and writes the release zips to `out\release\`. It needs the audio-only FFmpeg DLLs in `out\ffmpeg-lite\`: run `tools/ffmpeg-lite.sh` on Linux, or take the `ffmpeg-lite` artifact from CI. `tests\run_tests.bat` runs the unit tests. Pushing a `v*` tag publishes the zips as a GitHub release; upload the same zips to Nexus (Main as the main file, Full as optional).

## Credits and license

[plyrthn](https://github.com/plyrthn/ds2_sd_card_music_player) (SD Card mod), [ShadelessFox](https://github.com/ShadelessFox/odradek) (Odradek, which that mod builds on), [ThirteenAG](https://github.com/ThirteenAG/Ultimate-ASI-Loader) (Ultimate ASI Loader), FFmpeg (LGPL). MIT licensed, see `LICENSE`; the zips carry all notices in `DS2SoundCloud-LICENSES.txt`. SoundCloud content is for personal listening under SoundCloud's terms.
