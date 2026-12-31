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
run() { SIM_FLASH="$tmp/no-flash.bin" "$sim" "t:100 $1" "$tmp/screen.rgb565" | tr -d '\n'; }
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
check 'PTT refused while open, back to normal after' \
 "$(run "vfo:422612500 $ON t:1000 PTT rfhz PTTUP back tetra rfhz open:-1 t:500 PTT rfhz")" \
 '422612500 0 0|off|422612500 0 0|422612500 0 1|'
check 'left for the home screen: the receiver back' "$(run "vfo:422612500 $ON t:1000 open:-1 t:20 tetra")" 'off|'
printf '%d of %d TETRA checks passed\n' $((count-fails)) "$count"
[ "$fails" = 0 ]
