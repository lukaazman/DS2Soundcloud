# FFmpeg (vendored dev package)

Linked directly into the .asi (avformat, avcodec, avutil, swresample) so
anything the native decoders (dr_mp3/dr_flac/dr_wav/stb_vorbis) don't
handle - m4a/aac, opus, wma, whatever else - still decodes without a
subprocess, a temp file, or a runtime download.

Pinned build: **BtbN/FFmpeg-Builds, n9.0, win64, lgpl-shared**
(`ffmpeg-n9.0-latest-win64-lgpl-shared-9.0.zip`, FFmpeg version
`n9.0.1-29-gad500d59cb-20260912`)

- Source: https://github.com/BtbN/FFmpeg-Builds/releases/download/latest/ffmpeg-n9.0-latest-win64-lgpl-shared-9.0.zip
- Whole-zip sha256: `d2a82b5a964d4f9e23406aa8e33044519d96afc1534ab38c0c13dfb393ca8cbc`
- License: LGPL (see `LICENSE.txt` in this folder, extracted verbatim from
  the package). No GPL-only components enabled, that's what "lgpl" in
  the build name means.

`fetch.bat` in this folder pulls the package down, checks its hash, and
copies out only what's actually needed into `include/`, `lib/`, `bin/`
(headers+import libs+DLLs are gitignored, never committed, this file and
`LICENSE.txt` are the only tracked files here). `do_build.bat` runs it
automatically if `lib/avcodec.lib` is missing. End users never touch any
of this, the four runtime DLLs below ship pre-built next to the .asi in
the release zip.

Only `avformat`, `avcodec`, `avutil`, `swresample` are pulled out of the
package (not `avfilter`/`avdevice`/`swscale`, we don't need loudnorm or
any of ffmpeg's own filters since decoded PCM runs through the same
RMS-normalize pipeline as the native decoders, and we're not touching
video or capture devices). Runtime DLL sizes from this build:

| DLL | size |
|---|---|
| avcodec-63.dll | 86.2 MB |
| avformat-63.dll | 21.6 MB |
| avutil-61.dll | 2.9 MB |
| swresample-7.dll | 0.7 MB |

`avcodec-63.dll` is the bulk of it, it's a universal build with every
codec ffmpeg supports (we only use a handful of audio decoders). A
custom `--disable-everything`-style trim would cut this a lot but means
building ffmpeg from source, that's a separate task if the size ever
becomes a real problem.

## Bumping the pinned version

1. Pick a new tag from https://github.com/BtbN/FFmpeg-Builds/releases
   (use a numbered tag like `n9.1`, not `master-latest`, so the build is
   reproducible).
2. Update `VER`/`PKG`/`SHA256` at the top of `fetch.bat` (get the new
   zip's sha256 from the GitHub release page or `sha256sum`).
3. Delete this folder's `include/`, `lib/`, `bin/` if they exist locally
   and re-run `do_build.bat` to confirm the new package fetches and
   links cleanly. DLL filenames are version-suffixed
   (`avcodec-64.dll` etc), `fetch.bat` and `do_build.bat`'s copy step
   both hardcode the current suffixes and need updating to match.
