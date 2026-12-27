# Beasts & Bumpkins: Definitive Edition

<a href="https://recomplauncher.com"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a>

**A fan-made recompilation of Beasts & Bumpkins (1997) for modern Windows.**

> [!WARNING]
> **Early beta.** Expect bugs, crashes and unfinished corners. Saves and save
> states may stop working between versions. See [what is not tested yet](#what-is-not-tested-yet).

> [!IMPORTANT]
> **No game files are included.** You need your own copy of the original
> Beasts & Bumpkins disc. Please do not ask where to download it.

## About

Beasts & Bumpkins is a 1997 real-time strategy game made by Worldweaver and
published by Electronic Arts, about raising a medieval village: feeding it,
marrying it off, taxing it and defending it. It had an unique UK sense of humour in the style of Bullfrog PC games such as Theme Hospital. It was released only in Europe and
Australia, in the same month and year as Age of Empires. It was not a commercial
success and is largely forgotten today. It was criticised and compared
unfavourably with Age of Empires, above all for its multiplayer, which was
promised and then cut, and for its awkward interface.

This project sets out to fix that. The game's own code is translated to C
("static recompilation") and built as a normal Windows program, with quality of
life improvements, bug fixes, modern controls, and multiplayer put back in.
No emulator, no CD in the drive, no installer.

The Game:
Stripped of your lands and exiled by the King, you must rebuild your empire from scratch with just a handful of smelly peasants at your command. It'll take careful management of your limited resources to increase the population of your servants. And you're going to need every penny - and peasant - you can muster if you're to defeat the monstrous minions of the Dark Lord Sabellian that terrorise the countryside. Expand your population, increase your lands, wipe out all the opposition and look forward to being crowned King Mildew I.

Key Features
	30 missions to challenge both your combat strategy and resource management skills.
Manage your own Medieval village economy. Construct buildings, increase the population and make certain that every field yields a bumper crop
Command your troops to attack the enemy or defend your own settlement. Make certain they're ever watchful to ensure that your sorry peasants are safe and secure.
Protect your villagers, especially the womenfolk, from wandering beasts and nocturnal zombie attacks.
Use the arsenal of spells at the finger-tips of your wizards and priests to give you the edge in battle.

## What is new

- **Multiplayer**: two to four players, on one network or over the internet, as rivals, as allies or running one village together
- **Quick Play**: a single-player skirmish on an open map against the computer, with every building available
- **Widescreen**: 16:9, 16:10, 21:9 or the original 4:3, with mouse wheel zoom
- **Modern controls**: left click chooses, right click gives orders; WASD, keyboard shortcuts, Xbox controller. The 1997 mouse is still there as an option
- **A better interface**: the build panel is always visible, the bars are smaller, and your food and drink stocks are on screen
- **Game speed**: speed up the slow stretches or slow things down, from 50% to 400%, at any time with one key
- **Save states**, any mission from the menu, volume, language, scaling filters, windowed or fullscreen
- **Fixes**: far-off soldiers no longer ignore orders, and the pauses while the game looked for paths are gone

## How to play

**[Download the early beta](https://github.com/killer1500nw/beasts-and-bumpkins-definitive-edition/releases)**

You need Windows 10 or 11 and your own disc as an image. All of these work:

| Your copy | Music |
|---|---|
| `.cue` with its `.bin` (one, or one for each track) | yes |
| `.bin` or `.img`, with the `.cue` of the same name beside it | yes |
| `.bin` or `.img` on its own, or `.iso` | no |
| the disc in a drive: choose `BEASTS.EXE` on it | no |

`.chd` files have to be turned into `.cue` and `.bin` first (`chdman extractcd`).

1. Unzip the download into a folder of its own, not into Program Files.
2. Start `bumpkins.exe` and choose your `.cue` file.
3. It copies the game's files and music beside the program (about 350 MB), once. Then the game starts.

Windows may warn about an unknown program, because the program is not signed.

**With [RecompLauncher](https://recomplauncher.com):** this project includes the
launcher's setup file, so the launcher can check your disc image, set the game up
and show its settings. It is not listed there yet.

The program knows one version of the game (`BEASTS.EXE` with MD5
`2d2852fcb22e6f65a0cf3415abaf4411`) and says so if yours is another one. If it
is, please open an issue with your disc's region and that file's MD5, never the file.

## Controls

| Key | Does |
|---|---|
| Left click | chooses a villager, building or thing; drag for several; empty ground lets go |
| Right click | the order: walk, work, pick up, attack; cancels while placing a building |
| W A S D, arrow keys | scroll the map |
| Mouse wheel, Page Up / Page Down | zoom |
| F, H, C | place a wheat field, a peasant hut, a chicken |
| G | speed up: the next game speed: 50, 100, 150, 200, 300, 400%, then back to 100% |
| + / - | game speed faster / slower |
| Home, V | go to your village |
| F5 / F8 | save / load state 1 |
| F9, F11, F12 | vivid color (chat in multiplayer), fullscreen, scaling |
| F10 | settings: save states, missions, widescreen, speed, volume, language, mouse, cheats |

**Xbox controller:** left stick pointer (right trigger slows it), A choose, B
order, right stick or d-pad scroll, X hold Ctrl (destroy), Y pause, Start menu,
Back settings, bumpers game speed (slower and faster).

## Multiplayer

1. One player picks **Multiplayer > Host a game** in the main menu.
2. The others pick **Multiplayer > Join a game** and type the host's address. The
   host's F10 menu shows and copies it: one address for your own network, one for the internet.

| Way to play | |
|---|---|
| Run one village together | everybody orders the same villagers and spends the same gold |
| Rivals | a village each; the last one with villagers wins |
| Allies | a village each on the same side; the mission's own goals decide |

Whoever joins gets the host's game as it stands, so you can join in the middle
and come back after a lost connection.

**Over the internet:** tick "Let friends join over the internet" and the game asks
your router to open TCP port 47621 until you stop hosting. If that fails, open the
port by hand or use a private network program such as Tailscale. Set a password.

Everybody needs the same version of this program and the same game files. **What is
sent is not encrypted, so play only with people you trust.** The game waits for the
slowest connection, and pauses for everybody while someone has the F10 menu open.

## What is not tested yet

- Multiplayer between different homes, and with four people for a long evening. So
  far it has been tested by a program that plays, with copies on one PC
- Winning the campaign from start to end: every mission starts and runs, but not each was played through
- Other releases of the disc than the one above
- Linux with Proton or Wine, and Windows on ARM

Please report what you find under Issues. Attach `bumpkins.log`, and say
what you did just before. Do not attach files from the game.

## Your files

Everything stays in the program's folder: saves in `saves`, save states in
`states`, settings in `bumpkins.ini`, messages in `bumpkins.log`. To remove the
game, delete the folder. `--data FOLDER` keeps all of it somewhere else.

## Building it

You need Visual Studio 2022 with the C++ x86 tools, CMake, Ninja, Python 3 and
your own disc image.

```powershell
git clone --recurse-submodules https://github.com/killer1500nw/beasts-and-bumpkins-definitive-edition
cd beasts-and-bumpkins-definitive-edition
python -m pip install capstone pefile
mkdir game
python tools/extract_disc.py "C:\path\to\disc.bin" game
python run_lift.py
.\build.cmd
```

`run_lift.py` translates your `BEASTS.EXE` into C in `src/recomp/gen`. That code
is derived from the game: **never commit or share it.** The result is
`build\bumpkins.exe`; `python tools/package.py` makes the release zip.

`src/runtime` is the hand-written part: windows, picture, sound, files, controls,
multiplayer, Quick Play. The test scripts in `tools` run the game without a window.

## Made with AI

This project was created with the assistance of AI: much of the code, the
analysis of the original program, the tests and this text were written with
Anthropic's Claude, directed and play-tested by a person.

## Credits

- **Worldweaver** and **Electronic Arts** for the original game
- [pcrecomp](https://github.com/sp00nznet/pcrecomp) by sp00nznet: the recompiler, its Windows runtime and its window
- [Virtual Springfield](https://github.com/sp00nznet/virtualspringfield) by sp00nznet: its DirectDraw layer, adapted here
- [beasts-and-bumpkins-multiplayer](https://github.com/Quiggle44/beasts-and-bumpkins-multiplayer) by Quiggle44: the idea of bringing the game's own network orders back to life. The code here is our own

## Legal

This is an unofficial, non-commercial fan project. It is **not affiliated with,
endorsed by or sponsored by Electronic Arts, Worldweaver** or anyone else who
holds rights in the original game.

Beasts & Bumpkins © 1997 Electronic Arts Ltd. Electronic Arts and Beasts &
Bumpkins are trademarks or registered trademarks of Electronic Arts in the
United States and/or other countries. All rights reserved by their owners. Age of
Empires is a trademark of Microsoft. Names are used only to say what this project is about.

This repository contains no executable, art, sound, music, video, text or
translated code of the original game. You must supply your own disc. The program in the
download is built from C code translated from the original program, and does not
run without the files from your disc.

The project's own code is under the [MIT licence](LICENSE), which does not cover
the original game or anything derived from it. Read [NOTICE.md](NOTICE.md) and
[THIRD_PARTY.md](THIRD_PARTY.md).
