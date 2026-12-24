#!/bin/bash
# builds pixel inferno and the launcher on linux (x86_64). what you need first:
#   debian / mint:  sudo apt install g++ make git libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libgl1-mesa-dev
#   arch:           sudo pacman -S --needed gcc make git libx11 libxrandr libxinerama libxcursor libxi mesa
#   gentoo:         sudo emerge --noreplace dev-vcs/git x11-libs/libX11 x11-libs/libXrandr x11-libs/libXinerama x11-libs/libXcursor x11-libs/libXi media-libs/mesa
set -e; cd "$(dirname "$0")"; mkdir -p build; R=build/raylib_src
[ -d $R ] || git clone -q --depth 1 -b 5.5 https://github.com/raysan5/raylib.git $R
[ -f $R/src/libraylib.a ] || make -s -C $R/src -j"$(nproc)" PLATFORM=PLATFORM_DESKTOP RAYLIB_LIBTYPE=STATIC
F="-O2 -std=c++17 -w -Iraylib/include"; L="$R/src/libraylib.a -static-libstdc++ -static-libgcc -lpthread -ldl -lm -lrt -s"
g++ $F src/main.cpp src/net_linux.cpp -o "pixel inferno" $L & A=$!
g++ $F launcher/launcher.cpp launcher/get_linux.cpp src/net_linux.cpp -o "pixel inferno launcher" $L; wait $A
echo "built: pixel inferno and pixel inferno launcher"
