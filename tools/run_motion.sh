#!/bin/sh
# Flow speed (perpendicular to the stripes, any angle, either direction, with the pivot wandering) and rotation speed,
# measured from timed Wine screenshots.  Never run two Wine tests at once.
set -eu
cd "$(dirname "$0")/.."
M="tools/motion_test.sh"
C="python3 tools/motion_check.py"
run() {   # NAME OPTS N INTERVAL WA WB SPEED ANGLE
  echo "$1: $2"
  $M "$1" "FullScreen=1 $2" $3 $4 $5 $6 > /tmp/fits.txt
  $C "$1" $5 $6 $7 $8 < /tmp/fits.txt
}
run flow-0    "Rotate=0 Angle=0 Speed=8 WidthA=25 WidthB=15" 4 1.5 25 15 8 0
run flow-45   "Rotate=0 Angle=45 Speed=8 WidthA=25 WidthB=15" 4 1.5 25 15 8 45
run flow-30-opp "Rotate=0 Angle=30 Speed=8 Direction=1 WidthA=25 WidthB=15" 4 1.5 25 15 -8 30
run flow-wander "Rotate=0 Angle=30 Speed=8 WidthA=25 WidthB=15 RandomWander=1 WanderRange=100 WanderChange=500" 4 1.5 25 15 8 30
run rot-cw    "Rotate=1 RotateSpeed=2000 Speed=8 WidthA=25 WidthB=15" 4 1 25 15 -20 -
run rot-ccw   "Rotate=1 RotateSpeed=2000 RotateClockwise=0 Speed=8 WidthA=25 WidthB=15" 4 1 25 15 20 -
run rot-5deg  "Rotate=1 RotateSpeed=500 Speed=8 WidthA=25 WidthB=15" 4 3 25 15 -5 -
