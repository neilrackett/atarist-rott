#!/bin/sh
# tools/bench/walk.sh NAME MACHINE BUILDDIR [LEVEL [FIRST LAST]]
#
# Times the native renderer (no Accelerator) over the logic check's
# scripted walk, where bench.sh turns on the spot at the start of E1L1: that
# spot shows 16 rows of floor a frame, and in play floors and ceilings are
# often the most expensive thing drawn. The build is an ATARI_LOGIC_CHECK=4
# game linked with symbols:
#   stcmd make -f tools/bench/prof.mk st ATARI_LOGIC_CHECK=4 BUILDDIR=build/walk OBJDIR=obj/walk
# Its clock is virtual, so frames FIRST to LAST (26 to 58) are the same
# pictures and the same game logic in every build. LEVEL is 1 to 8 of the
# first episode (1; 4 is indoors, with a ceiling). Prints the time a frame
# and where it went (agg.py), from OUT/NAME.log.
#
# With CHECK=1 it hashes instead of timing, up to frame LAST: LOGIC.TXT and
# RENDER.TXT in OUT/NAME.d/drive, for cmp and rawdiff.py, on levels that
# check.sh does not play.
#
# CONFIG=FILE is the config.rot to run with. MACHINE: as bench.sh's, or st (an
# ST at 8MHz, TOS 1.04).
set -e
name=$1; mach=$2; build=$3; level=${4:-1}; first=${5:-26}; last=${6:-58}
R=$(cd "$(dirname "$0")/../.." && pwd)
OUT=${OUT:-$R/tmp/bench}
TOSDIR=${TOSDIR:-$R/../atarist-reminiscence/tmp/tos}
HATARI=${HATARI:-$HOME/.cache/emumd/hatari-fork/build/src/hatari}
case $mach in
tt) m=tt; tos="$TOSDIR/TOS 3.06 - UK.rom"; args="--cpuclock 32 --data-cache on" ;;
ttr) m=tt; tos="$TOSDIR/TOS 3.06 - UK.rom"; args="--cpuclock 32 --data-cache on --memsize 2 --ttram 4 --addr24 off" ;;
falcon) m=falcon; tos="$TOSDIR/TOS 4.04 - UK.img"; args="--cpuclock 16 --monitor vga" ;;
mste) m=megaste; tos="$TOSDIR/TOS 2.06 - UK - Original.IMG"; args="--cpuclock 16" ;;
st) m=st; tos="$TOSDIR/TOS 1.04 - UK.img"; args="--cpuclock 8" ;;
st8) m=ste; tos="$TOSDIR/TOS 1.62 - UK.img"; args="--cpuclock 8" ;;
*) echo "machine?"; exit 1 ;;
esac
d=$OUT/$name.d
mkdir -p "$d/drive" "$d/sd" "$d/home"
cp -R "$build"/. "$d/drive"/
rm -f "$d/drive/LOGIC.TXT" "$d/drive/RENDER.TXT" "$d/drive/NOHASH.TXT" "$d/drive"/REND*.RAW
[ -z "$CONFIG" ] || cp "$CONFIG" "$d/drive/config.rot"
printf '%s' "$level" > "$d/drive/LEVEL.TXT"
cat > "$d/start.ini" <<INI
b VBL = 500 :once :trace :file $d/b0.ini
INI
if [ -n "$CHECK" ]; then
    cat > "$d/b0.ini" <<INI
symbols prg
b ( _atari_check_frame ).l = $last :once :trace :file $d/b2.ini
INI
    echo quit > "$d/b2.ini"
else
    echo 1 > "$d/drive/NOHASH.TXT"
    cat > "$d/b0.ini" <<INI
symbols prg
b ( _atari_check_frame ).l = $first :once :trace :file $d/b1.ini
INI
    cat > "$d/b1.ini" <<INI
profile on
b ( _atari_check_frame ).l = $last :once :trace :file $d/b2.ini
INI
    cat > "$d/b2.ini" <<INI
profile stats
profile cycles 20000
profile symbols 3000
profile callers
quit
INI
fi
HOME="$d/home" SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy "$HATARI" --confirm-quit false \
    --tos "$tos" --machine $m --harddrive "$d/drive" --md-sd "$d/sd" \
    --sound off --fast-boot on --fast-forward on --run-vbls ${VBLS:-60000} \
    --memsize 4 --cpu-exact on $args --auto 'C:\ROTT.TOS' \
    --parse "$d/start.ini" > "$OUT/$name.log" 2>&1 || true
if [ -n "$CHECK" ]; then
    echo "$name: $(wc -l < "$d/drive/LOGIC.TXT") logic lines, $(wc -l < "$d/drive/RENDER.TXT") render lines"
else
    python3 "$R/tools/bench/agg.py" "$OUT/$name.log" "$build/ROTT.nm" $((last - first))
fi
