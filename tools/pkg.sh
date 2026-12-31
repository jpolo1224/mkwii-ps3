#!/bin/bash
# pkg.sh: makes out/<name>.pkg from the linked program. Runs only on the machine that has the game (see package.py).
# Needs PSL1GHT's tools/geohot/include/{keys,oddkeys}.h in tools-local/sign.
set -euo pipefail
R=$(cd "$(dirname "$0")/.." && pwd); B=$R/tools-local/ppu/bin/powerpc64-ps3-elf; D=$R/build/pkg; ID=UP0001-BTSTPS401_00-0000000000000000
NAME=mtest; TITLE=mtest; [ ! -f "$R/mods/name.txt" ] || IFS='|' read -r NAME TITLE < "$R/mods/name.txt"  # the package's and the repository's, and what the console shows
[ -d "$D" ] && mv "$D" "$(mktemp -d "${TMPDIR:-/tmp}/pkg-old.XXXXXX")/"
mkdir -p "$D/USRDIR"
"$B-strip" -o "$R/build/stripped.elf" "$R/out/EBOOT.BIN"
printf '\x66' | dd of="$R/build/stripped.elf" bs=1 seek=7 conv=notrunc 2>/dev/null # strip forgets which system it is for
for f in ICON0.PNG PIC1.PNG; do [ ! -f "$R/art/$f" ] || cp "$R/art/$f" "$D/"; done
python3 -I "$R/tools/sfo.py" "$D/PARAM.SFO" BTSTPS401 "$TITLE"
cp "$R/out/spu/vtx_spu.elf" "$R/out/spu/sound_spu.elf" "$D/USRDIR/"
# the packs: a program for each (out/packs/<name>.elf, from tools/link.sh with PACK=1), the list of its files, and the names to choose from
if [ -f "$R/mods/versions.txt" ]; then
  cp "$R/mods/versions.txt" "$D/USRDIR/"
  for f in "$R"/mods/art/[0-9].png; do [ ! -f "$f" ] || python3 -I "$R/tools/card.py" "$f" "$D/USRDIR/card$(basename "$f" .png).bin"; done  # their pictures in the start menu
  tail -n +2 "$R/mods/versions.txt" | while IFS='|' read -r self list _; do
    cp "$R/mods/$list" "$R/mods/${self%.self}.map" "$D/USRDIR/"; "$B-strip" -o "$R/build/pack.elf" "$R/out/packs/${self%.self}.elf"; printf '\x66' | dd of="$R/build/pack.elf" bs=1 seek=7 conv=notrunc 2>/dev/null
    python3 -I "$R/tools/package.py" sign "$R/build/pack.elf" "$R/tools-local/sign" "$D/USRDIR/$self"
  done
fi
# what getting a pack from the internet needs (out/net/ship): the certificates
[ ! -d "$R/out/net/ship" ] || (cd "$R/out/net/ship" && for f in Sys/ca.pem; do mkdir -p "$D/USRDIR/net/$(dirname "$f")"; cp "$f" "$D/USRDIR/net/$f"; done)
part() { printf '\n\n======== %s ========\n\n' "$1"; cat "$2"; }
{ echo "$TITLE for PlayStation 3."
  part "This port, and the renderer of mkwps3 by rooklz (GPL-3.0)" "$R/LICENSE"
  part "The renderer's notices" "$R/ps3/gx/THIRD-PARTY-NOTICES.md"
  part "PS3 compatibility code" "$R/ps3/compat/LICENSE"
  part "Roboto, the letters of the settings (Apache License 2.0)" "$R/ps3/licenses/Roboto.txt"
  part "The controller in the menus" "$R/ps3/licenses/controller.txt"
  part "PSL1GHT and its RSX library" "$R/ps3/gx/src/librsx/LICENSE"
  [ ! -f "$R/out/net/ship/licences.txt" ] || cat "$R/out/net/ship/licences.txt"; } > "$D/USRDIR/licenses.txt"
# nothing from the disc may ever ship as a file
if find "$D" -type f | sed "s|^$D/||" | grep -vxE 'ICON0.PNG|PIC1.PNG|PARAM.SFO|USRDIR/(vtx_spu.elf|sound_spu.elf|licenses.txt|versions.txt|card[0-9].bin|pack[0-9].(self|txt|map)|net/Sys/ca.pem)'; then echo "a file that doesn't belong in the package"; exit 1; fi
python3 -I "$R/tools/package.py" "$R/build/stripped.elf" "$D" "$ID" "$R/tools-local/sign" "$R/out/$NAME.pkg"
python3 -I "$R/tools/package.py" read "$R/out/$NAME.pkg" "$R/tools-local/sign"
md5 "$R/out/$NAME.pkg"
