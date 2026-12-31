#!/bin/bash
# game_object.sh <disc> [hle.bin]: the game's code from your own disc as an object file for the linker. Stays on this computer.
set -e
R=$(cd "$(dirname "$0")/.." && pwd); W=${WORK:-$R/out}; O=$W/game; mkdir -p "$O"
# Always from what was committed last, which is what the rest was built from: a file that is being worked on makes code that
# does not fit the rest. TREE=1 takes the files as they are.
S=$R/out/from; X=$S/out/liftx; if [ -n "$TREE" ]; then X=$W/liftx; LIFTX=$X sh "$R/tools/lift/build.sh"
else rm -rf "$S"; mkdir -p "$S/out/lift"; git -C "$R" archive HEAD tools ps3 | tar x -C "$S"; clang++ -std=c++17 -O2 -ffp-contract=off -w -o "$X" "$S"/tools/lift/{lift,codes,order,main}.cpp "$S/ps3/src/game_image.cpp"; fi
"$X" "$1" "$O" $2 $3
cat > "$O/game.s" <<S
    .section ".text.game","ax"
    .align 7
    .globl ps3_game_code
ps3_game_code:
    .incbin "$O/code.bin"
    .section ".rodata.game","a"
    .align 4
    .globl ps3_game_tables
ps3_game_tables:
    .incbin "$O/tables.bin"
    .section ".data.game","aw"
    .align 3
    .globl ps3_game_calls
ps3_game_calls:                      /* filled by tools/finish.py */
    .space $(python3 -I -c "import struct,sys; print(8*struct.unpack('>3I',open(sys.argv[1],'rb').read(12))[2]+8)" "$O/tables.bin")
S
"$R"/tools-local/ppu/bin/powerpc64-ps3-elf-as -mcell -a64 -o "$O/game.o" "$O/game.s"
"$R"/tools-local/ppu/bin/powerpc64-ps3-elf-size "$O/game.o"
