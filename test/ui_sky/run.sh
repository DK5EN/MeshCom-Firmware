#!/bin/bash
# GPS sky view on the host: ui_sky.cpp, gps_skyplot.cpp, the T-Deck Pro page
# (tdeck_pro_gps_sky.cpp) and lib/lvgl under AddressSanitizer.
# Needs clang/clang++ only. Exit code 0 = all checks passed.
#
#   test/ui_sky/run.sh [dump]      dump: print every object of the page
#
# UI_SKY_PRO=<file>  compile this tdeck_pro_gps_sky.cpp instead (compare the
#                    dump against another state of the page).
set -Eeu
trap 'rc=$?; echo "$0: stopped at line $LINENO (exit $rc): $BASH_COMMAND" >&2' ERR
T=$(cd "$(dirname "$0")" && pwd)
R=$(cd "$T/../.." && pwd)
OUT=$(mktemp -d "${TMPDIR:-/tmp}/ui_sky.XXXXXX")
trap 'rm -rf "$OUT"' EXIT
mkdir "$OUT/gen" "$OUT/obj"

# the board's LVGL config, with the PSRAM allocator replaced by malloc
sed -e 's/"esp32-hal-psram.h"/<stdlib.h>/' -e 's/ps_malloc/malloc/g' -e 's/ps_realloc/realloc/g' \
    "$R/config/lv_conf.h" > "$OUT/gen/lv_conf.h"
# The page is compiled from a copy: its own directory would otherwise win over
# the stubs. Of ui_deckpro.h only the colours are needed.
cp "${UI_SKY_PRO:-$R/src/t-deck-pro/tdeck_pro_gps_sky.cpp}" "$OUT/gen/page.cpp"
cp "$R/src/t-deck-pro/tdeck_pro_gps_sky.h" "$OUT/gen/"
{ echo '#include <lvgl.h>'; grep '#define DECKPRO_COLOR_' "$R/src/t-deck-pro/ui_deckpro.h"; } > "$OUT/gen/ui_deckpro.h"

COMMON=(-g -O1 -funsigned-char -fsanitize=address -w
    -DLV_LVGL_H_INCLUDE_SIMPLE -DLV_CONF_INCLUDE_SIMPLE
    -include "$OUT/gen/lv_conf.h" -I"$T/stubs" -I"$OUT/gen" -I"$R/lib/lvgl")
CXXFLAGS=("${COMMON[@]}" -std=gnu++17 -DBOARD_T_DECK_PRO -I"$R/src" -I"$R/src/ui_common")

# LVGL and the one screen font, 4 compiles at a time, several files per compile
( cd "$OUT/obj" &&
  find "$R/lib/lvgl/src" "$R/src/t-deck-pro/src/Font_Mono_Bold_14.c" -name '*.c' -print0 |
  xargs -0 -n 12 -P 4 clang -c "${COMMON[@]}" )
for f in "$T/main.cpp" "$OUT/gen/page.cpp" "$R/src/ui_common/ui_sky.cpp" "$R/src/gps_skyplot.cpp"; do
    clang++ -c "${CXXFLAGS[@]}" "$f" -o "$OUT/obj/$(basename "$f" .cpp).o"
done
clang++ -fsanitize=address "$OUT"/obj/*.o -o "$OUT/rig"
"$OUT/rig" "$@"
