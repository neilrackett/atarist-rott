#!/bin/sh
# tools/bench/rowtest.sh: builds tools/bench/rowtest.c with rott/atari_col.S
# and the row arithmetic out of rott/rt_floor.c, and runs it on Hatari's TT
# and an 8MHz STE; prints each ROWTEST.TXT.
set -e
R=$(cd "$(dirname "$0")/../.." && pwd)
cd "$R"
OUT=${OUT:-$R/tmp/bench}
TOSDIR=${TOSDIR:-$R/../atarist-reminiscence/tmp/tos}
HATARI=${HATARI:-$HOME/.cache/emumd/hatari-fork/build/src/hatari}
mkdir -p build/rowtest
sed -n '/^static __inline__ unsigned int RowMul/,/^\/\* On a 68020/p' rott/rt_floor.c |
    sed '$d' > build/rowtest/rowmath.h
STCMD_NO_TTY=1 STCMD_QUIET=1 stcmd m68k-atari-mint-gcc -std=gnu99 -O2 -m68000 \
    -Ibuild/rowtest -o build/rowtest/ROWTEST.TOS tools/bench/rowtest.c rott/atari_col.S
for m in tt ste; do
    (
    d=$OUT/rowtest_$m.d
    rm -rf "$d"; mkdir -p "$d/drive" "$d/home"
    cp build/rowtest/ROWTEST.TOS "$d/drive/"
    case $m in
    tt) a="--machine tt --cpuclock 32"; tos="$TOSDIR/TOS 3.06 - UK.rom" ;;
    ste) a="--machine ste --cpuclock 8"; tos="$TOSDIR/TOS 1.62 - UK.img" ;;
    esac
    HOME="$d/home" SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy "$HATARI" --confirm-quit false \
        --tos "$tos" $a --harddrive "$d/drive" --sound off --fast-boot on --fast-forward on \
        --run-vbls ${VBLS:-20000} --memsize 4 --auto 'C:\ROWTEST.TOS' > "$OUT/rowtest_$m.log" 2>&1 || true
    echo "$m: $(cat "$d/drive/ROWTEST.TXT" 2>/dev/null || echo 'no ROWTEST.TXT')"
    ) &
done
wait
