#!/bin/sh
# TETRA receive from the tap to the screen's data: three made-up cells on a band (tests/tetra_gen.c), a carrier that is
# no TETRA, what a cell says, nothing transmitted while it is open, and the receiver back afterwards
set -u
sim=${SIM:-build/sim}; gen=${GEN:-build/tetra_gen}
tmp=$(mktemp -d "${TMPDIR:-/tmp}/tetra.XXXXXX") || exit 1
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
fails=0; count=0
"$gen" "$tmp/a" 901 9999 17 4242 904 3 1 0.5 && "$gen" "$tmp/b" 901 1234 5 77 995 3 0 0.5 && "$gen" "$tmp/c" 901 641 1 100 1141 0 0 2.0 && "$gen" "$tmp/s" 901 77 9 321 1045 1 1 0.5 s || exit 1
export SIM_TETRA="422612500=$tmp/a,424887500=$tmp/b,428525000=$tmp/c,426131250=$tmp/s"
ON='st:0,422612500,-71 st:1,424887500,-88 st:2,428525000,-97 st:3,425500000,-80 open:253'
keep() { SIM_FLASH="$tmp/no-flash.bin" SIM_POKE="${2:-}" SIM_DUMP=x246,x249,x250,x251,x252,x253 "$sim" "t:100 $1" "$tmp/screen.rgb565" | tr '\n' ' '; }
run() { SIM_FLASH="$tmp/no-flash.bin" SIM_POKE="${2:-}" "$sim" "t:100 $1" "$tmp/screen.rgb565" | tr -d '\n'; }
check() {
  count=$((count+1))
  if [ "$2" = "$3" ]; then printf 'ok   %s\n' "$1"
  else printf 'FAIL %s\n  got:  %s\n  want: %s\n' "$1" "$2" "$3"; fails=$((fails+1)); fi
}
A='422612500 901-9999 la4242 cc17 -71 enc'; B='424887500 901-1234 la77 cc5 -88'; C='428525000 901-641 la100 cc1 -97'
check 'the band: three cells, the strongest first' "$(run "vfo:422612500 $ON t:75000 tetra")" "scan 3 / $A / $B / $C|"
check 'OK on the second: stays on it' "$(run "vfo:422612500 $ON t:75000 down ok t:6000 tetra")" "scan 0 / $A / $B / $C on 424887500 901-1234 q100|"
check 'key 0: the VFO frequency' "$(run "vfo:422612500 $ON t:100 0 t:6000 tetra")" 'scan 0 on 422612500 901-9999 q100|'
check 'a carrier with sync bursts only: its area and quality too' "$(run "vfo:426131250 $ON t:100 0 t:6000 tetra")" 'scan 0 on 426131250 901-77 q100|'
check 'a carrier without TETRA' "$(run "vfo:425500000 $ON t:100 0 t:6000 tetra")" 'scan 0 on 425500000 nothing|'
# 422612500 = 0x19308E14 (bytes 20 142 48 25), 0x7F the mark, band 4 + 1
K='x246=5,x249=127,x250=20,x251=142,x252=48,x253=25'
check 'from a DMR frequency (439): 420-430 is searched' "$(run "vfo:439500000 $ON t:75000 tetra rfhz")" "scan 3 / $A / $B / $C|439500000 0 0|"
check 'a frequency typed on the list' "$(run "vfo:439500000 $ON t:300 4 2 2 6 1 2 5 ok t:6000 tetra")" 'scan 0 on 422612500 901-9999 q100|'
check 'typed on a cell, with the point' "$(run "vfo:422612500 $ON t:300 0 t:3000 4 2 4 * 8 8 7 5 ok t:6000 tetra")" 'scan 0 on 424887500 901-1234 q100|'
check 'out of range: not taken, Back leaves the typing' "$(run "vfo:422612500 $ON t:300 1 4 5 ok t:300 back back back t:300 tetra" | cut -c1-6)" 'scan 1'
check 'a cell heard is kept' "$(keep "vfo:439500000 $ON t:300 4 2 2 6 1 2 5 ok t:3000")" "$(echo "$K" | tr ',' ' ') "
check 'a frequency without TETRA is not' "$(keep "vfo:439500000 $ON t:300 4 2 5 5 ok t:9000")" 'x246=0 x249=0 x250=0 x251=0 x252=0 x253=0 '
check 'opens on the cell kept' "$(run "vfo:439500000 $ON t:6000 tetra" "$K")" 'scan 0 on 422612500 901-9999 q100|'
check 'Back, then a new search' "$(run "vfo:439500000 $ON t:3000 back * t:75000 tetra" "$K")" "scan 3 / $A / $B / $C|"
check 'band key: 430-440 next, and kept' "$(keep "vfo:439500000 $ON t:300 back # t:300" "$K")" 'x246=11 x249=127 x250=20 x251=142 x252=48 x253=25 '
check 'PTT refused while open, back to normal after' \
 "$(run "vfo:422612500 $ON t:1000 PTT rfhz PTTUP back tetra rfhz open:-1 t:500 PTT rfhz")" \
 '422612500 0 0|off|422612500 0 0|422612500 0 1|'
check 'left for the home screen: the receiver back' "$(run "vfo:422612500 $ON t:1000 open:-1 t:20 tetra")" 'off|'
printf '%d of %d TETRA checks passed\n' $((count-fails)) "$count"
[ "$fails" = 0 ]
