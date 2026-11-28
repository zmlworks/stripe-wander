#!/bin/sh
# Grab N shots INTERVAL seconds apart (with time stamps) and fit every one: the flow speed and rotation speed
# are read from how angle and phase change (NOFIT=1: only grab).   tools/motion_test.sh NAME "Key=Val ..." N INTERVAL WA WB
set -eu
cd "$(dirname "$0")/.."
ROOT=$(pwd)
WINE=${WINE:-/home/box/tools/wine-11.22-amd64-wow64/bin/wine}
export WINEPREFIX=${WINEPREFIX:-$HOME/.wine-st} WINEDEBUG=-all
name=$1 opts=$2 n=$3 iv=$4 wa=$5 wb=$6
mkdir -p shots build/run
cp build/StripeWander.exe build/run/
arg=
{ echo "[Wander]"; for kv in $opts; do case $kv in FullScreen=1) arg=/full;; Windowed=1) arg=/window;; *) echo "$kv";; esac; done; } > build/run/StripeWander.ini
cd build/run
rm -f $ROOT/shots/$name.times
timeout 120 xvfb-run -a -s "-screen 0 1280x720x24" sh -c "
  xfwm4 --compositor=off --sm-client-disable >/dev/null 2>&1 &
  sleep 2
  $WINE StripeWander.exe $arg &
  sleep 4
  i=0
  while [ \$i -lt $n ]; do
    a=\$(date +%s.%N)
    ffmpeg -loglevel error -y -f x11grab -video_size 1280x720 -i \$DISPLAY -frames:v 1 -update 1 $ROOT/shots/$name-\$i.png
    b=\$(date +%s.%N)
    echo \"\$a \$b\" >> $ROOT/shots/$name.times
    i=\$((i + 1)); sleep $iv
  done
  ${WINE%wine}wineserver -k; true"
cd ../..
[ -n "${NOFIT:-}" ] && exit 0
i=0
while [ $i -lt $n ]; do
  python3 tools/verify_wander.py shots/$name-$i.png $wa $wb | sed 's/^shots\///'
  i=$((i + 1))
done
