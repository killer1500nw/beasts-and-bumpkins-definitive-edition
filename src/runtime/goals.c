/*
 * Beasts & Bumpkins - what a mission of the story asks for, and advice on it.
 *
 * The missions are scripts: for each of five players a block of conditions is
 * the one that counts, and block 31 always does. What is told here follows
 * them, not the briefings, which are now and then a little off (mission 5 says
 * 10 people and wants more than 10). It only looks at the world.
 *
 * Which mission is hard is our own opinion, and so is the advice.
 */
#include "bb.h"
#include "net.h"
#include "battle.h"
#include "goals.h"

#define BLOCK(p)  (0x554FBCu + 0xD00u * (p))
#define AT(p)     MEM8(0x5E47B0 + 0x83 + (p))       /* the block a player's script is in */
#define STEP      MEM32(0x4842C4)
enum { SECOND = 36, PERSON = 103, COW = 110, EACH = 0x13A, OBJECTS = 5000 };
enum { KEY_ = 198, GATE_ = 199 };

static uint32_t thing(int i) { return MEM32(0x553F90) + (uint32_t)i * EACH; }
static int there(int i, int type) { uint32_t o = thing(i); return MEM32(o) && MEM8(o + 0xD4) == type; }
static int count(int p, int type) { return MEM16(BLOCK(p) + 0x7E + 2 * type); }
static int gold(void) { return (int32_t)MEM32(BLOCK(0) + 0x4A); }

static Goal* g_to;
static int g_n;
static Goal* put(int kind, const char* name) {
    static Goal none;
    Goal* g = g_n < GOALS ? &g_to[g_n++] : &none;
    memset(g, 0, sizeof *g);
    g->kind = kind;
    snprintf(g->name, sizeof g->name, "%s", name);
    return g;
}
static void amount(const char* name, int now, int need) { Goal* g = put(GOAL_COUNT, name); g->now = now; g->need = need; g->ok = now >= need; }
static void money(int need) { amount("Gold", gold(), need); }
static void done(const char* name, int ok) { put(GOAL_DONE, name)->ok = ok != 0; }
static void village(int p, const char* name, int least) {        /* gone when fewer than this are left */
    Goal* g = put(GOAL_VILLAGE, name);
    g->now = count(p, PERSON); g->ok = g->now < least;
}
static void life(int i, int type, const char* name) {
    Goal* g = put(GOAL_LIFE, name);
    uint32_t o = thing(i);
    if (!there(i, type) || (int16_t)MEM16(o + 0xA0) <= 0) { g->ok = -1; return; }
    g->now = (int16_t)MEM16(o + 0xA0); g->need = (int16_t)MEM16(o + 0xA2);
    if (g->need < g->now) g->need = g->now;
}
static void clock_(const char* name, int seconds) {               /* from the mission's beginning */
    Goal* g = put(GOAL_TIME, name);
    int left = seconds * SECOND - (int)STEP;
    g->now = left > 0 ? (left + SECOND - 1) / SECOND : 0;
}

int goals_mission(void) {
    int m = MEM8(0x5E5CC3);
    return MEM32(G_MODE) == 2 && !quick_on() && !battle_on() && m >= 1 && m <= 30 ? m : 0;
}

