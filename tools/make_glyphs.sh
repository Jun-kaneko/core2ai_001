#!/bin/sh
# Core2の画面に出せる文字の一覧 relay/glyphs.txt を作る。先に pio run でM5GFXを取得しておく。
# 使い方: tools/make_glyphs.sh [M5GFXのフォルダー]
set -e
cd "$(dirname "$0")/.."
gfx=${1:-.pio/libdeps/m5stack-core2/M5GFX}
out=$(mktemp -d)
cc -O1 -w -I"$gfx/src/lgfx/Fonts/IPA" tools/glyphs.c "$gfx/src/lgfx/Fonts/IPA/lgfx_font_japan.c" -o "$out/glyphs"
"$out/glyphs" > relay/glyphs.txt
rm -r "$out"
python3 -c "print(len(open('relay/glyphs.txt', encoding='utf8').read().strip()), '文字')"
