#!/bin/bash
# estimate.sh <folder with powerpc64-ps3-elf-as>: estimate.S as words for the converter (estimate.inc), which then needs no assembler
cd "$(dirname "$0")"; T=$(mktemp -d); "$1/powerpc64-ps3-elf-as" -a64 -mregnames -mcell -o $T/o estimate.S || exit 1
"$1/powerpc64-ps3-elf-objcopy" -O binary -j .text $T/o $T/b; "$1/powerpc64-ps3-elf-nm" $T/o > $T/n
python3 -I - $T <<'P' > estimate.inc
import struct, sys
t = sys.argv[1]; b = open(t + '/b', 'rb').read(); n = {l.split()[2]: int(l.split()[0], 16) for l in open(t + '/n')}
print('// made of estimate.S by estimate.sh')
for x in ('factor', 'res', 'root'): print('static const uint32_t ESTIMATE_%s_CODE[] = {%s};' % (x.upper(), ', '.join('0x%08Xu' % w for w in struct.unpack('>%dI' % ((n[x + '_end'] - n[x]) // 4), b[n[x]:n[x + '_end']]))))
P
rm -r $T
