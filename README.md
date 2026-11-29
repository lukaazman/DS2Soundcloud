# SD Card - Music Player

Adds an SD Card to your music player so you can add your own music!

A mod for Death Stranding 2. Drop audio files into a folder, launch the
game, your tracks show up alongside the OG ones with proper artist/title
labels.

> **Heads up:** custom album art isn't working yet. Your tracks display
> whatever OG cover the game happens to bind. The reverse engineering for
> per-row jacket binding got pretty far but didn't reach the finish line
> - notes in `research/RESEARCH.md` if you want to pick it up.
>
> **Track limit:** the music engine ships with a 100-slot table, which
> the mod relocates to a 200-slot one at runtime. With the OG game's 58
> tracks that gives you up to 142 customs. Drop more than that into
> `sd_music/` and the mod loads the first 142 and logs a warning. Notes
> on the relocation are in `research/RESEARCH.md` if you're curious.

## How to Use

The mod creates an `sd_music` folder next to `DS2.exe` on first launch
(or you can make it yourself). Drop your audio files in there. Launch
the game. Open the music player from the in-game menu. Your tracks will
be at the bottom of the list under whatever artist names came from the
file tags.

Filename convention is `Artist - Title.ext` (e.g.
`Low Roar - I'm Leaving.mp3`). ID3 tags override filename if they're
present, so a properly tagged MP3 will use those.

The mod loads via Ultimate ASI Loader (`version.dll`). The release
artifact bundles a pinned copy alongside the `.asi` so you can just
drop both files next to `DS2.exe`.

## Supported Formats

- mp3 (native decoder, full speed)
- flac (native decoder)
- ogg vorbis (native decoder)
- wav (native decoder)
- anything else ffmpeg can decode (m4a/aac, opus, wma, etc) - linked
  directly into the `.asi`, no separate ffmpeg install and nothing
  downloaded at runtime

The decoded audio is wrapped in a standard `WAVE_FORMAT_EXTENSIBLE` PCM
container that Wwise's PCM source plugin reads natively. No proprietary
encoder needed - the whole pipeline is open source.

## Loudness

Tracks are loudness-normalized to roughly the same listening volume so a
quiet acoustic track and a brick-walled modern release end up at
comparable levels: single-pass RMS normalization to -20 dBFS RMS
(≈ -16 LUFS), output peak clamped at -1 dBFS to prevent clipping. Same
pipeline regardless of format, decoding always ends up as PCM in memory
before this runs.

Override behavior with environment variables (set before launching the
game):

- `DS2_MUSIC_NORMALIZE=0` - turn normalization off, fall back to a flat
  per-track gain.
- `DS2_MUSIC_TARGET_DBFS=-18` - change the integrated RMS target
  (range -40 to -6 dBFS, default -20).
- `DS2_MUSIC_GAIN_DB=-3` - flat gain in dB used only when normalization
  is disabled (range -40 to +6, default -6).

Changing any of those invalidates the cached WEMs - delete
`sd_music\.cache\wem\` to force a re-encode at the new settings (or
just bump the cache by deleting the `_version` marker file).

## Build

Clone with submodules:

```
git clone --recurse-submodules https://github.com/plyrthn/ds2_sd_card_music_player
```

If you already cloned without submodules:

```
git submodule update --init --recursive
```

Then run `do_build.bat` from the repo root. Needs VS 2022 Build Tools.
First run also fetches a pinned ffmpeg dev package (headers/import
libs/DLLs, see `vendor/ffmpeg/README.md`) if it isn't already vendored,
needs network access once. End users never need this, the resulting
DLLs ship pre-built next to the `.asi`.

## Layout

```
src/                       main C++ source
  jacket_bc7_core.h        shared cover-art -> BC7 pipeline (mod + standalone tool)
vendor/
  minhook/                 submodule -> TsudaKageyu/minhook
  single_header/           dr_libs + stb_vorbis + stb_image(_resize2) drop-ins
  ffmpeg/                  vendored ffmpeg dev package (fetched, not committed)
  bc7enc16/                BC7 encoder for custom album art
tools/
  jacket_dds_test.cpp      standalone jacket-encode verification (see file header)
research/
  RESEARCH.md              architecture + RE notes
  HISTORICAL_AUDIO_NOTES.md  earlier audio-injection writeup
  frida/                   diagnostic frida scripts from the album-art work
  reference/               extracted Wwise bank json (reference data)
do_build.bat               build script
```

## Third-party libraries

Everything below ships next to the `.asi` (statically compiled in, or as
a DLL sitting in the same folder), no separate install and nothing
fetched at runtime.

- **MinHook** by Tsuda Kageyu (`vendor/minhook`, submodule).
  https://github.com/TsudaKageyu/minhook
- **dr_mp3 / dr_flac / dr_wav** by David Reid (mackron), in
  `vendor/single_header/`. https://github.com/mackron/dr_libs
  (dr_mp3 wraps minimp3 by lieff, CC0.)
- **stb_vorbis / stb_image / stb_image_resize2** by Sean Barrett, in
  `vendor/single_header/`. https://github.com/nothings/stb
- **FFmpeg** (avformat/avcodec/avutil/swresample), LGPL, dynamically
  linked. Handles anything outside the native four formats. Vendored
  build is BtbN's win64 lgpl-shared package, see
  `vendor/ffmpeg/README.md` for the exact pinned version, license text,
  and where the DLLs ship in the release. https://ffmpeg.org
- **bc7enc16** by Richard Geldreich, Jr. (MIT / public domain, your
  choice), in `vendor/bc7enc16/`. BC7 encoder used for custom album art.
  https://github.com/richgel999/bc7enc16

The release artifact also bundles a pinned copy of:

- **Ultimate ASI Loader** by ThirteenAG (MIT). The `version.dll` proxy
  that loads the `.asi` into the game.
  https://github.com/ThirteenAG/Ultimate-ASI-Loader

## Credits

**This mod could not exist without @ShadelessFox's work.** Full stop.

[odradek](https://github.com/ShadelessFox/odradek) is the DS2 asset
viewer and type-schema extractor that made it possible to understand
the engine's runtime layout at all. Every field offset in
`DSMusicPlayerTrackResource`, every `StreamingRef` detail, every RTTI
type descriptor - all of it came out of Odradek's schema dumps.
[decima-native](https://github.com/ShadelessFox/decima-native) and
[death-stranding-2-localizer](https://github.com/ShadelessFox/death-stranding-2-localizer)
provided the foundational Decima engine patterns that the injection
code is built on - the `RTTIKind` enum and the `Array<T>`/`Ref<T>`
struct layout in the source came directly from those repos, and the
Odradek-generated type schema is what nailed down every field offset
in `DSMusicPlayerTrackResource` and related types. Without those
tools and that prior research there would have been nothing to start
from.

@rudowinger, for running Odradek against the live game and sharing the
resulting dumps - the UITexture layout and StreamingRef details came
from those.

@mike20160236, for testing and finding the playback duration bug.

## License

MIT - see `LICENSE`. Vendored libraries keep their own licenses (MinHook
BSD-2, dr_libs / stb_vorbis public domain, bc7enc16 MIT/Unlicense, FFmpeg
LGPL - see `vendor/ffmpeg/LICENSE.txt`, also shipped as
`LICENSE-FFmpeg.txt` in the release zip). UAL ships its own MIT license
file alongside `version.dll` in the release zip.
