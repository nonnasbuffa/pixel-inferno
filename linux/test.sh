#!/bin/bash
# inside one linux distro (docker) with a screen from outside: installs what a player needs, then plays the game. linux/test.sh DISTRO
D=$1; export DEBIAN_FRONTEND=noninteractive LIBGL_ALWAYS_SOFTWARE=1; mkdir -p /out/$D
case $D in
  debian*|mint*) apt-get update -qq; C=libcurl4; apt-cache show libcurl4t64 > /dev/null 2>&1 && C=libcurl4t64; apt-get install -y -qq libgl1 libgl1-mesa-dri libx11-6 libxrandr2 libxinerama1 libxcursor1 libxi6 $C ca-certificates > /dev/null;;
  arch) pacman -Syu --noconfirm --needed libgl mesa libx11 libxrandr libxinerama libxcursor libxi curl > /dev/null;;
  gentoo) emerge-webrsync -q > /dev/null 2>&1; getuto > /dev/null 2>&1; echo 'FEATURES="getbinpkg -ipc-sandbox -network-sandbox -pid-sandbox -sandbox -usersandbox"' >> /etc/portage/make.conf; mkdir -p /etc/portage/package.use; echo '*/* X opengl llvm -wayland -vulkan' > /etc/portage/package.use/x; echo '*/* VIDEO_CARDS: -* llvmpipe softpipe swrast' >> /etc/portage/package.use/x; emerge -q --getbinpkg --noreplace --autounmask-write --autounmask-continue media-libs/libglvnd media-libs/mesa x11-libs/libX11 x11-libs/libXrandr x11-libs/libXinerama x11-libs/libXcursor x11-libs/libXi net-misc/curl 2>&1 | tail -40;;
esac
. /etc/os-release; echo "== $PRETTY_NAME, $(ldd --version 2>&1 | head -1)"; useradd -m player 2>/dev/null; cp -r /game /home/player/game; chown -R player /home/player; chmod 777 /out/$D
su player -s /bin/bash -c "export DISPLAY=$DISPLAY LIBGL_ALWAYS_SOFTWARE=1 HOME=/home/player; cd ~/game; ./test_net; ./'pixel inferno launcher' > /out/$D/log.txt 2>&1 & echo \$! > /tmp/pid"; touch /out/$D/started
for k in $(seq 110); do [ -f /out/$D/stop ] && break; ls /proc/*/comm 2>/dev/null | xargs cat 2>/dev/null | grep -i "pixel" | sort | uniq -c | tr '\n' ' ' > /out/$D/running.txt; sleep 1; done
cat /out/$D/log.txt | grep -iE "GL:|renderer|vendor|version|error|warn" | head; for p in /proc/[0-9]*; do grep -qi "^pixel" $p/comm 2>/dev/null && kill ${p#/proc/}; done; sleep 3; echo "saves at the end:"; ls /home/player/game/saves; true
