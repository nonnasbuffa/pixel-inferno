#!/bin/bash
# plays the test app on a pretend iphone and takes pictures (on a mac, after: python3 tools/build_ios.py --test)
set -u; mkdir -p shots; APP="build_ios/test/Payload/pixel inferno.app"; ID=com.pixelinferno.game
python3 tools/test_server.py 8123 > /dev/null 2>&1 & SERVER=$!
DEV=$(xcrun simctl create test "${PHONE:-iPhone 16}") || exit 1; xcrun simctl bootstatus "$DEV" -b > /dev/null; xcrun simctl install "$DEV" "$APP" || exit 1
#          survival           new world          fly                     shoot                   craft                close                menu                 save & quit       back                 sign in              email             send              code              sign in
export SIMCTL_CHILD_PIXEL_TAPS="7 .5 .618 .5 .618 .15;10 .5 .838 .5 .838 .15;17 .159 .794 .21 .794 2;21 .841 .794 .841 .69 4;27 .5675 .054 .5675 .054 .15;31 .888 .067 .888 .067 .15;34 .743 .054 .743 .054 .15;37 .5 .571 .5 .571 .15;41 .347 .929 .347 .929 .15;44 .925 .953 .925 .953 .15;47 .5 .407 .5 .407 .15;53 .5 .528 .5 .528 .15;57 .5 .41 .5 .41 .15;63 .5 .53 .5 .53 .15"
xcrun simctl launch --stdout="$PWD/shots/out.txt" --stderr="$PWD/shots/err.txt" "$DEV" $ID; T0=$(python3 -c 'import time;print(time.time())')
now(){ python3 -c "import time;print('%05.1f'%(time.time()-$T0))"; }
shot(){ xcrun simctl io "$DEV" screenshot --type=jpeg "shots/$1.jpg" > /dev/null 2>&1; }
while [ "$(now | cut -d. -f1 | sed 's/^0*//')" -lt 100 ] 2>/dev/null || [ "$(now | cut -d. -f1)" = 000 ]; do shot "$(now)"; sleep 1.5; done
DATA=$(xcrun simctl get_app_container "$DEV" $ID data); SAVES="$DATA/Library/Application Support/saves"
PID=$(xcrun simctl spawn "$DEV" launchctl list | grep $ID | cut -f1)
xcrun simctl launch "$DEV" com.apple.Preferences > /dev/null; sleep 4; shot away; ls -la "$SAVES" | tee shots/saves.txt
xcrun simctl launch "$DEV" $ID > /dev/null; sleep 4; shot back
echo "process before: $PID, after: $(xcrun simctl spawn "$DEV" launchctl list | grep $ID | cut -f1)" | tee shots/process.txt
xcrun simctl terminate "$DEV" $ID; unset SIMCTL_CHILD_PIXEL_TAPS; xcrun simctl launch "$DEV" $ID > /dev/null; sleep 9; shot again
curl -s http://127.0.0.1:8123/ctl | tee shots/server.txt; cp ~/Library/Logs/DiagnosticReports/pixelinferno* shots/ 2>/dev/null; kill $SERVER; xcrun simctl shutdown "$DEV"; true
