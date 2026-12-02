#!/bin/sh
# Builds the audio-only FFmpeg DLLs for the Lite zip (Linux, mingw-w64 cross compiler, nasm).
# Same source commit as the full DLLs in vendor/ffmpeg (headers and ABI match), but only what
# the mod opens: m4a/opus (and the fallback for odd wav/mp3/flac/ogg files) plus their tags.
# Output: out/ffmpeg-lite/{avcodec-63,avformat-63,avutil-61,swresample-7}.dll
set -eu
COMMIT=836df4e85894b757debe268f84ffc08c57623a73
SHA256=5490d8410d95889639976ab1ac8b569a30b060f1a99d5463949174acbedf431c
root=$(cd "$(dirname "$0")/.." && pwd)
work=$root/out/ffmpeg-lite-build
rm -rf "$work" "$root/out/ffmpeg-lite"
mkdir -p "$work" "$root/out/ffmpeg-lite"
cd "$work"
curl -fsSL -o src.tar.gz "https://github.com/FFmpeg/FFmpeg/archive/$COMMIT.tar.gz"
echo "$SHA256  src.tar.gz" | sha256sum -c -
tar -xzf src.tar.gz
cd "FFmpeg-$COMMIT"
./configure --prefix="$work/prefix" --target-os=mingw32 --arch=x86_64 --cross-prefix=x86_64-w64-mingw32- \
  --enable-shared --disable-static --disable-autodetect --disable-everything \
  --disable-programs --disable-doc --disable-avdevice --disable-avfilter --disable-swscale --disable-network --disable-debug \
  --enable-protocol=file \
  --enable-demuxer=mov,ogg,mp3,flac,wav,aac \
  --enable-parser=aac,flac,mpegaudio,opus,vorbis \
  --enable-decoder=aac,alac,opus,mp3float,mp3,flac,vorbis,pcm_u8,pcm_s16le,pcm_s16be,pcm_s24le,pcm_s32le,pcm_f32le,pcm_f64le,pcm_alaw,pcm_mulaw,adpcm_ms,adpcm_ima_wav \
  --extra-ldflags=-static-libgcc
make -j"$(nproc)"
make install
for d in avcodec-63 avformat-63 avutil-61 swresample-7; do cp "$work/prefix/bin/$d.dll" "$root/out/ffmpeg-lite/"; done
x86_64-w64-mingw32-strip "$root"/out/ffmpeg-lite/*.dll
ls -l "$root/out/ffmpeg-lite"
