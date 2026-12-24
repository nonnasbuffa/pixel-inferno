#!/bin/bash
# plays the test app on a pretend iphone and takes pictures (on a mac, after: python3 tools/build_ios.py --test)
set -u; mkdir -p shots; APP="build_ios/test/Payload/pixel inferno.app"; ID=com.pixelinferno.game
python3 tools/test_server.py 8123 > /dev/null 2>&1 & SERVER=$!
DEV=$(xcrun simctl create test "${PHONE:-iPhone 16}") || exit 1; xcrun simctl bootstatus "$DEV" -b > /dev/null; xcrun simctl install "$DEV" "$APP" || exit 1
# taps: survival, new world, write its name (it writes "Fire Land"), start, fly, shoot, craft, close, menu, play with friends, name, save, open a lobby, back, save & quit, back, your avatar, sign in, email, send, code, sign in
export SIMCTL_CHILD_PIXEL_TAPS="7 .5 .618 .5 .618 .15;10 .5 .838 .5 .838 .15;13 .5 .382 .5 .382 .15;19 .593 .568 .593 .568 .15;26 .159 .794 .21 .794 2;30 .841 .794 .841 .69 4;36 .5675 .054 .5675 .054 .15;40 .888 .067 .888 .067 .15;43 .743 .054 .743 .054 .15;46 .5 .524 .5 .524 .15;49 .5 .387 .5 .387 .15;54 .5 .527 .5 .527 .15;57 .5 .431 .5 .431 .15;64 .5 .837 .5 .837 .15;67 .5 .627 .5 .627 .15;71 .347 .929 .347 .929 .15;74 .296 .678 .296 .678 .15;77 .785 .205 .785 .205 .15;80 .5 .407 .5 .407 .15;86 .5 .528 .5 .528 .15;90 .5 .41 .5 .41 .15;96 .5 .53 .5 .53 .15"
xcrun simctl launch --stdout="$PWD/shots/out.txt" --stderr="$PWD/shots/err.txt" "$DEV" $ID; T0=$(python3 -c 'import time;print(time.time())')
now(){ python3 -c "import time;print('%05.1f'%(time.time()-$T0))"; }
shot(){ xcrun simctl io "$DEV" screenshot --type=jpeg "shots/$1.jpg" > /dev/null 2>&1; }
while [ "$(now | cut -d. -f1 | sed 's/^0*//')" -lt 130 ] 2>/dev/null || [ "$(now | cut -d. -f1)" = 000 ]; do shot "$(now)"; sleep 1.5; done
DATA=$(xcrun simctl get_app_container "$DEV" $ID data); SAVES="$DATA/Library/Application Support/saves"
PID=$(xcrun simctl spawn "$DEV" launchctl list | grep $ID | cut -f1)
xcrun simctl launch "$DEV" com.apple.Preferences > /dev/null; sleep 4; shot away; ls -la "$SAVES" | tee shots/saves.txt
xcrun simctl launch "$DEV" $ID > /dev/null; sleep 4; shot back
echo "process before: $PID, after: $(xcrun simctl spawn "$DEV" launchctl list | grep $ID | cut -f1)" | tee shots/process.txt
xcrun simctl terminate "$DEV" $ID; unset SIMCTL_CHILD_PIXEL_TAPS; xcrun simctl launch "$DEV" $ID > /dev/null; sleep 9; shot again
curl -s http://127.0.0.1:8123/ctl | tee shots/server.txt; cp ~/Library/Logs/DiagnosticReports/pixelinferno* shots/ 2>/dev/null; kill $SERVER; xcrun simctl shutdown "$DEV"; true
