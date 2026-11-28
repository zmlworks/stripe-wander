#!/bin/sh
# Wine screenshots of every mode and their checks.  Never run two Wine tests at once.
# Each paused shot is fitted to the exact bilinear model (tools/verify_wander.py): angle, phase, grey error.
set -eu
cd "$(dirname "$0")/.."
R="tools/rot_test.sh"
F="FullScreen=1 Speed=30"
$R rot-cw  "$F WidthA=10 WidthB=6 Rotate=1 RotateSpeed=2000" 5 10 6
$R rot-ccw "$F WidthA=10 WidthB=6 Rotate=1 RotateSpeed=2000 RotateClockwise=0" 5 10 6
$R rot-hard "$F WidthA=10 WidthB=6 Rotate=1 RotateSpeed=2000 AntiAlias=0" 5 10 6 --hard
$R rot-two "$F WidthA=10 WidthB=6 Rotate=1 RotateSpeed=1500 Mode=1 ColorA=41215 ColorB=9185280" 5 10 6 --colors FFA000 00288C
$R rot-wide "FullScreen=1 WidthA=60 WidthB=40 Speed=30 Rotate=1 RotateSpeed=1000" 5 60 40
$R rot-rnd "$F WidthA=10 WidthB=6 Rotate=0 RandomFlow=1 RandomRotation=1 RandomWander=1 RotationChange=500 WanderChange=500" 8 10 6
$R ang45 "$F Rotate=0 Angle=45 WidthA=25 WidthB=15" 4 25 15
$R ang90 "$F Rotate=0 Angle=90 WidthA=25 WidthB=15" 4 25 15
$R ang0 "$F Rotate=0 Angle=0 WidthA=25 WidthB=15" 4 25 15
$R ang135 "$F Rotate=0 Angle=135 WidthA=25 WidthB=15" 4 25 15
$R ang30aa-off "$F Rotate=0 Angle=30 WidthA=25 WidthB=15 AntiAlias=0" 4 25 15 --hard