const char* goals_now(Goal* g, int* n) {
    const char* say = "";
    int a = AT(0), b = AT(1);
    g_to = g; g_n = 0;
    switch (goals_mission()) {
    case 1:
        say = "Grow your village and your herd.";
        amount("Villagers", count(0, PERSON), 6); amount("Cows", count(0, COW), 4);
        break;
    case 2: say = "Gather more than 10,000 gold."; money(10001); break;
    case 3: say = "Gather 25,000 gold. The Golden Chalice helps a lot."; money(25000); done("Chalice at your flag", a == 1 || b == 1); break;
    case 4:
        say = a == 0 || a == 1 ? "Find the magic key in the north." : a == 2 || a == 5 ? "Take the key to the magic gate in the north west." :
              a == 10 ? "Fetch the goblet behind the gate." : a == 11 ? "It was a fake! Slay the beast that guards the real goblet in the north." : "Take the golden goblet in the north.";
        done("Magic key", a >= 2); done("Gate opened", a >= 10); done("Guardian slain", a >= 15);
        break;
    case 5:
        say = a == 0 ? "Fetch the holy sword in the south west." : a == 1 ? "Destroy the zombie tomb with the holy sword." : "Let the village grow.";
        done("Holy sword", a >= 1); done("Zombie tomb destroyed", a >= 28); amount("Villagers", count(0, PERSON), 11);
        break;
    case 6: say = "Destroy Parpton in the south east. Beware of traps."; village(2, "Parpton", 1); break;
    case 7: say = "Gather more than 26,000 gold."; money(26001); done("Riddle of the two goblets", AT(2) >= 15); break;
    case 8:
        say = "Gather 14,000 gold and destroy Wormton in the south west.";
        if (a >= 5 || b == 1 || b == 5) done("14,000 gold", 1); else money(14000);
        village(1, "Wormton", 1);
        break;
    case 9:
        say = a == 0 ? "Beat the footman who guards the key in the north west." : a == 2 ? "Pick up the magic key." : a == 5 ? "Take the key to the magic gate in the north." : "Lead the apprentice, your wizard, to the temple behind the gate.";
        life(201, PERSON, "Apprentice (your wizard)"); done("Magic key", a >= 5); done("Gate opened", a >= 10);
        break;
    case 10:                                                      /* how is for the tips to tell, not for this */
        say = "Find a way to become invisible to get past the giants, and destroy the tower in the south.";
        if (a >= 1 && a < 5) money(10001);
        if (a >= 7) done("Way into the ruins", 1);
        if (b >= 3) done("Three levers pulled", 1);
        done("Tower of Knowledge", !there(2, 75));
        break;
    case 11: say = "Destroy Bearton in the north west."; village(1, "Bearton", 1); done("Fountain of Youth (extra)", a == 15); break;
    case 12:
        say = a == 0 ? "Free your Bomberman from his island in the north." : a == 1 ? "Lead the Bomberman through the island's temple." : "Blow up the enemy tower in the south west with your Bomberman.";
        life(730, PERSON, "Bomberman"); life(330, 75, "Your own tower"); done("Enemy tower destroyed", !there(1, 75));
        break;
    case 13:
        say = a < 10 ? "Buy the Spell of Plague at the monastery in the south west." : "Let a priest bring the plague to Biggunton in the south east.";
        if (a >= 5 && a < 10) money(10001);
        done("Spell paid for", a == 10 || a == 30); village(2, "Biggunton", 2);
        break;
    case 14:
        say = "Hold out until the curse has passed. Keep 3 villagers and the church.";
        clock_("Curse ends in", 500); amount("Villagers, at least", count(0, PERSON), 3); life(9, 1, "Church");
        break;
    case 15:
        say = there(1770, GATE_) ? "Find the lever in the north that opens the way to Blagton." : "Destroy Blagton in the north east.";
        done("Way to Blagton open", !there(1770, GATE_)); done("Wizard's cave open (extra)", b == 2); village(3, "Blagton", 1);
        break;
    case 16:
        say = a == 0 || a == 2 ? "Find the magic key just north of your village." : a == 5 ? "Take the key to the gate of Blagton in the north." :
              a == 10 || a == 12 ? "Find the second key inside Blagton." : a == 15 ? "Take the second key to Barry's prison." : "Lead Barry home to your Town Hall.";
        clock_("Time left", 1000); life(13, PERSON, "Big Pockets Barry"); done("Gate of Blagton opened", a >= 10); done("Barry freed", a >= 20);
        break;
    case 17:
        say = a == 0 ? "Gather 40,000 gold. The giant's treasure would do it." : a < 8 ? "Gather 40,000 gold, or follow the arrows with the shovel." : "Gather 40,000 gold.";
        money(40000); done("Giant slain (extra)", a >= 1);
        if (a >= 1 && a < 30) amount("Places dug up", a - 1, 7);
        break;
    case 18:
        say = b == 0 ? "Take the cow from Goatton in the north." : "Lead the cow to the healer in the south west.";
        life(1, COW, "The cow"); done("Cow is yours", b >= 1);
        break;
    case 19: say = "Destroy Biggunton and Sykeston."; village(1, "Biggunton", 1); village(2, "Sykeston", 1); break;
    case 20:
        say = a <= 1 ? "Hunt down Fast Fingers Freddy in the south west." : a == 10 ? "Find the hidden key in the west." : a == 15 ? "Take the key to the gate of Freddy's hideaway." : "Take Freddy's gold.";
        done("Freddy is dead", a >= 10); done("Magic key", a >= 15); done("Hideaway opened", a >= 17);
        break;
    case 21:
        say = a >= 2 ? "Destroy Goluckyton in the east." : a == 1 ? "Pull the lever behind the city gate." :
              b == 0 ? "Destroy the wizards guild of Chubbston in the south east." : "Take the new temple to the key, then bring the key to the city gate.";
        done("Wizards guild destroyed", b >= 1); done("City gate opened", a >= 1); done("Lever pulled", a >= 2); village(3, "Goluckyton", 1);
        break;
    case 22:
        say = a == 0 ? AT(3) ? "Bring the Holy Goblet to the monks in the north west." : "Find the Holy Goblet in the east." :
              a == 1 ? "Take the crucifix from the monks." : "Slay Count Drapoga in the east with the crucifix.";
        done("Goblet found", AT(3) || a >= 1); done("Crucifix", a >= 2); done("Count Drapoga", !there(3, 104));
        break;
    case 23: say = "Have over 40,000 gold and 16 cows at the same time."; money(40001); amount("Cows", count(0, COW), 16); break;
    case 24:
        say = a == 29 ? "The Princess is at the church. Bring the Prince." : "Bring the Princess to the church first, and then the Prince.";
        life(698, PERSON, "Prince Lurkio"); life(694, PERSON, "The Princess"); done("Princess at the church", a >= 29); done("Wilberforce joined (extra)", AT(4) >= 1);
        break;
    case 25: {
        static const struct { int i, type; const char* name; } k[] = { { 671, 152, "Knights Guild" }, { 37, 145, "Archers Guild" }, { 2335, 207, "Footmans Guild" } };
        say = "Capture all three guilds with the flag bearer.";
        clock_("Time left", 120); life(66, PERSON, "Flag bearer");
        for (int i = 0; i < 3; i++) put(GOAL_DONE, k[i].name)->ok = !there(k[i].i, k[i].type) ? -1 : MEM8(thing(k[i].i) + 0xF7) == 0;
        break;
    }
    case 26:
        say = a == 0 ? "Find the monk in the south west who can free Thrice Knightly." : a == 25 ? "The monk wants more than 20,000 gold." : a < 27 ? "Bring your wizard to the monk." :
              a == 27 ? "Let the wizard learn to teleport and pull the lever beside Thrice." : a == 28 ? "Lead Thrice to the rocks in the north west." : "Slay the giant Deavo in the north west.";
        life(97, PERSON, "Thrice Knightly");
        if (a >= 15 && a < 27) money(20001);
        done("Thrice freed", a >= 28); done("Rocks cleared", a >= 29); done("Giant Deavo", !there(95, 104));
        break;
    case 27: say = "Destroy Grymton in the south. Leave Gruffton alone."; village(2, "Grymton", 1); break;
    case 28: {
        static const int k[][2] = { { 671, 152 }, { 48, 1 }, { 37, 145 }, { 2335, 207 }, { 144, 69 }, { 29, 86 } };
        int n = 0;
        for (int i = 0; i < 6; i++) n += there(k[i][0], k[i][1]);
        say = a == 0 ? "Get ready for the Dark Lord's army." : "Beat the Dark Lord's army. Lose none of your six buildings.";
        if (a == 0) clock_("Attack in", 80); else village(4, "The Dark Lord's army", 1);
        put(GOAL_COUNT, "Buildings standing"); g[g_n - 1].now = n; g[g_n - 1].need = 6; g[g_n - 1].ok = n == 6 ? 1 : -1;
        break;
    }
    case 29:
        say = b >= 3 ? "Fill the chalice at the well in the north west." : a == 0 ? "Talk to the monk north west of your village." : a == 1 ? "Shoot an arrow at the target in the north east." :
              a == 2 ? "Slay the giant in the south west. Take the shield first." : b == 0 ? "Talk to the second monk in the south east." : b == 1 ? "Bring the lonely monk a woman." : "Take the key to the magic gate in the north.";
        done("Target hit", a >= 2); done("Giant slain", a >= 3); done("Magic gate opened", b >= 3);
        break;
    case 30:
        say = a == 5 ? "Destroy Parpton in the south west." : b == 0 ? "Find the spells in the maze and the ruins in the east." : b == 10 ? "At night, one of yours must die in the circle of flames." : "Take the temple to your village.";
        if (a != 5) { life(8, PERSON, "First wizard"); life(28, PERSON, "Second wizard"); }
        done("Demon summoned", b >= 11); done("Your village found", a == 5); village(2, "Parpton", 1);
        break;
    }
    *n = g_n;
    return say;
}

