/* Who a villager is, for the page about one (ddraw.c): the makers painted it,
 * left room for a name in everybody (+0x40, +0x4C) and never came to either.
 * Nothing here changes the world. */
#include "bb.h"
#include "recomp_funcs.h"
#include <stdio.h>
#include <string.h>

#define KIND(o) MEM8((o) + 0xF4)
static uint32_t number(uint32_t o) { return (o - MEM32(0x553F90)) / 314; }
/* Always the same for the same villager, whoever looks. */
static uint32_t mix(uint32_t a) { a ^= a >> 16; a *= 0x45D9F3Bu; a ^= a >> 13; a *= 0x2C1B3C6Du; return a ^ a >> 16; }

void who_name(uint32_t o, char* to, int less) {      /* less: 1 without the title, 2 without the family */
    static const char* const he[] = { "Osbert", "Wilfram", "Godrick", "Ulf", "Mungo", "Cuthbert", "Egbert", "Grimbald", "Dunstan", "Wibbald", "Hogarth", "Oswin",
        "Thrupp", "Bodkin", "Aldous", "Snorri", "Barnaby", "Fulk", "Gumbold", "Wulfric", "Odo", "Cedric", "Humphrey", "Botolph", "Norbert", "Piers", "Rumbold", "Tobias", "Ethelred", "Hubert", "Gilbert", "Crispin" };
    static const char* const she[] = { "Griselda", "Mildred", "Ermintrude", "Hildegard", "Wilfreda", "Gertrude", "Brunhilda", "Agatha", "Ethel", "Philippa", "Winifred", "Edith",
        "Matilda", "Dorcas", "Prudence", "Gunnora", "Beatrix", "Cunegund", "Hawise", "Isolde", "Maud", "Petronella", "Rowena", "Tabitha", "Ursula", "Avice", "Clotilda", "Drusilla", "Gwendolyn", "Lettice", "Olga", "Sybil" };
    static const char* const last[] = { "Turnipson", "Mudwallow", "the Damp", "Cowtickler", "Ploughbottom", "the Unwashed", "Beetroot", "Bogwhistle", "Gravybeard", "Hogsnorter", "Butterknuckle", "the Fairly Brave",
        "Wormwobble", "Cabbagehead", "Dungworthy", "the Late", "Swampsniffer", "Picklethwaite", "Mouldycrust", "the Loud", "Goosechaser", "Haystacker", "Onionbreath", "Thistlebum", "the Second Best", "Eggwhisk", "Clodhopper",
        "Fleabottom", "Leekington", "the Lost", "Stumblewick", "Hedgeborn", "Muckraker", "Parsnip", "the Sleepy", "Toadlicker", "Wafflebeard", "Crumpet", "the Itchy", "Nettlepants" };
    uint32_t h = mix(number(o) + 77);
    int k = KIND(o), woman = k == 2 || k == 12 || k == 14;
    char title[40];
    uint32_t of = MEM32(o + 0x30), top = MEM32(0x553F90);        /* a wife has her husband's, as the game's wedding has it */
    if (!(woman && MEM32(o + 0x9C) & 0x20000000 && of >= top && of < top + 314 * 4096 && (of - top) % 314 == 0 && (KIND(of) == 1 || KIND(of) == 11))) of = o;
    const char* l = last[(mix(number(of) + 77) >> 8) % (sizeof last / sizeof last[0])];
    guest(sub_00452C60, o, 1, (uint32_t[]){ 0x6033D8 });       /* Mr, Mrs, Sir, Father, Master, Miss: the game's own */
    strncpy(title, (const char*)PTR(0x6033D8), sizeof title - 1);
    title[sizeof title - 1] = 0;
    if (woman && !strncmp(l, "Gravybeard", 10)) l = "Gravyspoon";
    if (woman && !strncmp(l, "Wafflebeard", 11)) l = "Waffleiron";
    const char* first = (woman ? she : he)[h % 32];
    if (less == 1) sprintf(to, "%s %s", first, l);
    else if (less) sprintf(to, "%.12s %s", title, first);
    else sprintf(to, "%.12s %s %s", title, first, l);
}

