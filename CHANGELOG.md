# Changelog

## 1.1.1

- Fixed: on the Steam Deck, and on any Linux without the 32-bit `libXi`, a right click on the map could end the game. It happened when the game was started through RecompLauncher
- Fixed: a fire that was built came with a hut and four villagers. In 1997 a fire was only ever made for a new village, which starts with them
- Does not play together with 1.1.0 or older: everybody needs this version

## 1.1.0

- **Achievements**, shown and kept by RecompLauncher: one for each of the 30 missions and eight more. They are in the program, but appear only once the list has been accepted there; without the launcher nothing changes. [The list](docs/achievements.json)
- The top bar shows how many villagers there is housing for beside their number, as 10/13: two in a hut, four in a cabin, and whoever has been trained lives at the guild
- The top bar counts the women who can have children, grown up and not old: without one there are no more births
- The top bar shows how well fed the village is: the mean of everybody's food and drink, and in red how many are hungry or thirsty. Rest the mouse on it for the numbers. Fighters are left out, for they never go hungry
- M chooses a village man, ready to be sent to a guild; again for the next one
- **Wild beasts** in Quick Play and multiplayer battles: off, light, medium or heavy, under *More options*. Wolves, wasps, bats, zombies at night and, on the higher levels, fire wasps, ogres, giants and demons
- Right click casts the spell chosen on the wheel, as it gives every other order, and left click puts it away. With the original 1997 mouse the left button still casts
- A peasant hut (and a cabin) stays on the pointer after it is placed, so that many can be built one after the other. The right button puts it away
- Fixed: wizards in Quick Play and multiplayer battles had no spells to choose from. They now have all seven
- Does not play together with 1.0.0 or 1.0.1: everybody needs this version
- Fixed, from 1997: a villager sent to a door they already stood at counted as on their way for ever. They neither ate nor drank nor did anything else, and starved. Now they go in. Those who are stuck in an older save state are freed too
- Fixed, from 1997: a woman whose man had died, become a fighter or moved in with another woman could keep his name and never look for anybody else. Now she looks again when somebody is single, and women take a single man before one who has a partner. When nobody is single they still share, so a village with few men keeps growing
- Fixed, from 1997: whoever led a cow called it for ever when a fence was in between. The hand button (stand still) now lets the cow go, and so does a click on the cow with any villager chosen, at once and from any distance

## 1.0.1

- RecompLauncher can set up and start the Linux version too: its setup file is in the Linux download and names the Linux program
- The game itself is the same as 1.0.0, and the two can play together

## 1.0.0

The first full version. More restored cut content, for Quick Play and multiplayer battles:

- The **barracks**, which train two new fighters: soldiers who shoot from afar, and flamethrower men
- The **cabin**, a home for two families, with more illness and crime
- The **pub**: brewers bring twice the ale, and the village is happier
- The **castle**: villagers sent inside are safe until it falls
- The **worm egg**, with disasters: worms hatch from it and burrow toward the enemy
- Cows and chickens can be killed for **meat**, and villagers can cut **trees** down, each with a button of its own so that it does not happen by accident
- The ballista turns, shoots and loads by itself
- The stone tower's gun comes out only while it has somebody to shoot at
- The bomber stays where he is sent instead of strolling home, makes for the nearest enemy he sees, and reaches large buildings too
- An earthquake needs a thumper of your own, which sets it off

And for everything:

- An **options menu** on the title and in the menu during a game: music and sound effects, full screen or a window and its size, widescreen, language, and the mouse "AoE style" or as in 1997
- An **easy mode** for the story, in the options: half the costs, double health for your own people, and they age half as fast. The computer's villages keep the normal rules
- The language changes at once, voices and texts, without a new start (except while playing together)
- The makers' unused **page about a villager**: name, age, work, illness, thoughts and eight gauges. Key I, or the heart beside the face. In the missions too
- A newborn lies in a cradle before the home and is a child after the night
- In multiplayer, three pictures to answer another player's message with one click
- Restored buildings go dark at night like the others, and their tiles in the build bar keep their colors
- An option for Quick Play and multiplayer battles to make villagers age slower, very slowly or not at all
- Rest the mouse on one of the page's gauges for a second and it says what the gauge does, and how things stand with this villager
- The soldier and the flamethrower man walk with proper steps and are twice as tough, the soldier's shots hit twice as hard, and the flamethrower sounds like fire
- Bridges sit under the people who cross them, and by day no longer show a second one in the water
- A left click on the small map jumps to that place at once, also with villagers chosen; the right button sends them there

