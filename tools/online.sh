#!/bin/bash
# online.sh <folder>: the part that gets a file from the internet (online/), for link.sh's ONLINE=<folder>/o; curl and Mbed TLS come from the toolkit
cd "$(dirname "$0")/.."; set -e; R=$PWD; O=$1; mkdir -p "$O/o" "$O/lib"
for f in curl mbedtls mbedx509 mbedcrypto; do cp "$PS3DEV/portlibs/ppu/lib/lib$f.a" "$O/lib/"; done
for f in online/*.cpp; do o=$O/o/$(basename $f).o; "$PS3DEV/ppu/bin/ppu-g++" -std=gnu++20 -O2 -w -mcpu=cell -fno-strict-aliasing -ffunction-sections -fdata-sections -DNDEBUG -D__PS3__ -fmacro-prefix-map=$R/= -I$PSL1GHT/ppu/include -I$PS3DEV/ppu/include -I$PS3DEV/portlibs/ppu/include -include $R/online/ps3.h -c $f -o $o; done; ls "$O/o"
