# pixel inferno

a pixel destruction game. burn everything.

- **survival**: the whole earth is your map. start with a lighter, collect things, craft 56 weapons, beat 8 bosses, visit 269 cities, build a rocket and fly to the other planets
- **sandbox: limitless**: the same earth, but everything is free
- **play with friends**: open a lobby and give your friends the code (up to 5 players)
- **profiles**: your character, play time, bosses and monsters. put your profile online and other players can find you
- **mods**: new weapons, colors and rules. a mod is one small text file. get mods from everybody on the [mods website](https://nonnasbuffa.github.io/pixel-inferno). [how to make a mod](mods/how%20to%20make%20a%20mod.md)
- **claim wand**: mark an area and nobody can burn what you built there
- windows, linux, android and iphone, with the same account

## download

everything is on the [releases page](https://github.com/nonnasbuffa/pixel-inferno/releases/latest).

- **windows**: `pixel-inferno-windows.zip`. unpack it and start `pixel inferno launcher.exe` (or `pixel inferno.exe` for only the game). keep `raylib.dll` next to it. in the launcher you can also play older versions and turn your mods on and off
- **linux** (64 bit; mint, debian, arch, gentoo and others): `pixel-inferno-linux.tar.gz`. unpack it in your home folder and start `pixel inferno launcher`. if it doesn't start, `read me.txt` says which packages you need
- **android**: `pixel-inferno.apk`, android 8 or newer
- **iphone**: `pixel-inferno.ipa`, install it with a program like sideloadly. ios 14 or newer

## build it yourself

- windows: `build.bat` (needs w64devkit, or visual studio with c++)
- linux: `bash build.sh` (the first lines say which packages you need)
- android: `python tools/build_android.py`
- iphone: `python3 tools/build_ios.py` on a mac. github does this after every push

made with [raylib](https://www.raylib.com). the letters are fredoka and rubik mono one (open font license).
