#!/usr/bin/env bash
set -euo pipefail
src=$(realpath "$1")
dest=$2
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
mkdir -p "$dest"
unzip -q "$src" 'sound/*.mid' -d "$tmp"
for name in Open Music{1..9} Won Lost; do
  fluidsynth -ni -q -r 32000 -F "$tmp/render.wav" /usr/share/sounds/sf2/FluidR3_GM.sf2 "$tmp/sound/$name.mid"
  ffmpeg -nostdin -loglevel error -y -i "$tmp/render.wav" -codec:a libmp3lame -b:a 112k "$dest/$name.mp3"
  peak=$(ffmpeg -nostdin -i "$dest/$name.mp3" -af volumedetect -f null - 2>&1 | awk '/max_volume:/ {print $(NF-1)}')
  echo "$name peak $peak dB"
  awk -v db="$peak" 'BEGIN {exit !(db != "" && db+0 > -65)}'
done
