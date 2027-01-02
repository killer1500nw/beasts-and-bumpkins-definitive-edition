# Beasts & Bumpkins: Definitive Edition

<a href="https://recomplauncher.com"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a>
<a href="https://quiverlauncher.com"><img alt="Quiver Launcher" src="https://img.shields.io/badge/Quiver_Launcher-6b4a2b?style=for-the-badge" height="48"></a>
<a href="https://decompbuddy.com/games/beasts-bumpkins-pc-windows"><img alt="Listed on Decomp Buddy" src="https://decompbuddy.com/badge.svg" height="48"></a>

**A fan-made recompilation of Beasts & Bumpkins (1997) for modern Windows, and for Linux and the Steam Deck.**

> [!NOTE]
> **Version 1.0.** There may still be bugs, and saves and save states may stop
> working between versions. See [what is not tested yet](#what-is-not-tested-yet).

> [!IMPORTANT]
> **No game files are included.** You need your own copy of the original
> Beasts & Bumpkins disc. Please do not ask where to download it.

## About

Beasts & Bumpkins is a 1997 real-time strategy game made by Worldweaver and
published by Electronic Arts, about raising a medieval village: feeding it,
marrying it off, taxing it and defending it. It had a unique UK sense of humour
in the style of Bullfrog PC games such as Theme Hospital, with artwork in the style
of RollerCoaster Tycoon crossed with Theme Park. The Australian magazine Hyper
described it as part The Settlers, part Warcraft and part The Horde. It was released only in
Europe and Australia, in the same month and year as Age of Empires. It was not a
commercial success and is largely forgotten today: by Worldweaver's own count it sold
just [over 80,000 copies](https://en.wikipedia.org/wiki/Beasts_and_Bumpkins), while Age of Empires had sold
[about three million](https://www.gamedeveloper.com/design/postmortem-ensemble-studio-s-age-of-empires-ii-age-of-kings) by early 2000. It was criticised and compared
unfavourably with Age of Empires, above all for its multiplayer, which was
promised and then cut, and for its awkward interface. Over the years, modern players
have also criticised its brutal difficulty, and how
[unclear it is](https://collectionchamber.blogspot.com/p/beasts-bumpkins.html) how to beat its missions.

It has also always been notoriously hard to run on any Windows after XP. EA never
brought it back as a download, neither on its own platforms nor on GOG, where
[players still ask for it](https://www.gog.com/dreamlist/game/beasts-bumpkins), and it
was left as abandonware for decades. That may change in 2027: its makers
[plan to bring it back themselves](#the-people-who-made-it).

This project sets out to fix that. The game's own code is translated to C
("static recompilation") and built as a normal Windows or Linux program, with quality of
life improvements, bug fixes, modern controls, and multiplayer put back in.
No emulator, no CD in the drive, no installer.

### The original 1997 EA game description

> Stripped of your lands and exiled by the King, you must rebuild your empire from
> scratch with just a handful of smelly peasants at your command. It'll take careful
> management of your limited resources to increase the population of your servants.
> And you're going to need every penny - and peasant - you can muster if you're to
> defeat the monstrous minions of the Dark Lord Sabellian that terrorise the
> countryside. Expand your population, increase your lands, wipe out all the
> opposition and look forward to being crowned King Mildew I.
>
> **Key features**
>
> - 30 missions to challenge both your combat strategy and resource management skills.
> - Manage your own Medieval village economy. Construct buildings, increase the population and make certain that every field yields a bumper crop.
> - Command your troops to attack the enemy or defend your own settlement. Make certain they're ever watchful to ensure that your sorry peasants are safe and secure.
> - Protect your villagers, especially the womenfolk, from wandering beasts and nocturnal zombie attacks.
> - Use the arsenal of spells at the finger-tips of your wizards and priests to give you the edge in battle.

## Screenshots

![A village in 4K, zoomed out, with 23 soldiers chosen: mini map, top bar, mission objectives, building bar, order buttons and the royal advisor](docs/screenshots/village-4k.png)
*A big village in 4K, zoomed out, with 23 soldiers chosen. New GUI that resembles the traditional Age of Empires and is more functional*

![The restored information screen, about a knight](docs/screenshots/villager-info.png)
*The restored information screen about each villager (key I)*

![The main menu, with Quick Play and Multiplayer](docs/screenshots/main-menu.png)
*The main menu, with Quick Play and Multiplayer*

![The page before a battle: the villages and their teams, the land, and the settings](docs/screenshots/battle-setup.png)
*Quick Play: the villages, the land and every setting on one page*

## What is new

- **Multiplayer**: two to four players, on one network or over the internet: battles from opposite corners of a large field, alone, in teams or together against the computer, and the missions as a co-op story
- **Quick Play**: a single-player battle against one to three computer villages, with its own [options](#quick-play) for the fight, the goal and the land
- **Restored cut content**: a castle, pub, barracks with soldiers and flamethrowers, stone tower, trebuchet, worms, bridges, an earthquake and more, left unfinished in the game's files in 1997, now work in Quick Play and multiplayer battles. [All of it](#cut-content), and how to turn it off
- **Restored information screen about each villager**, made by the game creators and never used: name, age, work, illness, thoughts and more, with the key I
- **Lands with names**: every map is made anew, and its name brings the same one back
- **Native Linux version**, made with the Steam Deck in mind: no Proton, and all of it works by controller
- **Easier building**: place huts one after the other, hold the button to keep placing fences and fields, trees and mushrooms in the way are cleared by themselves, right click takes a small thing away again
- **Better way-finding**: villagers take the quickest way over the whole map, use your paths, and go as near as they can when there is no way
- **Unit groups**: Ctrl + 1 makes a group, 1 chooses it, 1 twice goes there
- **Widescreen**: 16:9, 16:10, 21:9 or the original 4:3, with mouse wheel zoom
- **Modern controls**: left click chooses, right click gives orders; WASD, keyboard shortcuts, Xbox controller. The 1997 mouse is still there as an option
- **Touch controls**: a movement pad and buttons on the right side of the screen, tap for orders, pinch to zoom; turn them on under *Options, Controls*
- **A wide title screen**, and videos that can be skipped, all or only the intro (*Options, Screen*)
- **Orders for a whole group**: choose several people and the order buttons they all share are shown, so one click sends every one of them to the wheat, or gives all your soldiers the shield (then right-click whoever they should protect)
- **A better interface**: it now actually shows the game's basic core mechanics, such as hunger, thirst, housing, births, seasons and food storage, which the 1997 game left you to work out for yourself. The build panel is always visible, the bars are smaller, and your food and drink stocks are on screen, with the number of villagers, how many your huts allow before births stop (10/14: green for enough huts, yellow for nearly full, red for full), the women who can still have children, a bar for thirst beside the water, milk and ale, one for hunger beside the bread, eggs and meat (bread and milk as 21/24: how much there is, and how much your bakeries and farms can keep), and the season with its name in the middle and its day, from 1 to 30. A royal advisor tells the news in a speech bubble, and warns you when it is time to plant wheat, when hardly any women are left and when sickness breaks out. The build panel comes in three sizes (OPTIONS, SCREEN): the larger ones are made for the Steam Deck
- **Game speed**: speed up the slow stretches or slow things down, from 50% to 400%, at any time with one key
- **The objective on the screen** in the story: what to do, how hard it is, and live counts of gold, villagers and cows, which enemy villages are destroyed, the time left and the health of whoever must live. The TIPS button opens a map and advice for each of the 30 missions
- **An options menu** in the game's own style, on the title and in a game (Esc): music and sound effects, full
  screen or a window and its size, widescreen, language (English, German, French, Italian, Spanish, changed at
  once), and the mouse, "AoE style" or as in 1997
- **Soldiers who fight as a group**: they help each other, surround an enemy, hit back when attacked on the way and then
  go on. The same order twice means go and do not stop, and the hand button puts them on guard where they stand
- **An easy mode for the story** (OPTIONS, DIFFICULTY): the normal difficulty is the original one from 1997, which
  was and still is extremely hard. Easy makes the missions much more achievable: everything you buy costs half, your own people have double
  health and age half as fast, sickness takes only a third of the health it did, and the bride and groom of mission 24 a quarter more still. In mission 18 the wild wolves are weaker and fewer. The computer's villages keep the normal rules. It can be changed in the middle of a
  mission; in a co-op story the host's choice counts
- **Achievements** with [RecompLauncher](#achievements): one for each mission and eight more
- **Save states**, any mission from the menu, volume, language, scaling filters, windowed or fullscreen
- **An alarm bell** when a beast or another village attacks you: once for each attack, and it can be turned off
- **Bugs of the original game fixed**: villagers no longer freeze at a door and starve, far-off soldiers no longer ignore orders, and more. [The whole list](#bugs-from-1997-fixed)

### Bugs from 1997, fixed

These were in the original game, and are fixed everywhere, the missions included:

**Villagers**

- **Villagers who did nothing until they died.** Sent to a door they already stood at, they counted as on their way for ever: they never ate or drank again, and starved. Now they go in
- **The hungry went to the well.** Looking for food, they walked to the nearest building with anything in it, wells too, and drank and paid again and again while bread and eggs were waiting. Now they go to an egg, a bakery or a farm, and to a brewery only when there is nothing better
- **Expectant mothers starved at home.** A woman with a child on the way stays in her hut until it is born, and could not go for food or water, so one who was hungry when it began could die beside a full bakery. Now she gets both at home, at the usual price, if the village has any
- **Called home while starving.** When a woman wanted a child the game sent her man home at once, whatever he was doing, and that counted for more than any hunger or thirst: a starving man could be turned back on his way to an egg. Now it waits until both have had something to eat and drink
- **Sent for a walk, and then forgotten.** Sending a villager somewhere also told them to stand still there, and then they did nothing more: no work, and no food or water until they starved. Now villagers and builders go back to work by themselves after about 8 seconds (30 while they are selected), and almost at once when they are hungry or thirsty. The hand button (stand still) holds them for about two minutes, or until they are hungry or thirsty. Not in mission 18, where people wait beside the cow
- **Enemy villagers walking in circles.** Sent to a building site no way leads to, they were put there all the same, over rocks and walls, and then walked round their own village for ever, unable to get back in. A computer village now gives up such a site, and whoever is shut out gets home again
- **Enemy houses in your village.** A new building needs a path nearby, but anyone's would do, so a computer village could join a hut to your road and build next door. Now it builds within 18 squares of its own flag, joined to its own paths, and keeps away from other villages' building sites too
- **Dying of thirst beside a well.** By night nobody looked for food or water, however bad it was: they went home to bed first. Now those in real need go at night too
- **Bread and milk brought to a full store.** Wheat and milk always went to the nearest bakery or farm, and what a full one could not hold was lost. Now they go to the nearest with room
- **Women who never found another man.** When a woman's man had died, been trained for another job or moved in with somebody else, she could keep his name for good and never look again. Now she does when somebody is single, and a single man is chosen before one who has a partner
- **Calling a cow for ever.** Whoever led a cow kept calling it when a fence was in between. Now the hand button (stand still) lets the cow go, and so does a click on the cow
- **A led cow stopped at gates.** They opened only for people, so in mission 18 she could hardly be brought to the healer. Now a cow somebody leads goes through, and loose cows and beasts still do not
- **The escort turned back.** In mission 18 women kept calling the men home who took the cow to the healer, and the men forgot where they were sent. Now they are left alone on the way
- **A village stopped at 40 people**, soldiers counted too: no more children were wanted. Now it grows as long as there are huts for them
- **Old men who lived for ever.** Trained as a soldier just as he turned old, a man became an old man who never aged and never went hungry. Now he stays a soldier
- **The Bomberman freed himself** in mission 12, by walking to the prison's gate. Now somebody else has to come

**Soldiers**

- **Chosen soldiers only watched.** Whoever was chosen never looked for an enemy, and stood by while the next one was beaten. Now they fight as a group
- **Hit on the way, they walked on.** Now they hit back, and then go on to where they were sent
- **They ran after one who fled** for ever, and left the others alone. Now they let go of someone badly hurt who runs
- **Footmen beat the tree instead of the enemy.** A footman reaches two squares, but his mace stopped at the first square with anything on it. With a tree between him and the enemy he struck the tree for ever, and it takes no harm. Now the mace gets past trees and rocks. Walls and buildings still stop it
- **Lawbreakers starved** with food and water in the village, because they always went to church first. Now church waits while
  they are badly hungry or thirsty
- **Priests walked up to the enemy** to bury whoever lay beside them. Now they leave a body alone while armed enemies or beasts are within ten squares of it, and bury it when those are gone
- **Raiders walked past your guards** without a look, and fought only when they had arrived. Now they stop and fight the armed men they meet

**Finding the way**

- **Builders were shut in** by a second building put right up to the doorway they stood in, and starved there. Now they step out at the nearest open square
- **Enemies turned invisible** when a villager they had picked out finished work at a building site: the game mixed them up with the pile of wood or stone, and drew them again only as a body
- **Soldiers sent very far stood still**, as if they had not heard the order
- **The game stopped for a moment** while it looked for a long way, or for one that did not exist
- **Villagers squeezed past the corners** of buildings and between trees. Now they do so only when there is no other way
- **Fences never quite closed** beside woods, water and rocks, or where two met at a corner, and wolves and zombies came through the gap

**Crashes and the screen**

- **Mission 24 could crash** when a number key was pressed: it comes with groups of villagers that do not exist
- **Choosing more than 32 villagers** wrote over the groups. Now 32 is the most
- **Paths at the edge of the land** were drawn past the end of the map, which could crash the game
- **The game stopped for a moment** when day turned to night and back
- **The word CHEAT** lay over the ale in the top bar while cheats were on

## How to play

**[Download](https://github.com/killer1500nw/beasts-and-bumpkins-definitive-edition/releases)**

You need Windows 10 or 11, or [Linux](#linux-and-steam-deck), and your own disc as an image. All of these work:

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
launcher's setup file for Windows and Linux, so the launcher can check your disc
image, set the game up and show its settings. It is not listed there yet.

The program knows one version of the game (`BEASTS.EXE` with MD5
`2d2852fcb22e6f65a0cf3415abaf4411`) and says so if yours is another one. If it
is, please open an issue with your disc's region and that file's MD5, never the file.

## Linux and Steam Deck

The Linux version is a native program and needs nothing installed. It has **only
been started on a real Steam Deck so far**; the rest was tested on a PC with a Deck's screen size and
a virtual Steam controller. Please report how it goes.

1. On the Deck, go to Desktop Mode. Unpack the `.tar.gz` into a folder of its own in your home folder.
2. Put your disc image (`.cue` and `.bin`) on the Deck. Or copy the `game` and
   `music` folders from a Windows copy that is set up already into the same folder.
3. In Steam: **Games > Add a Non-Steam Game**, Browse, and choose `bumpkins`. Do
   not force a Proton version for it.
4. The right touchpad is the mouse whatever controller layout Steam uses. If it does
   nothing, choose the template **Gamepad with Mouse Trackpad**.
5. Start it, also from Game Mode, and choose your `.cue` file if it asks.

If it does not start, make it executable: `chmod +x bumpkins`.
Save states move between the Windows and Linux versions, if both have the same game files, and both can play together.

## Controls

| Key | Does |
|---|---|
| Left click | chooses a villager, building or thing; drag for several; empty ground lets go |
| Right click | the order: walk, work, pick up, attack |
| Right click with a spell chosen | casts it there: choose one wizard or priest, then a spell on the wheel. Left click puts the spell away. (With the original mouse, left click casts) |
| Left click with a hut or cabin | places it, and the next one is ready: click again for as many as you want, right click to stop |
| Hold left while placing | goes on placing fences, fields, paths and farms along the way |
| Right click while placing | removes the fence, field, tree or other small thing there for 25 gold, with the chicken chosen a chicken coop of yours, and with the apple chosen an apple tree of yours, wherever you click on it; on empty ground it cancels |
| Shift + click on the land | a path for the chosen, point by point: they walk exactly along the line that is drawn, past traps for example. Each click adds a point, also while they walk; a dashed line shows the next part, red if there is no way. They do not stop to fight on it. A right click without Shift ends it. On one of your own villagers Shift + left click still adds them to the chosen |
| Left click on the small map | the view jumps there |
| Right click on the small map | the chosen villagers go there |
| I, or the heart beside the face | the page about the chosen villager; again, or a click on it, closes it. Rest the mouse on a gauge to read what it means |
| Delete | kills the chosen villagers, or removes the building or fence clicked last. At once, and nothing is paid back |
| W A S D, arrow keys | scroll the map |
| Mouse wheel over the small map | the whole land, or only what is near |
| Mouse wheel, Page Up / Page Down | zoom |
| F, H, C | place a wheat field, a peasant hut, a chicken |
| M | chooses a village man, ready to be sent to a guild; again for the next one. Those with nothing to do come first, and whoever is on his way to a guild is left out |
| E | chooses a priest, who heals, cures sickness and puts out fires; again for the next one, twice quickly goes to him |
| R | chooses a wizard, in the same way |
| Click the red number beside THIRST or HUNGER | chooses the villagers who go without and shows the worst off; again for the next one |
| Ctrl + A | chooses the soldiers on the screen, up to 32; villagers, priests and wizards are left alone |
| T | the hand button: the chosen soldiers go on guard, again and they are off it. On guard they step out up to three squares to fight, and come back |
| G | speed up: the next game speed: 50, 100, 150, 200, 300, 400%, then back to 100% |
| + / - | game speed faster / slower |
| Home, V | go to your village |
| Ctrl + 0 to 9 | make a group of the chosen villagers (or click **+** under the top bar) |
| 0 to 9 | choose that group; twice quickly goes there |
| Shift + 0 to 9 | add the chosen villagers to that group |
| TIPS in the top bar, F1 | advice and a map for this mission; again, Escape or a click on it closes it |
| Click the objective's heading | folds it away, or shows it again |
| F5 / F8 | save / load state 1. SAVE GAME in the menu (Esc) saves into any of the nine states, and LOAD GAME lists them all |
| F9, F11, F12 | vivid color (chat in multiplayer), fullscreen, scaling |
| OPTIONS, on the title and after Esc in a game | sound, screen, language, mouse and difficulty; a click takes the next value, the right button, the wheel and the left and right arrow keys go back and forth |
| F10 | settings: save states, missions, widescreen, speed, volume, language, mouse, cheats |

**Xbox controller:** left stick pointer (right trigger slows it), A choose, B
order, right stick or d-pad scroll, X hold Ctrl (destroy), Y pause, Start menu,
Back settings, bumpers game speed (slower and faster).

**On Linux and the Steam Deck** the sticks, A, B, X, Y, Start and Back are the same. The
right touchpad moves the pointer, and pressing it is a left click (Steam must be running). The
triggers are left and right click, and the d-pad zooms (up, down), goes to your
village (left) and changes the speed (right). Pressing the left stick opens the on-screen keyboard.

## Quick Play

A battle for one player, straight from the main menu. Everything is on one page: the villages at the left, the
land to come below them, the options at the right on two tabs, *Settings* and *Land*.
Click a field and choose from the list that opens. The mouse wheel over a field changes it
too, and so do the arrow keys and Enter. The choices are remembered; **Reset** puts
everything back as it was at first.

| Option | |
|---|---|
| Village of | each of the three others: a computer or nobody |
| Team | 1 or 2, for each village, when two teams fight |
| Fight | each alone, two teams, or all against you |
| Settings | to win, computers, gold, people to begin with, buildings, cut content, [wild beasts](#wild-beasts), aging, illness, and whether unseen land is dark: as in a [multiplayer battle](#multiplayer) |
| Land | see [below](#the-land) |

### Cut content

This edition **restores cut content**: things the makers left in the game's files,
some of them half finished, that no mission ever used. What was missing has been
filled in, so how they behave is partly our guess. They are only in Quick Play and
multiplayer battles; the missions stay as they were. In multiplayer the host
decides for everybody.

The option **Cut content**, under *Settings*, is *Off*, *On* or *With
disasters*. With **Buildings** on *Step by step*, cut content comes last, once
everything else is unlocked. On *Simple only* there are no
tower, thumper, trebuchet, ballista and barracks.

| On | Gold | |
|---|---|---|
| Stone wall | 200 | like a fence: hold the button to draw it |
| Stone arch | 200 | an ornament |
| Bridge | 400 a square | goes over water, from the shore on: hold the button to draw it. Everybody can walk over it |
| Cabin | 500 | a home for two families, a hut has one. Its people fall ill more often and think less of the law |
| Pub | 1500 | brewers bring twice as much ale to the brewery, and everybody in the village is happier. A second pub adds nothing |
| Castle | 5000 | a shelter for up to twenty. Choose villagers and click the castle: inside nothing can hurt them. Click it with nobody chosen and they come out. When it falls, they stand in the open |
| Stone tower | 3000 | shoots at enemies within nine squares by itself; its gun comes out when there is somebody to shoot at |
| Thumper | 3000 | pounds the ground and hurts enemies and their buildings within four squares |
| Trebuchet | 2500 | choose it and right click, to drive there or to attack |
| Ballista | 2500 | stands where it is built, and turns, shoots and loads by itself. The bolt flies about twelve squares |
| Barracks | 4000 | trains men, as a guild does. A click on it changes what they become: soldiers (500 gold each), who shoot from seven squares away, or flamethrower men (1000 each), deadly up close and to buildings |

| With disasters, also | Gold | |
|---|---|---|
| Worm egg | 1500 | hatches worms, three at a time at most, that burrow to the enemy and bite three times each. They leave your own side alone |
| Walking tree | 1000 | wanders about and eats enemy villagers it finds; it leaves your own alone |
| Bomber | 2000 | a man with a bomb. Send him to the enemy: from twelve squares away he makes for them by himself, and beside a foe or their building he blows up, with everybody around him |
| Plague crate | 800 | its green gas makes everybody near it ill, and most of them die, your own people too: put it far from home, where the enemy has to pass. Not within fourteen squares of an enemy building |
| Cloud of fire | 600 | sets fire to what is below it |
| Fire bombing | 1000 | eight bombs from the sky |
| Earthquake | 5000 | needs a thumper of your own to set it off. Deadly near the middle, and it wrecks buildings; at the edge, seven squares away, some survive |

The last three can be sent anywhere on land you have seen, and spare nobody, your
own people included. Delete removes a building clicked before.

With cut content on, a chosen man or woman also has two more buttons beside the face:

- **Meat** (the steak): click it, then a cow or a chicken. It is killed, and the meat
  feeds the hungry of the village, once. A cow gives more than a chicken, but milk and eggs from it are over
- **Cut a tree** (the pine): click it, then a tree, to make way

### Wild beasts

Off to begin with; an option under *Settings* in Quick Play and in multiplayer battles.
The missions' own beasts come out of the wild in small packs and go for a village, a
player's or a computer's, and then for whoever is nearest. The stronger ones only join
later packs, and zombies come only at night. Soldiers, guards and spells deal with them.

| | First pack | Then every | At once | Who |
|---|---|---|---|---|
| Light | 5 minutes | 2.5 minutes | 1 or 2 | wolves, wasps, bats, zombies |
| Medium | 4 minutes | 2 minutes | 1 to 3 | shadow wolves, fire wasps and ogres too |
| Heavy | 3 minutes | 1.5 minutes | 2 to 4 | giants and demons too |

The minutes are at the game's normal speed. There are never more than two, four or seven about for each village.

### The land

The same in Quick Play and multiplayer battles. A small picture shows the land to come,
with each village in its own color. The options are on the tab *Land*.

| Option | |
|---|---|
| New Land | another one, with another name |
| Name It | type the land's name: the same name with the same land options and the same fight always makes the same map, so you can play it again or tell a friend. Leave it empty for a new one each time |
| Land | open plain, woods, rivers, rocks or lakes; sets the next three to what is usual there |
| Woods, water, rocks | from none to a lot |
| Corners | all alike, which is fair, or all different |
| Villages | far apart or close together |

## Multiplayer

1. One player picks **Multiplayer > Host a Battle** or **Co-op Story** in the main menu.
2. The others pick **Multiplayer > Join a Game** and type the host's address. The
   host's F10 menu shows and copies it: one address for your own network, one for the internet.

**Battle.** Up to four villages, each in its own corner of a large field that is
made anew every time and is the same for all corners. The page is the
one of [Quick Play](#quick-play), with everybody's names. For each village the host chooses
whether it is open to a friend, a computer's or nobody's, and starts when everybody is
there. The others see every change as it is made.

| Option | |
|---|---|
| Fight | each alone; two teams (choose each village's beside its name); all players against the computers |
| To win | be the last village standing; have the most people and gold after half an hour; have sixty people first; earn ten thousand gold first. Whoever loses all their people is out in each of them |
| Land | a tab of its own, see [the land](#the-land) |
| People | to begin with: a few, more or many |
| Computers | easy, normal or hard: how soon they attack (after about 14, 10 or 6 minutes at normal speed) and how many soldiers and settlers they are sent. A village with fewer than four people left gets no more help |
| Gold | to begin with: a little (2000), enough (5000), plenty (10000) or riches (20000) |
| Buildings | all at once, step by step as in the missions, or only the simple ones |
| Wild beasts | off, light, medium or heavy, see [wild beasts](#wild-beasts) |
| Illness | none, a little, a lot |
| Aging | normal; slower, half as fast; very slow, a quarter; or not at all. Children always grow up as usual, and only old age is put off, no other death |
| Unseen land | fog of war: dark until somebody of your team has been there, or shown |

If somebody's connection is lost, the computer looks after their village until they are back.
Somebody new can join late and take over a computer's village. After a battle
everybody is back in the menu, ready for the next.

When another player writes a message (F9), three pictures come up to answer with one click.

**Co-Op Story.** The missions, with a village each on the same side; the mission's
own goals decide. The host begins or loads any mission, and friends can join in the middle.

**Over the internet:** tick "Let friends join over the internet" and the game asks
your router to open TCP port 47621 until you stop hosting. If that fails, open the
port by hand or use a private network program such as Tailscale. Set a password.

Everybody needs the same version of this program and the same game files. **What is
sent is not encrypted, so play only with people you trust.** The game waits for the
slowest connection, and pauses for everybody while someone has the F10 menu open.

## Achievements

RecompLauncher can show and keep achievements for this game: one for each of the
30 missions, and eight more, such as claiming a wandering cow or winning a mission
without losing a villager. [All 38](docs/achievements.json) are built into the
program. They appear once RecompLauncher has the game and its list, which is not so yet.

- Started without the launcher, the game does nothing about them
- After a save state or a cheat has been used, they count as "Casual" there until the game is started again
- "Nobody Left Behind" and "The Hard Way" are for single player only. A mission in progress in a save from before 1.1.0 does not count for them

## What is not tested yet

- Achievements in the real launcher: they were tested with its library's test mode and a stand-in for the launcher
- The new battles between different homes, and with four people for a long evening. So
  far they have been tested by a program that plays, with copies on one PC. The first
  beta's multiplayer did work over the internet between two PCs
- Game balancing in multiplayer
- Winning the campaign from start to end: every mission starts and runs, but not each was played through
- Other releases of the disc than the one above
- The Linux version has been started on a real Steam Deck, but not played there for long; its multiplayer over the internet has not been tried
- Linux with Proton or Wine, and Windows on ARM

Please report what you find under Issues. Attach `bumpkins.log`, and say
what you did just before. Do not attach files from the game.

## Your files

Everything stays in the program's folder: saves in `saves`, save states in
`states` (one to two MB each), settings in `bumpkins.ini`, messages in `bumpkins.log`. To remove the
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

**For Linux:** `run_lift.py` as above, then `tools/build_linux.sh`. Its first lines say what
it needs (gcc with `-m32` and a static 32-bit SDL2). `python3 tools/package.py linux` makes the `.tar.gz`.

`src/linux` is what Linux has in place of Windows. `src/runtime` is the hand-written part: windows, picture, sound, files, controls,
multiplayer, Quick Play. The test scripts in `tools` run the game without a window.

## Made with AI

This project was created with the assistance of AI: much of the code, the
analysis of the original program, the tests and this text were written with
Anthropic's Claude, directed and play-tested by a person.

## Credits

- **Worldweaver** and **Electronic Arts** for the original game
- [pcrecomp](https://github.com/sp00nznet/pcrecomp) by sp00nznet: the recompiler, its Windows runtime and its window
- [Virtual Springfield](https://github.com/sp00nznet/virtualspringfield) by sp00nznet: its DirectDraw layer, adapted here
- [RecompAchievements](https://github.com/elripalda/RecompAchievements), RecompLauncher's library for achievements
- [beasts-and-bumpkins-multiplayer](https://github.com/Quiggle44/beasts-and-bumpkins-multiplayer) by Quiggle44: the idea of bringing the game's own network orders back to life. The code here is our own

## Legal

This is an unofficial, non-commercial fan project. It is **not affiliated with,
endorsed by or sponsored by Electronic Arts, Worldweaver** or anyone else who
holds rights in the original game.

Beasts & Bumpkins © 1997 Electronic Arts Ltd. Electronic Arts and Beasts &
Bumpkins are trademarks or registered trademarks of Electronic Arts in the
United States and/or other countries. All rights reserved by their owners. Bullfrog,
Theme Hospital and Theme Park are trademarks or registered trademarks of Electronic
Arts. RollerCoaster Tycoon is a trademark of Chris Sawyer, licensed to Atari. Age of
Empires is a trademark of Microsoft, The Settlers of Ubisoft and Warcraft of Blizzard
Entertainment. The Horde and Hyper belong to their owners too. None of them has
anything to do with this project. Names are used only to say what this project is
about and to compare the game with others.

This repository contains no executable, art, sound, music, video, text or
translated code of the original game. You must supply your own disc. The program in the
download is built from C code translated from the original program, and does not
run without the files from your disc.

The project's own code is under the [MIT licence](LICENSE), which does not cover
the original game or anything derived from it. Read [NOTICE.md](NOTICE.md) and
[THIRD_PARTY.md](THIRD_PARTY.md).

## The people who made it

Worldweaver was a small team in 1997, and still is: most of the game was made by just
two people, one main programmer and one main artist. The company exists to this day,
and plans to release the original game soon, free to play in the browser. Its
[Beasts & Bumpkins page](https://worldweaver.com/store/beasts-and-bumpkins) says the
browser version is ready and waits only for clearance from everyone involved in the 1997 release.

You will be able to support them there too (this opens soon). Play it for free, or pay
what you like if you enjoy it: they suggest £5.
