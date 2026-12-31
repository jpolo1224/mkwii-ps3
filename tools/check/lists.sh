#!/bin/bash
# lists.sh: the reader of the graphics commands (gx_front.cpp: parse) with what it remembers of display lists, against itself
# with nothing remembered, on made-up lists that change now and then: both have to hand over the same
cd "$(dirname "$0")/../.."; mkdir -p out/check; F=ps3/src/gx_front.cpp
{ sed -n '/^uint32_t bits(/,/^\/\/ Where the time of the slowest/p' $F; sed -n '/^inline bool joinable(/,/^uint32_t indices(/p' $F; sed -n '/^\/\/ Two registers in three/,/^volatile bool s_menu/p' $F | sed '$d'; } | sed 's/mkw_sink_/sink./g; s/gx_new_bp(w)/loadBp(w)/; s/gx_new_cp(/sink.load_cp(nullptr, /; s/gx_new_xf(head \& 0xFFFF, p + 5, count)/sink.load_xf(nullptr, uint16_t(head), (const uint32_t*)(p + 5), count)/' > out/check/lists.inc
clang++ -std=c++20 -O1 -g -w -o out/check/lists tools/check/lists.cpp && out/check/lists ${1:-3000}
