# Changelog

## 1.0.0

- SoundCloud playlists, profiles and tracks in the music player, from `sd_music\soundcloud.txt`. One group per link.
- SoundCloud cover art in the music list and the now-playing panel (game version 1.10.89).
- SoundCloud volume follows the game's Master Volume and Walkman slider curves, measured against the original tracks. `volume=` scales it.
- SoundCloud shares the game's entry in the Windows volume mixer: the game's slider and mute apply to both.
- Pause, resume and position follow the game's player. A local `sd_music` track stops SoundCloud playback.
- `sd_music\soundcloud_status.txt` reports each link and flags Go+ previews.
- Optional SoundCloud sign-in for Go+: a `signin` line in `soundcloud.txt` opens the sign-in window at game start.
- The SoundCloud helper is a DLL loaded into the game. The download contains no executable.
- Share links with tracking parameters and mobile links are cleaned up.
- Main zip (3 MB) with an audio-only FFmpeg build; optional Full zip with the standard FFmpeg build.
- Security: the helper pipe accepts only the current Windows user, the mod validates what the helper sends, cover art decoding accepts only JPEG and PNG, `helper.log` does not record SoundCloud links, and the ASI loader download is checked against a pinned hash.