static const char* typed(uint32_t type) { return (const char*)PTR(0x663538 + 914 * type); }
void who_work(uint32_t o, char* to) {
    int k = KIND(o);
    const char* s = build_soldier(o);
    if (!s) s = k == 11 || k == 12 ? "resting, at that age" : k == 13 || k == 14 ? "getting into trouble" : k == 17 ? "bomber" : (const char*)PTR(0x5E5F04 + 292 * (k - 1));
    if (k == 1 || k == 2) {
        uint8_t job = MEM8(o + 0xFC);
        s = job == 1 ? "harvester" : job == 2 ? "apple picker" : job == 4 ? "milker" : job == 5 ? "builder" : job == 8 ? "gravedigger" : s;
    }
    strcpy(to, s);
}
void who_where(uint32_t o, char* to, int less) {
    uint32_t best = 0;
    int far_ = 9;
    for (uint32_t q = MEM32(0x554F98); q; q = MEM32(q + 4)) {
        uint32_t t = MEM8(q + 0xD4);
        int dx = abs(MEM8(q + 0xD8) - MEM8(o + 0xD8)), dy = abs(MEM8(q + 0xD9) - MEM8(o + 0xD9)), d = dx > dy ? dx : dy;
        if (d < far_ && (MEM32(0x663578 + 914 * t) || t == 98 || t == 143) && *typed(t) > ' ') far_ = d, best = q;
    }
    if (!best) strcpy(to, "out in the wild");
    else sprintf(to, "%s%.30s", less ? "" : far_ <= 3 ? "by the " : "near the ", MEM8(best + 0xD4) == 98 ? "village flag" : typed(MEM8(best + 0xD4)));
}
/* The game has three, without a name: a mild one, a slow one, and a deadly one. */
void who_ill(uint32_t o, char* to) {
    static const char* const ill[] = { "none", "the Sniffles", "the Staggers", "the Green Lurgy" };
    int k = MEM8(o + 0x11E), hp = (int16_t)MEM16(o + 0xA0), most = (int16_t)MEM16(o + 0xA2);
    strcpy(to, k > 0 && k < 4 ? ill[k] : k ? "something odd" : hp * 3 < most ? "none, but badly hurt" : hp * 3 < most * 2 ? "none, but wounded" : MEM8(o + 0xCE) >= 88 ? "none, just old" : ill[0]);
}
/* What the clouds of the game's `thoughts` show: 2 bread, 5 sun, 6 a cloud before it, 7 a heart, 11 water, 12 a storm. */
int who_thinks(uint32_t o, char* to) {
    int food = MEM8(o + 0x100), drink = MEM8(o + 0x101), glad = MEM8(o + 0x111), young = MEM8(o + 0xCE) < 12, n = (int)(mix(number(o) + 5) % 3), cloud;
    const char* s;
#define ONE(...) (((const char* const[]){ __VA_ARGS__ })[n])
    if ((int16_t)MEM16(o + 0xA0) * 3 < (int16_t)MEM16(o + 0xA2)) cloud = 12, s = ONE("Ow. Ow. Ow.", "Is that light at the end meant to be there?", "It is only a flesh wound");
    else if (MEM8(o + 0x11E)) cloud = 12, s = ONE("Perhaps leeches would help", "I should not have licked that", "Everything is going round");
    else if (food < 0x20) cloud = 2, s = ONE("I could eat a horse, cart and all", "My belly is louder than the bell", "Is grass food?");
    else if (drink < 0x20) cloud = 11, s = ONE("My tongue is a dry old boot", "Even the puddle looks tasty", "Water! Or ale. Ale, really");
    else if (MEM8(o + 0x108)) cloud = 7, s = ONE("I am eating for two now", "It kicks like a cow", "If it is a boy, we name it after the pig");
    else if (young) cloud = glad < 0x40 ? 6 : 5, s = glad < 0x40 ? ONE("Nobody ever plays with me", "It is not fair", "I want a dog") : ONE("When I am big I will be a wizard", "I put a frog in the well", "Are we there yet?");
    else if (glad < 0x20) cloud = 12, s = ONE("I will run away and join the wolves", "Whose idea was this village?", "Everything is awful, thanks for asking");
    else if (glad < 0x40) cloud = 6, s = ONE("It was better in the old days", "Taxes. Always taxes", "It could be worse. It will be");
    else if (MEM8(o + 0x113) > 0x14 && KIND(o) <= 2) cloud = 7, s = KIND(o) == 2 ? ONE("That one has nice, strong elbows", "A baby would be nice. Or a goat", "Did he just wink at me?") : ONE("She smiled at me! Or she had a toothache", "I should wash. This year, even", "A son could do all my digging");
    else cloud = 5, s = ONE("Life is good, and mostly mud", "What a lovely day for turnips", "I have not trodden in anything all day");
#undef ONE
    strcpy(to, s);
    return cloud;
}
/* The page's eight gauges, 0 to 255: health, fitness, spell power; food, drink, wish for children; speed, law. */
int who_gauge(uint32_t o, int i) {
    static const uint16_t at[] = { 0, 0x11B, 0x109, 0x100, 0x101, 0x113, 0x10B, 0x10D };
    int most = (int16_t)MEM16(o + 0xA2), v;
    if (!i) { v = most > 0 ? (int16_t)MEM16(o + 0xA0) * 255 / most : 0; return v < 0 ? 0 : v > 255 ? 255 : v; }
    v = MEM8(o + at[i]);
    if (i == 5) v *= 7;                    /* from 20 on they look for somebody */
    return v > 255 ? 255 : v;
}
/* What they do, from the game's own code. Fitness: harm (0x4508DA), age (0x4434F6)
 * and illness (0x4435D4). Spell power: 0x453140. Food and drink: 0x4432E8 on.
 * Children: 0x446300. Speed: 0x438420. Law: theft (0x441F60) and blows (0x4491EE). */