## 0.1.0-beta.4 (early beta)

- Hold the left button to keep placing fences, fields, paths and farms
- Fences, gates and wheat fields can be placed anywhere on land you have seen, no longer only within ten squares of a path
- Fences and gates can stand right beside woods, water and rocks, and a fence that meets them, or another fence, at a corner is closed: no more gap for wolves and zombies
- The small map shows the whole land, corners included, with a frame for what the screen shows; the mouse wheel over it brings back the near view
- Right click while placing removes a fence, field, tree or other small thing for 25 gold, and placing goes on
- Trees, mushrooms and your own small things in the way of a building are cleared by themselves, for 25 gold each
- Delete kills the chosen villagers at once, or removes the building or fence clicked last
- A click on the small map sends the chosen villagers there, with either button
- New to build: the campfire, for 150 gold
- Restored cut content, found unused in the game's files, for Quick Play and multiplayer battles: a stone wall, stone arch, bridge, stone tower, thumper, trebuchet and ballista, and with disasters a walking tree, a bomber, a plague crate, a cloud of fire, a fire bombing and an earthquake. The option **Cut content** is off, on or with disasters; when buildings are unlocked step by step, it comes last
- Way-finding made anew: the quickest way over the whole map, paths are used, nobody squeezes past corners, and who cannot get there goes as near as possible
- Fixed: in Quick Play and multiplayer battles the game could crash when somebody died in view
- Fixed: in multiplayer, prices and taxes set on the cash page counted only on one's own computer, and the game had to be put back in step

## 0.1.0-beta.3 (early beta)

- Fixed: zoomed out, people and animals in the lower part of the map stood still or were not drawn until the zoom was changed

## 0.1.0-beta.2 (early beta)

- Multiplayer made anew, with a menu of its own. **Battle**: up to four villages far apart on a large field, each alone, in two teams, or all against the computer. The host chooses who has each village, the land, the goal, the computers' strength, gold, buildings, illness and whether unseen land is dark
- **Co-Op Story** (called Allies before): the missions, with a village each on the same side
- Gone: running one village together, and Rivals in the missions
- A native Linux version, for the Steam Deck and Steam controllers too. It plays together with the Windows version and shares its save states
- Unit groups: Ctrl + number makes one, the number chooses it, twice goes there, Shift + number adds to it; also with the mouse or a controller, under the top bar
- Quick Play has a menu of its own: one to three enemies, allied or with an ally of yours, and the goals and options of the multiplayer battles
- Lands are made from a name, which brings the same one back, with a picture before the start. Woods, water, rocks, the distance between villages and how alike the corners are can be chosen, in Quick Play and in battles
- The word CHEAT no longer lies over the ale in the top bar while cheats are on
- Fixed: mission 24 comes with groups of villagers that do not exist, and pressing their number could crash the game
- Fixed: choosing more than 32 villagers wrote over the groups

## 0.1.0-beta.1 (early beta)

The first public version.

- The whole game as a native Windows program: campaign, videos, sound and CD music
- Sets itself up from your own disc image (`.cue` + `.bin`, `.bin`, `.img`, `.iso`) or disc
- Multiplayer for two to four players, on one network or over the internet
- Quick Play: a single-player skirmish against the computer
- Widescreen, zoom, scaling filters, fullscreen
- New mouse and keyboard controls, Xbox controller
- Always visible build panel, smaller bars, food and drink stocks on screen
- Game speed from 50% to 400% (G, + and -)
- Save states, mission choice, volumes, five languages
- Fixed: soldiers sent very far stood still
- Fixed: pauses while the game looked for paths
- Ready for RecompLauncher
