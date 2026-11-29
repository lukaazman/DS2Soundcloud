# DS2 SoundCloud Walkman: public release design

## Goal

Anyone can install the mod, add SoundCloud playlists, and hear them in the in-game music player like the OG soundtrack. Install and setup take as few steps as possible.

## What exists

- Fork of plyrthn's SD Card mod (MIT). Local files in `sd_music\` still work.
- `src\sc_bridge.inc`: reads `sd_music\soundcloud.txt` (one URL), launches the helper, adds one Walkman entry per track with a silent PCM WEM of the right length, sends play/pause over a named pipe, follows the Wwise voice to pause/resume.
- `helper\`: WinForms + WebView2 exe hosting the official SoundCloud widget. Modes: pipe (game), `--login`, `--selftest`.
- Verified outside the game: parser test, end-to-end test with a real playlist. In game: tracks were injected and the game posted their events; the pipe failed because `crs-handler.exe` also loads the ASI. Fixed (DS2.exe only, pipe name per PID), not yet confirmed in game.

## Decisions

1. **Sign-in is optional.** Public and secret playlist links play without it. Go+ tracks play as 30 s previews when signed out. `soundcloud_status.txt` says when it detects previews (duration exactly 30000 ms) and how to sign in.
2. **No setup app (user decision, 2026-11-29).** Links stay in `sd_music\soundcloud.txt`, edited by hand. Double-clicking `Ds2ScHelper\DS2SoundCloud.exe` opens only the SoundCloud sign-in window. The game starts the same exe hidden with `--pipe`.
3. **Feedback without UI.** After each check the mod writes `sd_music\soundcloud_status.txt`: one line per link with the track count, how many are 30 s previews, or that the link failed.
4. **Several playlists.** `soundcloud.txt` holds one URL per line. Each playlist is one group in the Walkman: artist heading = playlist title, row = track title. The helper switches the widget to the right playlist on play.
5. **No runtime install.** The helper targets .NET Framework 4.8, which ships with Windows 10/11. WebView2 Runtime ships with Windows 11 and current Windows 10; if missing, the sign-in window links to Microsoft's installer.
6. **Install.** Unzip into the game folder. Same ASI name as the SD Card mod, so it replaces it and keeps its features.
7. **Text.** All user-facing text (README, Nexus page, setup strings, config comments, changelog) is short, plain, and free of filler (humanizer-eng rules).

## Gaps filled

- Position sync: if the widget drifts more than 2 s from the Wwise voice, seek it.
- Unavailable or geo-blocked tracks are skipped. Warn above 142 custom tracks (engine cap).
- Offline: the track list comes from the cache; play errors go to the log.
- Remove debug leftovers from the install: test sine mp3, `minimal_music.bnk` dump.
- Helper stays invisible in game mode and exits with the game.

## Out of scope

- In-game overlay or hotkey UI, and a separate setup app (user chose the text file).
- Following the game's music volume setting (`volume=` in soundcloud.txt).
- Custom album art (unfinished upstream).

## Testing

- Unit test (parser, WEM) and end-to-end test (real helper, real playlists) for every change.
- Game: I start and close DS2 myself and read `ds2_musicplayer.DS2.log` and `helper.log`. No desktop-control tool is available here; I will try PowerShell screenshots and `SendInput`. If the game ignores synthetic input, the user opens the Walkman once while I watch the logs.

## Release contents

`version.dll`, `ds2_musicplayer.asi`, ffmpeg DLLs, `Ds2ScHelper\`, `README.txt`, licenses. Packaged as one zip.