void who_tell(uint32_t o, int i, char* to) {
    int k = KIND(o), v = who_gauge(o, i), pct = (v * 100 + 127) / 255, part = MEM8(0x5E5EFF + 292 * k);
    const char *what = "", *now = "";
    switch (i) {
    case 0:
        what = "Health %d%%. When it is gone, they die. Wounds, illness, hunger and thirst take it away.";
        now = v < 85 ? "Badly hurt: keep this one out of trouble!" : v < 170 ? "Wounded, but still standing." : v < 250 ? "Only a scratch or two." : "Nothing wrong here.";
        if (v >= 85 && squad_guards(o)) now = "On guard: steps out to help, then comes back here.";
        break;
    case 1:
        what = "Fitness %d%%. Food, drink and a home keep it up; ale wears it down.";
        now = v < 0x60 ? "Weak: everything that hurts, hurts more." : v > 0x84 ? "Tough: takes less harm, ages slower and gets over illness sooner." : "Neither weak nor tough. More of it means less harm and quicker recovery.";
        break;
    case 2:
        what = "Spell power %d%%. Every spell uses some of it up, and it slowly comes back.";
        now = k <= 2 || (k >= 11 && k <= 14) || k == 17 || k == 7 ? "This one knows no spells, so it is never used." : v < 64 ? "Too tired for all but the smallest spells." : v < 200 ? "Has some left." : "Ready to cast.";
        break;
    case 3:
        what = "Food %d%%. It runs down until they eat: bread, eggs, milk or meat.";
        now = v < 0x10 ? "Starving, and losing health!" : v < 0x20 ? "Hungry, and unhappy about it." : v <= 0x40 ? "Will want a bite soon." : "Well fed, and the happier for it.";
        break;
    case 4:
        what = "Drink %d%%. It runs down until they drink: water, milk or ale.";
        now = v < 0x10 ? "Dying of thirst, and losing health!" : v < 0x20 ? "Thirsty, and unhappy about it." : v <= 0x40 ? "Will want a drink soon." : "Not thirsty, and the happier for it.";
        break;
    case 5:
        what = "Wish for a child. It grows with time, and a couple needs a home of their own.";
        now = MEM8(o + 0x108) ? "A child is on the way." : k == 13 || k == 14 ? "Far too young for that." : part != 1 && part != 2 ? "Not for this one." : MEM8(o + 0x113) >= 0x14 ? "Would like one now." : "Not just yet.";
        break;
    case 6:
        what = "Speed %d%%: how fast they walk. On a path everybody is quicker.";
        now = v < 96 ? "One of the slow ones." : v < 160 ? "Walks like most people do." : "Quick on their feet.";
        break;
    case 7:
        what = "Honesty %d%%. Happy villagers and fair prices raise it, misery lowers it.";
        now = v < 0x30 ? "Trouble: may steal, and even strike a neighbor!" : v < 0x3F ? "Tempted: may take things without paying." : "Pays for everything and leaves the neighbors in peace.";
    }
    sprintf(to, what, pct);
    strcat(to, "\n");
    strcat(to, now);
}
