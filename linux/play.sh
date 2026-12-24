#!/bin/bash
# on a github computer: a pretend screen, one distro in docker, and a pretend player who clicks. linux/play.sh DISTRO IMAGE
D=$1; sudo apt-get update -qq; sudo apt-get install -y -qq xvfb xdotool imagemagick x11-utils openbox > /dev/null 2>&1; mkdir -p game out; tar -xzf pixel-inferno-linux.tar.gz; cp -r "pixel inferno/." game/; cp test_net game/; chmod +x game/test_net
Xvfb :7 -screen 0 1280x720x24 +extension GLX -ac & export DISPLAY=:7; sleep 2; openbox & sleep 1; chmod 777 out
docker run --rm --name play -e DISPLAY=:7 -v /tmp/.X11-unix:/tmp/.X11-unix -v "$PWD/game:/game:ro" -v "$PWD/linux:/linux:ro" -v "$PWD/out:/out" --shm-size 1g $2 bash /linux/test.sh $D > out/text.txt 2>&1 &
O=out/$D; for k in $(seq 1500); do [ -f $O/started ] && break; sleep 1; kill -0 $! 2>/dev/null || break; done; sleep 9
shot(){ import -window root "$O/$1.png"; sudo cp $O/running.txt $O/run_$1.txt 2>/dev/null; echo "$1: $(cat $O/running.txt)"; }; W=$(xdotool search --name "pixel inferno launcher" | tail -1); eval "$(xdotool getwindowgeometry --shell $W)"; echo "launcher window $X $Y $WIDTH $HEIGHT"; shot launcher
press(){ xdotool mousemove $1 $2; sleep 0.8; xdotool mousedown 1; sleep 0.6; xdotool mouseup 1; }   # slowly: the pretend screen only makes a few pictures per second
xdotool mousemove $((X + WIDTH*27/100)) $((Y + $(cat linux/playy.txt))); sleep 1; shot hover; press $((X + WIDTH*27/100)) $((Y + $(cat linux/playy.txt))); sleep 15; shot menu
press 640 435; sleep 3; shot worlds; press 640 617; sleep 3; shot name; xdotool keydown Return; sleep 0.6; xdotool keyup Return; sleep 12; shot world; xdotool mousemove 800 300; xdotool mousedown 1; sleep 5; shot fire; xdotool mouseup 1; touch $O/stop 2>/dev/null || sudo touch $O/stop; wait %3 2>/dev/null; sleep 6; cat out/text.txt; grep -q "all good" out/text.txt && grep -q "pixel inferno " $O/run_world.txt && ! grep -q "pixel inferno l" $O/run_world.txt
