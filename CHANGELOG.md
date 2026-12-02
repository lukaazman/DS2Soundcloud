# Changelog

## 1.1.0

- SoundCloud cover art in the music list and the now-playing panel (game version 1.10.89).
- SoundCloud volume follows the game's own Master Volume and Walkman slider curves, measured against the original tracks.
- SoundCloud shares the game's entry in the Windows volume mixer: no separate entry, the game's slider and mute apply to both.
- Main zip with only what the game needs, 3 MB instead of 50 MB: FFmpeg is now an audio-only build. The readme and changelog stay on GitHub.
- Optional Full zip with the standard FFmpeg build, for the rare codecs the audio-only build leaves out.
- Security: the helper pipe accepts only the current Windows user, the mod validates what the helper sends, cover art decoding accepts only JPEG and PNG, `helper.log` no longer records SoundCloud links, and the ASI loader download is checked against a pinned hash.
- Removed unused experimental jacket code.

## 1.0.0

- SoundCloud playlists, profiles and tracks in the music player, from `sd_music\soundcloud.txt`. One group per playlist.
- Master Volume and the music player's volume slider control SoundCloud tracks, matched to the game's music. `volume=` scales them.
- Pause, resume and position follow the game's player.
- `sd_music\soundcloud_status.txt` reports each link and flags Go+ previews.
- Optional SoundCloud sign-in for Go+.
- Share links with tracking parameters and mobile links are cleaned up.
