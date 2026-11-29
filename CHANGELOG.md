# Changelog

## 1.0.0 (2026-11-29)

First release, based on plyrthn's SD Card mod.

- SoundCloud playlists, profiles and tracks in the music player, from `sd_music\soundcloud.txt`.
- One group per playlist, titled after the playlist.
- SoundCloud tracks follow Master Volume and the music player's volume slider, matched to the level of the game's music; `volume=` scales them (percent, default 100).
- Pause, resume and seek follow the game's player.
- `sd_music\soundcloud_status.txt` reports each link and flags Go+ previews.
- Optional SoundCloud sign-in for Go+ accounts.
- Share links with tracking parameters and mobile links are cleaned up automatically.
- The research dump `minimal_music.bnk` is only written with `sd_music\.debug_log`.
