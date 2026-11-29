DS2 SoundCloud Walkman 1.0.0

Play SoundCloud playlists in the Death Stranding 2 music player, next to the game's soundtrack.
It includes plyrthn's SD Card mod, so audio files in sd_music\ still work too.


INSTALL

1. Unzip everything into the game folder, next to DS2.exe.
   Steam: right-click the game > Manage > Browse local files.
2. Start the game once and close it. This creates sd_music\soundcloud.txt.
3. Paste your SoundCloud links into sd_music\soundcloud.txt, one per line.
   A playlist, a profile or a single track all work. On SoundCloud use Share > Copy link.
4. Start the game. Your tracks are at the end of the music player list, one group per playlist.

If you have the SD Card mod, overwrite its files. This mod replaces it.
If you already use Ultimate ASI Loader (version.dll) for another mod, keep yours.


VOLUME

SoundCloud tracks follow the game's Master Volume (Options > Audio Settings) and the
music player's volume slider (R / T), and start at about the same level as the game's music.
If they still sound louder or quieter, add a line to soundcloud.txt:
volume=50 for half, volume=200 for double (default 100, up to 400).


SIGN IN (OPTIONAL)

Most links play without an account. Go+ tracks play as 30-second previews unless you
sign in with a Go+ account: run Ds2ScHelper\DS2SoundCloud.exe, sign in, then start the game.


CHECK WHAT LOADED

sd_music\soundcloud_status.txt lists every link with its track count, or why it failed,
and says when a playlist has 30-second previews.
After you edit soundcloud.txt, restart the game.


GOOD TO KNOW

- You need an internet connection while you play. Nothing is downloaded: the audio streams
  through SoundCloud's official player.
- The music player holds 142 custom tracks in total. Extra tracks are left out.
- Tracks show a game album cover, not the SoundCloud artwork.
- The sound comes from a small helper program (Ds2ScHelper). It starts and stops with the
  game and pauses when the game's player pauses. In the Windows volume mixer its entry
  sits near 0%: that is how the mod sets the level, so leave it as it is.


REQUIREMENTS

Windows 10 or 11, .NET Framework 4.8 and Microsoft Edge WebView2 Runtime.
Windows 11 and up-to-date Windows 10 include both.
WebView2 download: https://go.microsoft.com/fwlink/p/?LinkId=2124703


TROUBLESHOOTING

- No SoundCloud tracks in the list: read sd_music\soundcloud_status.txt. Check that the
  Ds2ScHelper folder is next to DS2.exe.
- Tracks show but stay silent: look for lines with [SC] in ds2_musicplayer.DS2.log in the
  game folder, and in Ds2ScHelper\helper.log.


UNINSTALL

Delete version.dll, ds2_musicplayer.asi, avcodec-63.dll, avformat-63.dll, avutil-61.dll,
swresample-7.dll and the Ds2ScHelper folder. sd_music\ holds your files and settings.


CREDITS AND LICENSES

SD Card mod: plyrthn (MIT). Odradek and Decima tools: ShadelessFox.
Ultimate ASI Loader: ThirteenAG (MIT). FFmpeg: LGPL, see LICENSE-FFmpeg.txt.
This mod is MIT licensed. SoundCloud content is subject to SoundCloud's terms;
use it for personal listening.
