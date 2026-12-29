#!/bin/bash
# T-Deck Pro screens on the host: the real ui_deckpro.cpp, scr_mgr.c,
# peri_keypad.cpp, display_sleep.cpp, ui_form.cpp, ui_view.cpp and lib/lvgl under AddressSanitizer, board functions stubbed.
# Needs clang/clang++ only. Exit code 0 = all cases passed.
#
#   test/deckpro_ui/run.sh [case ...]
#
# DECKPRO_SRC=<dir>  take ui_deckpro.cpp, scr_mgr.c, peri_keypad.cpp, tdeck_pro_refresh.cpp, display_sleep.cpp
#                    from <dir>, <dir>/t-deck-pro and <dir>/ui_common where present
#                    (to run the cases against another state of the sources).
set -Eeu
trap 'rc=$?; echo "$0: stopped at line $LINENO (exit $rc): $BASH_COMMAND" >&2' ERR
T=$(cd "$(dirname "$0")" && pwd)
R=$(cd "$T/../.." && pwd)
OUT=$(mktemp -d "${TMPDIR:-/tmp}/deckpro_ui.XXXXXX")
trap 'rm -rf "$OUT"' EXIT
mkdir "$OUT/gen" "$OUT/obj"

src() { # <dir/file>: the override if it exists, else the repository file
    if [ -n "${DECKPRO_SRC:-}" ] && [ -f "$DECKPRO_SRC/$1" ]; then echo "$DECKPRO_SRC/$1"; else echo "$R/src/$1"; fi
}
UI=$(src t-deck-pro/ui_deckpro.cpp)
MGR=$(src ui_common/scr_mgr.c)
KEYPAD=$(src t-deck-pro/peri_keypad.cpp)
FORM=$(src ui_common/ui_form.cpp)   # fields shared by all T-Decks
VIEW=$(src ui_common/ui_view.cpp)   # texts shared by all T-Decks
REFRESH=$(src t-deck-pro/tdeck_pro_refresh.cpp)   # e-paper refresh and display off
SLEEP=$(src display_sleep.cpp)      # wake and off timer

# the board's LVGL config, with the PSRAM allocator replaced by malloc
sed -e 's/"esp32-hal-psram.h"/<stdlib.h>/' -e 's/ps_malloc/malloc/g' -e 's/ps_realloc/realloc/g' \
    "$R/config/lv_conf.h" > "$OUT/gen/lv_conf.h"
# Build artifact, three host adaptations: tdeck_pro.h pulls in board libraries
# (peripheral.h is enough), a pointer-to-int cast is an error on 64 bit, and the
# native String has no assignment from char. #line keeps reports on the source.
{
    printf '#line 1 "%s"\n' "$UI"
    sed -e 's/^#include "tdeck_pro.h"/#include "peripheral.h"/' \
        -e 's/(int)e->user_data/(int)(intptr_t)e->user_data/' \
        -e 's/strg = meshcom_settings\.node_\(l[ao][tn]\)_c;/strg = String(meshcom_settings.node_\1_c);/' "$UI"
} > "$OUT/gen/ui_deckpro.cpp"

COMMON=(-g -O1 -funsigned-char -fsanitize=address -w
    -DLV_LVGL_H_INCLUDE_SIMPLE -DLV_CONF_INCLUDE_SIMPLE
    -include "$OUT/gen/lv_conf.h" -I"$OUT/gen" -I"$R/lib/lvgl")
CFLAGS=("${COMMON[@]}" -I"$T/cstubs" -I"$R/src/ui_common" -I"$R/src/t-deck-pro/src")
CXXFLAGS=("${COMMON[@]}" -std=gnu++17 -DNATIVE_BUILD -DUNIT_TEST -DNBR_MAX_ROWS=30 -DMAX_MAP=5
    -DBOARD_T_DECK_PRO -I"$T" -I"$T/stubs" -I"$R/test/support" -I"$R/src"
    -I"$R/src/t-deck-pro" -I"$R/src/ui_common" -I"$R/src/commands"
    -include HardwareSerial.h)     # peri_gps.h: the host Arduino.h has no HardwareSerial

# LVGL and the screen fonts, 4 compiles at a time, several files per compile
( cd "$OUT/obj" &&
  find "$R/lib/lvgl/src" "$R/src/t-deck-pro/src" -name '*.c' -print0 |
  xargs -0 -n 12 -P 4 clang -c "${CFLAGS[@]}" )
clang -c "${CFLAGS[@]}" "$MGR" -o "$OUT/obj/scr_mgr.o"
clang++ -c "${CXXFLAGS[@]}" "$T/cases.cpp" -o "$OUT/obj/cases.o" & p1=$!
clang++ -c "${CXXFLAGS[@]}" "$T/board.cpp" -o "$OUT/obj/board.o" & p2=$!
clang++ -c "${CXXFLAGS[@]}" "$KEYPAD" -o "$OUT/obj/peri_keypad.o" & p3=$!
clang++ -c "${CXXFLAGS[@]}" "$FORM" -o "$OUT/obj/ui_form.o" & p4=$!
clang++ -c "${CXXFLAGS[@]}" -include Arduino.h -include "$T/board.h" "$VIEW" -o "$OUT/obj/ui_view.o" & p5=$!
clang++ -c "${CXXFLAGS[@]}" -include Arduino.h -include Adafruit_TCA8418.h "$REFRESH" -o "$OUT/obj/tdeck_pro_refresh.o" & p6=$!
built=0
clang++ -c "${CXXFLAGS[@]}" "$SLEEP" -o "$OUT/obj/display_sleep.o" & p7=$!
for p in "$p1" "$p2" "$p3" "$p4" "$p5" "$p6" "$p7"; do wait "$p" || built=1; done
[ $built = 0 ]
clang++ -fsanitize=address "$OUT"/obj/*.o -o "$OUT/rig"

if [ $# -gt 0 ]; then names="$*"; else names=$("$OUT/rig"); fi
failed=0
for name in $names; do
    # subshell: keeps the shell's own "Abort trap" line in the log
    if ( "$OUT/rig" "$name"; exit $? ) > "$OUT/$name.log" 2>&1; then
        echo "PASS $name"
    else
        failed=1
        echo "FAIL $name"
        # the firmware prints too: show the check or the ASan headline
        grep -E '^FAIL|ERROR: AddressSanitizer|^SUMMARY' "$OUT/$name.log" | cut -c1-220 || tail -5 "$OUT/$name.log"
    fi
done
exit $failed
