# how to make a mod

a mod is one text file. you don't need to know how to code.

1. open "mods" in the game or in the launcher and click "open the mods folder"
2. make a text file there, for example `my first mod.txt` (you can use notepad)
3. write in it what you want to change, and save it
4. look at "mods" in the game again: your mod is there and it is on. after a change, turn it off and on again

a name can have a-z, 0-9, spaces, - and _.

if something is wrong in your file, the mods page tells you what.

## an example

```
name = my first mod
by = me
about = a lighter that is very strong
version = 1

[weapon]
of = lighter
power = x10
```

everything after a `#` is a note for yourself.

numbers: `power = 500` means 500. `x2` means two times more than normal. `x0.5` means half. `+10` and `-10` also work.

colors: `color = 255 0 0` is red, green and blue from 0 to 255. `#ff0000` also works.

## what you can write

**[weapon]** changes a weapon. `of` = its name.
`power range size spread life rate heat push swirl recoil shake bright wait tier color fire about price forge`

- `heat` = how many seconds until it is too hot
- `wait` = seconds between two shots (only for weapons that shoot single things)
- `tier` = what it can burn: 0 wood, 1 rock, 2 stone, 3 metal, 4 everything
- `price = wood 100, stone 50`
- `forge = yes` = you need a forge to craft it

**[new weapon]** makes a new weapon. `name` = its name, `like` = the weapon that it is a copy of. then change what you want, like in [weapon]. all mods together can have 8 new weapons.

**[material]** changes a pixel. `of` = its name (grass, leaves, wood, rock, stone, sand, ice, gold ...).
`color strong burns tier`

**[ground]** changes the color of the ground. `of` = one of these:
deep sea, sea, shallow sea, beach, grass, savanna, steppe, tundra, flowers, autumn, heath, swamp, road, snow, ice, desert, cave

**[fire]** changes the colors of a fire. `of` = one of these: orange, blue, pink, green, sakura, purple, ice, gold.
`dark middle bright` are three colors. for a weapon you can also use `fire = rainbow`.

**[character]** changes how a character looks. `of` = its name (smiley, flamey, wizard ...).
`name color shine shadow line face`

**[rules]** changes the game:
`speed health loot reach light swim monsters heat draw`

- `loot = 2` = two times more loot
- `monsters = 0` = monsters don't hurt
- `heat = 0` = weapons never get too hot
- `draw = 1` = you can draw your own character (version 1.6 and newer)

## good to know

- a mod can only change words and numbers. it can't run programs, so mods are safe
- you keep your worlds when you turn a mod off. weapons from a mod come back when you turn it on again
- when you play with friends, everybody uses their own mods

## share your mod

give your file to a friend: they drag it into their `mods` folder. or share it with everybody: https://nonnasbuffa.github.io/pixel-inferno (somebody looks at every mod before it is online).
