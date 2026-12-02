#!/usr/bin/env bash
# Generuje czcionke 6x10 z polskimi literami dla U8g2 (tylko potrzebne znaki: ASCII + ą ć ę ł ń ó ś ź ż
# i wielkie). Wymaga narzedzia bdfconv i pliku 6x10.bdf z repozytorium olikraus/u8g2:
#   git clone --depth 1 --filter=blob:none --sparse https://github.com/olikraus/u8g2
#   cd u8g2 && git sparse-checkout set --skip-checks tools/font/bdfconv tools/font/bdf/6x10.bdf tools/font/bdf/5x8.bdf tools/font/bdf/10x20.bdf
#   make -C tools/font/bdfconv
#   U8G2_REPO=$PWD tools/czcionka/generuj.sh
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
R=${U8G2_REPO:?ustaw U8G2_REPO=sciezka do sklonowanego olikraus/u8g2}
OUT="$ROOT/firmware/sterownik_oleju/czcionka_pl.h"
TMP=$(mktemp)
"$R/tools/font/bdfconv/bdfconv" -f 1 -m '32-126,211,243,260-263,280,281,321-324,346,347,377-380' \
  -n u8g2_font_6x10_pl -o "$TMP" "$R/tools/font/bdf/6x10.bdf"
{
  echo "// Czcionka 6x10 (Misc Fixed, domena publiczna) z polskimi literami - wygenerowana przez"
  echo "// tools/czcionka/generuj.sh. Rysowac funkcjami drawUTF8 / getUTF8Width."
  echo "#pragma once"
  echo "#include <U8g2lib.h>"
  cat "$TMP"
} > "$OUT"
# Mniejsza czcionka 5x8 do wierszy menu i ekranow tekstowych (ten sam zestaw znakow co 6x10).
TMP3=$(mktemp)
"$R/tools/font/bdfconv/bdfconv" -f 1 -m '32-126,211,243,260-263,280,281,321-324,346,347,377-380' \
  -n u8g2_font_5x8_pl -o "$TMP3" "$R/tools/font/bdf/5x8.bdf"
{
  echo ""
  echo "// Czcionka 5x8 (Misc Fixed) z polskimi literami - wiersze menu."
  cat "$TMP3"
} >> "$OUT"
rm -f "$TMP3"

# Duza czcionka 10x20 do wartosci (ekran edycji, jednostka na ekranie glownym): tylko znaki,
# ktore wystepuja w wartosciach i jednostkach (cyfry, . % / C i male litery + ą ł) - mniej pamieci.
TMP2=$(mktemp)
"$R/tools/font/bdfconv/bdfconv" -f 1 \
  -m '32,37,46,47,48-57,67,97-99,101,103-105,107-112,114-116,121,122,261,322' \
  -n u8g2_font_10x20_pl -o "$TMP2" "$R/tools/font/bdf/10x20.bdf"
{
  echo ""
  echo "// Czcionka 10x20 (Misc Fixed) - tylko znaki wartosci, z ą i ł."
  cat "$TMP2"
} >> "$OUT"
rm -f "$TMP" "$TMP2"
echo "zapisano $OUT"
