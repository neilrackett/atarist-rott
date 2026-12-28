#!/bin/sh
# tools/bench/menubench.sh NAME MACHINE BUILDDIR [PARTS]
#
# Runs an ATARI_MENU_BENCH=1 build of the game (no Accelerator unless
# MDFW names its .mdfw) in EmuMD's Hatari to the end of its script and
# prints what each key took (menubench.py), from MENU.TXT and the screens,
# Mnn.RAW, in OUT/NAME.<part>.d/drive. PARTS (default "1 2 3 4", side by side): 1
# the titles, 2 the menus, 3 play, saving, loading and the map, 4 pausing,
# help, ending a game, the titles left alone and quitting. MACHINE: st (TOS
# 1.04), st8 (an STE at 8MHz), mste, tt (4MB), ttr (2MB of ST RAM and 4MB of
# TT RAM) or falcon.
#
#   make st ATARI_MENU_BENCH=1 BUILDDIR=build/mb OBJDIR=obj/mb
#   tools/bench/menubench.sh new st8 build/mb
#   python3 tools/bench/menubench.py tmp/bench/old tmp/bench/new
set -e
name=$1; mach=$2; build=$3; parts=${4:-1 2 3 4}
R=$(cd "$(dirname "$0")/../.." && pwd)
OUT=${OUT:-$R/tmp/bench}
TOSDIR=${TOSDIR:-$R/../atarist-reminiscence/tmp/tos}
HATARI=${HATARI:-$HOME/.cache/emumd/hatari-fork/build/src/hatari}
case $mach in
tt) m=tt; tos="$TOSDIR/TOS 3.06 - UK.rom"; args="--cpuclock 32 --memsize 4"; vbls=${VBLS:-40000} ;;
ttr) m=tt; tos="$TOSDIR/TOS 3.06 - UK.rom"; args="--cpuclock 32 --memsize 2 --ttram 4 --addr24 off"; vbls=${VBLS:-40000} ;;
falcon) m=falcon; tos="$TOSDIR/TOS 4.04 - UK.img"; args="--cpuclock 16 --monitor vga --memsize 4"; vbls=${VBLS:-40000} ;;
mste) m=megaste; tos="$TOSDIR/TOS 2.06 - UK - Original.IMG"; args="--cpuclock 16 --memsize 4"; vbls=${VBLS:-40000} ;;
st) m=st; tos="$TOSDIR/TOS 1.04 - UK.img"; args="--cpuclock 8 --memsize 4"; vbls=${VBLS:-60000} ;;
st8) m=ste; tos="$TOSDIR/TOS 1.62 - UK.img"; args="--cpuclock 8 --memsize 4"; vbls=${VBLS:-60000} ;;
*) echo "machine?"; exit 1 ;;
esac
[ -z "$MDFW" ] || args="$args --md-firmware $MDFW"

run_part() {
    d=$OUT/$name.$1.d
    rm -rf "$OUT/$name.$1.d/drive"
    mkdir -p "$d/drive" "$d/sd" "$d/home"
    cp -R "$build"/. "$d/drive"/
    echo "$1" > "$d/drive/PART.TXT"
    sd="$d/sd"
    [ -z "$MDFW" ] || cp -R "$R/tmp/sd"/. "$sd"/ # its own: the firmware writes there
    HOME="$d/home" SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy "$HATARI" --confirm-quit false \
        --tos "$tos" --machine $m --harddrive "$d/drive" --md-sd "$sd" \
        --sound off --fast-boot on --fast-forward on --run-vbls $vbls \
        $args --auto 'C:\ROTT.TOS' > "$OUT/$name.$1.log" 2>&1 &
    pid=$!
    while kill -0 $pid 2>/dev/null; do
        [ ! -f "$d/drive/DONE.TXT" ] || kill $pid 2>/dev/null
        sleep 0.3
    done
    wait $pid 2>/dev/null || true
    [ -f "$d/drive/DONE.TXT" ] || echo "part $1 did not finish: $(ls "$d/drive" | grep -c '^M[0-9]') screens"
}

for p in $parts; do
    run_part $p &
done
wait
python3 "$R/tools/bench/menubench.py" "$OUT/$name"
