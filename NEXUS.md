# DS2 SoundCloud Walkman

Play SoundCloud playlists in the Death Stranding 2 music player, next to the game's soundtrack.

## What it does

- Paste SoundCloud links (playlists, profiles or tracks) into a text file. They show up in the in-game music player, one group per playlist.
- Play, pause and skip work like the OG tracks. Master Volume and the music player's volume slider control them, at about the same level as the game's music.
- Audio streams through SoundCloud's official player. Nothing is downloaded.
- Includes plyrthn's SD Card mod, so your own audio files in `sd_music\` keep working.

## Install

1. Unzip into the game folder, next to `DS2.exe`.
2. Start the game once and close it.
3. Paste your links into `sd_music\soundcloud.txt`, one per line.
4. Start the game and open the music player.

`sd_music\soundcloud_status.txt` shows what loaded. Go+ tracks play as 30-second previews unless you sign in with a Go+ account (run `Ds2ScHelper\DS2SoundCloud.exe`).

## Requirements

Windows 10/11, .NET Framework 4.8 and the WebView2 Runtime (both included in Windows 11 and up-to-date Windows 10). An internet connection while you play.

## Known limits

- Changes to the link file apply after a game restart.
- 142 custom tracks at most.
- SoundCloud artwork is not shown.

## Credits

plyrthn (SD Card mod), ShadelessFox (Odradek), ThirteenAG (Ultimate ASI Loader), FFmpeg.

## Permissions

MIT. Source included. SoundCloud content is for personal listening under SoundCloud's terms.
