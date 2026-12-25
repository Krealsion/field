# The Field

Foes come in waves and want to get into your keep. You hire recruits, send them where the foes come by, make them better with
what the fallen pay, and hold as many waves as you can. Each wave held is a star, and stars buy research that every run after
begins with.

![A run on The Keep: recruits among their buildings, knights at the east gate, and spikes before it](pictures/field.png)

Five maps, from a single path to a wide land with rivers. Six kinds of enemy, each with its own fifteen waves and its boss, and
endless ones after that. Six kinds of recruit, each with a tree of upgrades in which one way closes another. Buildings, a forge,
and spells.

## Play it

It runs in [WeaverOS](https://github.com/Krealsion/WeaverOS), on Windows and on Linux. In WeaverOS's list of applications,
choose The Field and say yes. Or get `field.zip` from the [releases](https://github.com/Krealsion/field/releases), and type this in
WeaverOS's terminal, with the place where you saved it:

```text
take "C:\Users\you\Downloads\field.zip"
```

It is **boxed**: it has its window and what it keeps, and can read none of your files, reach no network and start no program.
`close field` closes it, `launch field` opens it where you left it, and `drop field` takes it out.

**Your first run** is on The bend, and the game says what to do next. In short: `1` hires an Archer, a click sends it, `Space`
sends the first wave.

![The first run: an Archer beside the path, and what to do next](pictures/first-run.png)

| Key | What it does |
|---|---|
| `1` to `6` | hire: Archer, Grenadier, Frostcaller, Alchemist, Mage, Warden |
| click on a recruit, then on the ground | choose it, and send it there. Shift chooses more of them, `A` all |
| `U`, `I` | take the first or the second upgrade that the chosen one is offered |
| `T`, `S`, `Esc` | whom it aims at; dismiss it for part of its price; let go of it |
| `Space`, `F` | send the next wave; faster: x2, x3 |
| `7` to `0`, `B` | where there is no path: a wall, a moat, tar, spikes; and the buildings |
| `Q`, `W`, `E` | a meteor, and, once you have researched them, a blizzard and overcharge |
| arrows, `Home` | on The Realm, look round, and back at the keep |

Your stars, your research and the run you are in are kept when you close it, and go on in a newer version.

## Build it

You need the source of WeaverOS, which its installer for builders brings along, and Python. In the folder of WeaverOS, with the
folder of this game:

```powershell
python weaveros.py needs applications
```
```powershell
python weaveros.py make C:\src\field
```

The first shows what is missing for building applications, and gets it after one yes. The second builds the game for the box in a
minute or two, and says how it is loaded, and where `field.zip` is. No Visual Studio is wanted. What the game stands on is
fetched: [stands-on.json](stands-on.json) names [zengine-parts](https://github.com/Krealsion/zengine-parts) at one commit, which names Zengine,
which names Loom.

## Change it

The whole game is [field.cpp](field.cpp), and nearly all of what you may want to change stands at its top as text and tables:
the foes, the recruits and their trees, the waves, the maps and the research. The bar and the shop are
[assets/field.view](assets/field.view), which says itself what can be written in it. Load what `make` built once, with the line it says, and the window
changes each time you `make` it again.

- **What is kept is found by names:** `field`, under which it is loaded, the classes `Camp` and `Field`, and every name under a
  `ZEN_KEEP`. Leave them, or what people have won is lost.
- **A box ends an update after 200 million steps.** With 40 recruits and 300 foes at speed x3 one takes 62 million at most. So
  what every foe asks of every recruit is looked up, and not worked out again.
- **How loud it is** is one number, `loudness`. Every tone goes through `heard`, beside it.
- **Its tests** play it without a window. They want a compiler of their own: Visual Studio's C++ tools, or on Linux GCC 14, which
  WeaverOS's `weaveros.py needs build` gets and `weaveros.py needs --shell` names for CMake. `cmake -S . -B build -DWEAVEROS_DIR=C:\src\WeaverOS`,
  `cmake --build build --config Release --parallel`, and `ctest --test-dir build -C Release -L field --output-on-failure`. Then
  `python tests/in_a_session.py C:\src\WeaverOS build` tries the boxed one too, where `-DLIVING_WASI_SDK` was given, in a session of its own.
- **Is it too hard now, or too easy?** `bot.py` plays a running field by one of the [plans](plans) and says how each wave went.

## What is in it, and from whom

The game, its drawings and its sounds are its own: everything on the screen is drawn by the code, and every sound is a tone
that it makes. There is no picture, sound or font from anywhere else in this repository. The letters are Zengine's
font, Basic, by Sorkin Type Co, under the SIL Open Font License, whose text is in the .zip. The pictures on this page were
taken of the game.

Copyright (c) 2026 Joshua DeMoss. Licensed under the [AGPL-3.0-only](LICENSE), as WeaverOS, Zengine and Loom are: you may play,
change and hand it on, and whoever gets it from you gets the source too.