/* A number in a tip, as (1), is the place of that number on the map beside it. */
static const Advice k_advice[31] = {
[1] = { "Easy", { { 116, 57, "Wild cows" }, { 110, 53, "Silver goblet" } }, {
    "Put down two chickens at once, so that nobody starves, and then a hut.",
    "Children come only while there is room: build one hut after another. If all are built at once, everybody grows old together.",
    "The three wild cows (1) are yours for the taking: choose a villager and click on a cow. Three is not enough, so keep them close together in a fence. They have calves in spring.",
    "A silver goblet lies nearby (2). Carry it to your flag for 5,000 gold.",
    "You need the villagers and the cows at the same moment." } },
[2] = { "Easy", { { 105, 97, "Gold" }, { 127, 69, "Gold" }, { 107, 48, "Potions" } }, {
    "Two treasures lie in the open, in the south (1) and in the south east (2). Walk up to them with a man.",
    "Wolves are about. They like children and calves best: fence the cows in, and send grown men only.",
    "Time is with you: the script gives you 1,000 gold every three minutes, four times.",
    "Do not spend much. A few chickens and one or two huts are enough here.",
    "Potions (3) help whoever is hurt on the way." } },
[3] = { "Easy", { { 96, 18, "Golden Chalice" }, { 115, 100, "Gold" }, { 92, 98, "Gold" }, { 125, 94, "Gold" }, { 136, 88, "Gold" }, { 64, 30, "Gold" }, { 85, 40, "Potion" } }, {
    "The Golden Chalice (1) brings 13,000 gold when it reaches your flag. That is half of the mission.",
    "Wolves guard it. Use your Footmans Guild: three or four footmen first, then one villager to carry it.",
    "Four treasures lie near home: (2), (3), (4) and (5). Get them early.",
    "Another one lies far in the north (6), with a dark wolf beside it.",
    "A guild holds six people. For more, build a second one." } },
[4] = { "Moderate", { { 54, 26, "Magic key" }, { 72, 74, "Magic gate" }, { 68, 85, "False goblet" }, { 47, 13, "Guardian" }, { 40, 10, "Real goblet" }, { 109, 79, "Wild cow" } }, {
    "Take the key (1) in the north first, then carry it to the gate (2).",
    "The goblet behind the gate (3) is a fake, among mines, oil and three zombies. But somebody has to walk up to it, or the mission does not go on. Send one man, not all.",
    "Then the guardian (4) must die. Bring five or six footmen.",
    "The way to the real goblet (5) opens only after that. Whoever reaches it wins.",
    "Feed the village first. There is no hurry in this mission." } },
[5] = { "Moderate", { { 52, 98, "Holy sword" }, { 74, 37, "Zombie tomb" }, { 79, 39, "Gold" }, { 83, 67, "Gold" } }, {
    "Every night zombies come out of the tomb (2) to the east side of your village. Post some footmen there while you build.",
    "Six footmen guard the holy sword (1), and your own two are not enough. Another army can take it and march straight on to the tomb.",
    "Only the holy sword breaks the tomb: other blows do nothing. Let a footman carry it and the others keep the zombies off him.",
    "Hold Ctrl and click on the tomb to strike it.",
    "The briefing says 10 people, but the game counts 11. Build huts while the soldiers are away.",
    "Do not turn every man into a soldier: without couples there are no children.",
    "The gold beside the graveyard (3) and in the south (4) pays for it." } },
[6] = { "Moderate", { { 132, 66, "Parpton" }, { 110, 93, "Scroll, ogre" }, { 28, 81, "Gold" }, { 44, 60, "Gold" }, { 81, 98, "Gold" } }, {
    "Your wizard throws fireballs, but he is frail. Keep him behind the footmen.",
    "Parpton (1) has two knights and can train more fighters. Come with six footmen or more, and all together.",
    "The ground on the way is full of traps and mines. The scroll of Detect Traps (2) shows them, but an ogre sits beside it.",
    "Take the gold with care: something wakes up when you reach (3) and (5).",
    "Have farm, bakery and huts running before the war begins." } },
[7] = { "Moderate", { { 113, 84, "Gold goblet" }, { 117, 80, "Silver goblet" }, { 123, 68, "Goblet" }, { 124, 130, "Gold" }, { 98, 93, "Gold" }, { 125, 71, "Gold" }, { 122, 73, "Flame trap" } }, {
    "The riddle: change the two goblets around. Bring the gold one (1) to the place of the silver one (2), and the silver one to the place of the gold one. Treasure appears just south of them.",
    "A third goblet (3) is worth 5,000 gold at your flag.",
    "Three treasures lie in the open: (4), (5) and (6). Mind the flame trap (7), and the oil around it.",
    "Two zombies walk the woods north east of home. Bring a few footmen.",
    "You need over 26,000. Messages at 15,000 and 24,000 tell you how close you are." } },
[8] = { "Moderate", { { 53, 148, "Wormton" }, { 16, 99, "Wild cows" }, { 12, 81, "Gold" }, { 34, 123, "Gold" }, { 41, 43, "Gold" }, { 80, 70, "Gold" }, { 53, 140, "Gold" } }, {
    "You need both: 14,000 gold once, and nobody left alive in Wormton (1). Once you have had the gold, you may spend it.",
    "Wormton starts with two men, two women and no soldiers. An early strike with four to six footmen is much easier than a late one.",
    "The treasures (3) to (7) bring most of the money. (4) and (7) lie on the way to Wormton.",
    "Three wild cows graze in the west (2).",
    "You own a church and a priest: let him heal, and keep him at home." } },
[9] = { "Moderate", { { 119, 159, "Magic key" }, { 98, 102, "Magic gate" }, { 82, 96, "Temple" }, { 132, 94, "Fireball" }, { 121, 94, "Mines" }, { 133, 98, "Mines" } }, {
    "The apprentice is the wizard you start with: press R to find them. If they die, all is lost, so leave them at home until the gate is open and the road is clear.",
    "A footman of Wormton guards the key (1). The wall around it opens when he is dead. Bring six footmen or more.",
    "Then carry the key to the gate (2) in the north.",
    "Zombies wait in the north, some of them right before the temple (3). Kill them first.",
    "There are mines at (5) and (6) and hidden traps beside the road. Go first with a soldier, and lead your wizard where they walked, to the temple (3).",
    "The scroll (4) teaches your wizard Fireball." } },
[10] = { "Hard", { { 144, 69, "Monk" }, { 81, 78, "Dig here" }, { 72, 87, "Lever" }, { 71, 74, "Lever, sword" }, { 61, 65, "Lever" }, { 97, 55, "Cloak" }, { 162, 131, "Tower" } }, {
    "Save up first: the monk (1) wants more than 10,000 gold. Take the shovel from him.",
    "With the shovel, dig at (2). That opens the ruins in the north west.",
    "Fetch the holy sword at (4): a zombie tomb and bats are in there.",
    "Pull the levers (3), (4) and (5). The third opens the gate to the temple, and the temple leads to the cloak of invisibility (6).",
    "Six giants stand near the tower (7). Do not fight them: whoever wears the cloak walks past them.",
    "Hold Ctrl and click on the tower to strike it. When it falls, you have won." } },
[11] = { "Moderate", { { 36, 68, "Bearton" }, { 58, 9, "Magic key" }, { 50, 22, "Fountain" }, { 99, 36, "Wild cows" }, { 35, 11, "Gold" }, { 98, 88, "Demon" } }, {
    "From here on you can build a church, an Archers Guild and a Knights Guild. The Knights Guild needs the Archers Guild first.",
    "Four or five knights with a priest behind them are enough for Bearton (1), if you go early.",
    "If they come first, meet them at home. Priests heal your men there.",
    "The key (2) opens the way to the Fountain of Youth (3), which makes your men fresh again. You can win without it.",
    "Beware of the demon (6) south of your village. It goes for anyone within 12 squares, and nothing hurts it: build and fight well away from it. Taking the key sets it loose.",
    "Three wild cows (4) and gold (5) wait in the north." } },
[12] = { "Hard", { { 24, 44, "Bomberman" }, { 32, 42, "Pad" }, { 92, 45, "Temple" }, { 56, 41, "Your tower" }, { 55, 128, "Enemy tower" }, { 103, 138, "Bomber cave" }, { 97, 57, "Trees to cut" } }, {
    "As soon as the mission starts, send your knights straight down to the cave (6) and attack any bomber they meet. The first one comes out within seconds.",
    "Leave some knights beside the cave: more bombers follow, and they want your tower (4).",
    "To get to your Bomberman (1), find the circle of trees in the east, past the water. Inside is a temple (3). Ogres and wasps are near: send knights.",
    "Cut a way in at (7): with a knight chosen, hold Ctrl and click on a tree. One tree is enough.",
    "Right click on the temple, and it takes your knight to the island. Stand on the pad (2) to open the Bomberman's walls, then bring him back through the island's temple.",
    "Clear the guards away from the enemy tower (5) before the Bomberman goes near.",
    "Hold Ctrl and click on the tower with the Bomberman. If he dies earlier, the mission is lost.",
    "Save before each of these steps." } },
[13] = { "Moderate", { { 65, 156, "Monk" }, { 60, 157, "Scroll" }, { 73, 27, "Biggunton" }, { 44, 57, "Gold" }, { 52, 83, "Gold" }, { 28, 96, "Gold" }, { 58, 98, "Gold" } }, {
    "The monk (1) wants more than 10,000 gold. You begin with exactly 10,000, so pick up a treasure on the way: (4), (5), (6) or (7).",
    "Wolves, wasps and mines are on the road south, so send two or three footmen together.",
    "Anybody can take the scroll (2): right click on it. Then all your priests know the spell, so they can stay home until then.",
    "Send a priest to Biggunton (3) to cast Cause Plague on their people. They pass it on to each other.",
    "Go early: Biggunton is still small then. A second priest makes it quicker.",
    "You win when only one of them is left. Keep your sick priest away from home." } },
[14] = { "Hard", { { 112, 67, "Church" }, { 71, 21, "Zombie tomb" }, { 77, 95, "Zombie tomb" }, { 112, 15, "Holy sword" }, { 58, 69, "Gold" } }, {
    "You only have to last. Do not go out to win a war.",
    "Train a priest first: he heals and cures. Then a builder, to mend the church (1).",
    "Let people live a little apart, in two or three groups. Sickness goes from one to the next.",
    "Keep the two footmen near the church, and hold back enough gold to train more.",
    "Two tombs (2) and (3) send zombies. The holy sword (4) could end that, but it is a long way: only for the brave.",
    "Three villagers and the church must be left. Count priests and soldiers as well." } },
[15] = { "Hard", { { 98, 82, "Lever: way" }, { 170, 94, "Way opens" }, { 125, 56, "Lever: cave" }, { 115, 142, "Wizard's cave" }, { 118, 123, "Goblet, ogres" }, { 153, 65, "Blagton" } }, {
    "Two levers are hidden in the north. The one at (1) opens the way to Blagton (2) and is the one you need.",
    "The other lever (3) opens the wizard's cave (4). Three ogres live inside, with gold, a goblet (5) and the scroll of Detect Traps.",
    "The goblet is worth 6,000 gold at your flag.",
    "Detect Traps is worth it: mines and spikes lie right behind (2).",
    "Your Wizards Guild stands already. A wizard with fireballs behind six or more footmen does well.",
    "Blagton (6) has eight footmen and two archers. Show yourself, step back, and let them come to you." } },
[16] = { "Hard", { { 78, 101, "First key" }, { 36, 34, "Gate" }, { 24, 9, "Second key" }, { 21, 26, "Barry's gate" }, { 19, 31, "Barry" }, { 78, 71, "Ambush" }, { 91, 117, "Town Hall" } }, {
    "The clock runs from the start. Build only what you need: Archers Guild, Knights Guild and a church.",
    "Fetch the first key (1) while the guilds are being built. It is close.",
    "Four to six knights and a priest can break into Blagton (2) and take the second key (3).",
    "Do not open Barry's gate (4) before the village around it is beaten: he is weak, and if he dies you lose.",
    "Three knights appear at (6) when he is free. Let your own go ahead of him on the way home.",
    "He must reach the Town Hall (7) before the time is up. Leave some minutes for the walk." } },
[17] = { "Hard", { { 128, 88, "Giant" }, { 113, 89, "Shovel" }, { 127, 96, "First dig" }, { 146, 92, "Second" }, { 148, 105, "Third" }, { 140, 102, "Fourth" }, { 138, 74, "Fifth" }, { 148, 78, "Sixth" }, { 180, 109, "Treasure" } }, {
    "The treasure is worth 30,000 gold. With it the mission is nearly done.",
    "The giant (1) must die first. Archers and knights together, with a priest behind them, are safest.",
    "Take the shovel (2) and dig at each place in turn, from (3) to (9). The order matters.",
    "One man with the shovel is enough. Bats and wasps are about, so send guards along.",
    "You can also earn it: a big, happy village with a Town Hall and a taxman. That takes much longer.",
    "Leave some space between buildings, in case of fire." } },
[18] = { "Hard", { { 95, 24, "The cow" }, { 106, 20, "Goatton" }, { 152, 115, "Healer" }, { 90, 55, "Wolf den" }, { 142, 94, "Wolf den" }, { 132, 98, "Dark wolves" }, { 139, 114, "Wasps" } }, {
    "Clear the road first and fetch the cow after that: if she dies, you lose.",
    "Wolves come out of dens at (4), (5) and (6) again and again. Leave footmen at (5) and (6).",
    "Wasps (7) are right beside the healer (3). Kill them early.",
    "Goatton (2) has five footmen. Take ten or more of your own and beat them before you touch the cow (1).",
    "Then one man claims her, and she follows him. Soldiers in front and behind, and walk slowly.",
    "She has to be close to the healer, inside his fence. Open the gate, or break a fence with Ctrl and a click.",
    "Easy mode has fewer and weaker wolves here." } },
[19] = { "Hard", { { 88, 44, "Biggunton" }, { 26, 62, "Sykeston" }, { 64, 129, "Wild cows" } }, {
    "Rush. The first enemy archer can be at your village before the third season is over, and footmen follow soon after.",
    "Live on chickens only. Leave cows, bread and more huts for later.",
    "A Builders Guild, a church, an Archers Guild and a Knights Guild, in that order, cost 7,200 of your 8,000 gold. The rest is for chickens (200) and training (150 a man).",
    "The priest is as important as the knight. Fire and sickness come early, and he ends both and heals wounds. Train him as soon as the church stands.",
    "The Knights Guild needs the Archers Guild first. One strong knight, with the priest behind him, fends off the next attacks. There is no Wizards Guild here.",
    "Only then let the village grow, and claim the four wild cows (3).",
    "Biggunton (1) and Sykeston (2) start with five people each and no soldiers. Take one at a time, with two or three knights, and leave a guard at home." } },
[20] = { "Moderate", { { 57, 113, "Freddy" }, { 49, 51, "Magic key" }, { 24, 131, "Hideaway" }, { 41, 133, "Traps" }, { 79, 123, "Gold" }, { 48, 125, "Gold" } }, {
    "After 15 seconds Freddy steals 3,000 gold. Spend some before that, for a guild.",
    "He is an archer (1), with five footmen around him. Knights with a priest, or horsemen, can catch him.",
    "A wizard with Lightning strikes him from far away.",
    "Only when he is dead does the key (2) count. It is in the west, north of his hideaway.",
    "Take it to the gate (3). Fire and spikes lie before it (4): walk around them.",
    "Whoever reaches the gold behind the gate wins the mission." } },
[21] = { "Hard", { { 163, 130, "Chubbston" }, { 171, 110, "Key" }, { 97, 80, "City gate" }, { 93, 78, "Lever" }, { 78, 101, "Second gate" }, { 111, 64, "Goluckyton" } }, {
    "Go for Chubbston (1) first. It has only four people at the start, but its wizards get dangerous.",
    "When its wizards guild is destroyed, a temple appears there. It leads to the island with the key (2). A demon may wake: have soldiers ready.",
    "Bring the key to the city gate (3), then pull the lever (4) behind it. That opens the second gate (5).",
    "Goluckyton (6) has four knights and a priest. Build knights and priests of your own.",
    "Spikes lie south of the town. Let the enemy come to you across them.",
    "Do not leave your village empty. Both towns send soldiers." } },
[22] = { "Hard", { { 120, 81, "Temple" }, { 164, 64, "Island" }, { 143, 65, "Holy Goblet" }, { 59, 108, "Monks" }, { 56, 103, "Crucifix" }, { 148, 124, "Drapoga" }, { 124, 97, "Hidden place" } }, {
    "The Holy Goblet (3) lies on an island. The temple (1) takes you there (2).",
    "Mines and spikes lie between (2) and (3). A wizard who can Detect Traps goes first.",
    "Carry the goblet to the monks (4). They then let you have the crucifix (5).",
    "The crucifix is what kills Count Drapoga (6). Give it to a strong man, a knight for example, and let him strike.",
    "Priests with him, and others to draw the vampire away, help a lot.",
    "Wolves and bats keep coming in the west and in the middle of the land. Do not walk alone.",
    "Something is hidden at (7)." } },
[23] = { "Hard", { { 146, 68, "Wild cows" }, { 95, 32, "Wigginston" }, { 87, 34, "Their gold" }, { 104, 32, "Their cows" }, { 173, 54, "Gold" }, { 70, 12, "Holy sword" }, { 176, 53, "Zombie tomb" } }, {
    "Eight wild cows (1) are close to home. With your three that makes eleven, so claim them at once, with a guard.",
    "The rest are born in spring. Keep them together in small pens with a gate, safe from wolves.",
    "Wigginston (2) keeps fifteen piles of gold in a pen (3) and four cows (4). Knights can take both.",
    "Both counts must be right together: over 40,000 gold and 16 cows. Do not go shopping near the end.",
    "The holy sword (6) destroys the tomb (7) beside the gold (5).",
    "Taxes and a farm bring the rest. Keep people happy, or they die earlier." } },
[24] = { "Hard", { { 63, 78, "Prince" }, { 159, 65, "Princess" }, { 112, 101, "Church" }, { 169, 118, "Wilberforce" }, { 124, 74, "Temple" }, { 104, 79, "Temple" }, { 106, 115, "Knights" }, { 131, 85, "Fire, spikes" }, { 78, 99, "Ambush" } }, {
    "Both must live. The Princess (2) has to reach the church (3) first, and only then does the Prince (1) count.",
    "Send her knights ahead, never her. Zombies wait just south of her.",
    "Wilberforce (4) is in the south. He joins you when somebody reaches the rock beside him, and the scroll near him teaches Detect Traps.",
    "Fire and spikes (8) lie between her and the church. The two temples (5) and (6) belong together and shorten the way.",
    "Seven dark wolves are close to the Prince, and archers ambush him at (9). Bring his knights through first.",
    "Seven enemy knights stand beside the church (7). Put all of yours together before you fight them.",
    "Save after every fight." } },
[25] = { "Hard", { { 106, 78, "Knights Guild" }, { 98, 75, "Archers Guild" }, { 103, 69, "Footmans Guild" }, { 113, 87, "Traps" }, { 104, 89, "Traps" }, { 116, 77, "Fire" } }, {
    "Two minutes, from the very beginning. Know your way before you start, and save at once.",
    "The flag bearer takes a guild by walking up to it. Do not attack the guilds: a destroyed one loses the mission.",
    "Fire, oil and spikes guard the gaps in the wall: (4), (5) and (6). Let one footman run through first to set them off.",
    "Then all your fighters go in together. Nine knights and six archers are inside.",
    "Draw the defenders away to one side, and let the flag bearer slip in behind with your horsemen.",
    "The guilds are close together: (1), (2), (3), in any order." } },
[26] = { "Hard", { { 161, 130, "Monk" }, { 156, 136, "Scroll" }, { 144, 85, "Lever" }, { 139, 86, "Thrice" }, { 79, 26, "Rocks" }, { 75, 12, "Deavo" }, { 112, 67, "Holy sword" } }, {
    "Visit the monk (1). He sells a spell for more than 20,000 gold, and he wants to see a wizard: build a Wizards Guild.",
    "The wizard takes the scroll (2) and learns to teleport. With that he gets to the lever (3), which frees Thrice Knightly (4).",
    "If Thrice dies, you lose. Keep a priest beside him, and let others fight the wolves.",
    "Lead him to the rocks in the north west (5). He clears them away.",
    "Then the giant Deavo (6) can be reached. His death wins the mission. Archers and wizards strike him from far away.",
    "The holy sword (7) destroys the zombie tomb south west of your village.",
    "Earn the gold in peace first: you begin with 15,000." } },
[27] = { "Hard", { { 166, 158, "Grymton" }, { 132, 76, "Gruffton" }, { 85, 51, "Fireball" } }, {
    "Leave Gruffton (2) alone. While it stands, Grymton (1) has somebody else to fight. When it is destroyed, more enemies come for you.",
    "The scroll (3) close to your village teaches Fireball to a wizard.",
    "Grymton starts with knights and archers and its own Knights Guild. Do not come with footmen alone.",
    "Six knights, or horsemen from the stables, with two priests and a wizard are a good army.",
    "Traps lie on the straight road south and before the town. A wizard who can detect them should go along.",
    "Keep an army at home as well, until the attack begins." } },
[28] = { "Hard", { { 96, 54, "Footmen" }, { 88, 81, "Archers" }, { 120, 74, "Archers" }, { 110, 101, "Horsemen" }, { 126, 86, "Knights" }, { 101, 94, "Footmen" }, { 121, 95, "Knights" } }, {
    "You have 80 seconds before the attack. Pause and look around first, and save.",
    "All your guilds stand already, and you have twelve men: train at once. Two or three wizards, one or two priests, the rest knights.",
    "They come from all sides, (1) to (7). Most come from the south.",
    "Flame traps and spikes in the gaps of the wall stop many of them. You can build both here.",
    "Wizards with Lightning behind the wall do the most harm.",
    "All six buildings must stand to the end. Keep the priest and a builder in the middle.",
    "Do not chase anybody out of the castle." } },
[29] = { "Hard", { { 78, 63, "Monk" }, { 50, 63, "Fire ring" }, { 125, 11, "Target" }, { 91, 103, "Giant" }, { 146, 48, "Lonely monk" }, { 90, 30, "Magic gate" }, { 19, 51, "Holy well" } }, {
    "Speak to the first monk (1), then fetch the ring of fire protection (2). The ground shows the safe way through.",
    "An archer who wears the ring can walk through the fire to the target (3) and shoot at it.",
    "That uncovers a shield close by. Whoever fights the giant (4) should carry it, with priests behind.",
    "When the giant is dead, the Holy Chalice lies near him. Keep it safe.",
    "The second monk (5) is lonely: bring him a woman. He gives you the key.",
    "The key opens the gate (6). Carry the chalice through it to the holy well (7).",
    "A strong village first helps with all of it: church, Archers Guild, Knights Guild." } },
[30] = { "Hard", { { 146, 88, "Detect Traps" }, { 137, 50, "Lightning" }, { 164, 59, "Ruins" }, { 151, 67, "Temple" }, { 17, 61, "Your village" }, { 12, 105, "Zombies" }, { 44, 133, "Parpton" }, { 52, 104, "Ring" } }, {
    "Your wizards must live through the maze. Knights in front, wizards behind, and save often.",
    "Two scrolls lie in the maze: Detect Traps (1) and Lightning (2). Take both. The first shows the spikes and the fire.",
    "At the ruins (3), one of your own must die on the dark altar at night. Lightning does it.",
    "The demon that comes fights for whoever called him. Then the temple (4) opens the way to your village (5).",
    "There you have huts, a church and a bakery. Build up quietly: all guilds are open to you.",
    "Parpton (7) is the strongest town of all: seven knights, six archers, horsemen and three wizards. Do not hurry.",
    "The scroll at (6) teaches a wizard to raise zombies, and a ring of absolute power lies at (8)." } },
};
const Advice* goals_advice(int mission) { return mission >= 1 && mission <= 30 ? &k_advice[mission] : NULL; }
