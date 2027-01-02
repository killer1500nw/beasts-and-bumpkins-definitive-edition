#!/usr/bin/env python3
"""Beasts & Bumpkins lift driver: game/BEASTS.EXE -> src/recomp/gen/.

One PE image (MSVC 4.2, linker 4.20, unpacked), lifted whole with pcrecomp's
drive32. The output is derived from the game and is never distributed.

    python run_lift.py [--catalog]     (--catalog: find the functions again)
"""
import glob, hashlib, json, os, re, subprocess, sys, time
HERE = os.path.dirname(os.path.abspath(__file__))
PC = os.environ.get('PCRECOMP') or os.path.join(HERE, 'third_party', 'pcrecomp')
if not os.path.isdir(os.path.join(PC, 'tools', 'lift')):
    sys.exit('pcrecomp is missing: git submodule update --init, or set PCRECOMP to a checkout')
sys.path[:0] = [os.path.join(PC, 'tools', d) for d in ('lift', 'pe', 'disasm')]
from drive32 import lift_image                 # noqa: E402

EXE = os.path.join(HERE, 'game', 'BEASTS.EXE')
MD5 = '2d2852fcb22e6f65a0cf3415abaf4411'
CATALOG = os.path.join(HERE, 'work', 'functions.json')
SEEDS = os.path.join(HERE, 'tools', 'seeds.json')     # entries only a run finds
OUT = os.path.join(HERE, 'src', 'recomp', 'gen')
ENTRY = 0x0046D3D0


# Widescreen (src/runtime/ddraw.c): what the game draws at the right edge of a
# 640 wide map, moved by bb_extra; and its top bar made as wide as the view.
PATCHES = [
    (0x0040BF76, '0x27Fu', '0x27Fu + bb_extra'), (0x0040BF9B, '0x280u', '0x280u + bb_extra'),
    (0x0040BFA2, '0x27Fu', '0x27Fu + bb_extra'),                     # the season's sign
    (0x0041E600, 'MEM32(0x5F90E8)', 'bb_box_y()'),
    (0x0040BF39, 'sub_0041E440', 'bb_news'), (0x0040BF7F, 'sub_0042FD90', 'bb_season'),                       # in the bar's corner (ddraw.c)
    (0x0040B2D1, 'sub_0041DED0', 'bb_lines'), (0x0040B806, 'sub_0041DED0', 'bb_lines'), (0x0040C51B, 'sub_0041DED0', 'bb_lines'),   # messages, in the middle
    (0x0042AE5A, '0x258u', '(0x258u + bb_extra)'), (0x0042AE6A, '0x280u', '(0x280u + bb_extra)'),   # its hint
    (0x0040BEF7, 'RECOMP_CALL', 'bb_bar_begin(1); RECOMP_CALL', 'bb_bar_end(1); RECOMP_CALL(bb_bar_food);'),   # the top bar (ddraw.c)
    (0x0040C009, 'RECOMP_CALL', 'bb_bar_begin(0); RECOMP_CALL', 'bb_bar_end(0);'),   # the money on it, digit by digit
    (0x0040C022, 'ecx = 0x00559128u;', 'bb_bar_money(); ecx = 0x00559128u;'),
    (0x004058DD, 'sub_00419D80', 'bb_bar_click'),   # clicks on it
    (0x0042AEF2, '= ebp', '= bb_hint_y(ebp)'), (0x0042ABF2, 'sub_0041A0B0', 'bb_bar_hint'),   # its hints
    (0x0040C49B, 'MEM32(0x4842A0)', '0'),                                            # no "CHEAT" in the corner, over the ale
    (0x0042ABD6, '0x29u', '(0x29u - bb_up)'),
    # what begins under the bar: the map, its middle, the season and its hint
    (0x0040BDF1, '0x29u', 'bb_map_top'), (0x0040BE14, '0x29u', 'bb_map_top'),
    (0x0040BE2C, '0x29u', 'bb_map_top'), (0x0040BE36, '0x29u', 'bb_map_top'),
    (0x0040BF74, '0x2Eu', '0x2Eu - bb_up'), (0x0040BF92, '0x2Eu', '(bb_up ? 8u : 0x2Eu)'), (0x0040BFA0, '0x2Eu', '(bb_up ? 0u : 0x2Eu)'),
    (0x0042AE65, '0x28u', '(0x28u - bb_up)'), (0x0042AE71, '0x50u', '(bb_up ? 39u : 0x50u)'),
    # and the map of the land: its drawing, what it covers, clicks on it
    (0x0040BF61, 'RECOMP_CALL', 'bb_land_begin(); RECOMP_CALL', 'bb_land_end();'),
    (0x004294FB, 'PUSH32(esp, 0)', 'PUSH32(esp, bb_up ? 0x29u : 0)'),                     # its frame not over the bar
    (0x00429534, 'RECOMP_CALL', 'MEM32(esp + 4) -= bb_up; MEM32(esp + 12) -= bb_up; RECOMP_CALL'),
    (0x0042955C, 'RECOMP_CALL', 'MEM32(esp + 4) -= bb_up; MEM32(esp + 12) -= bb_up; RECOMP_CALL'),
    (0x00429589, 'RECOMP_CALL', 'MEM32(esp + 4) -= bb_up; MEM32(esp + 12) -= bb_up; RECOMP_CALL'),
    (0x004294E4, 'sub_0041D670', 'bb_land'), (0x00429610, 'sub_0041DD80', 'bb_land_at'),      # all of the land in it (ddraw.c)
    (0x00405A13, 'sub_004295B0', 'bb_land_click'),
    # the build panel (ddraw.c): drawn into a strip of our own, over the map
    (0x0040BF43, 'RECOMP_CALL', 'bb_panel_begin(); RECOMP_CALL', 'bb_panel_end(0);'),
    (0x0041A742, 'RECOMP_CALL', 'bb_panel_end(esp); RECOMP_CALL'),
    (0x004150E7, 'RECOMP_CALL(sub_0041A9C0);', ''), (0x00415115, 'RECOMP_CALL(sub_0041A990);', ''),   # never in or out
    (0x0040593A, 'RECOMP_CALL(sub_0041A7B0);', 'if ((int32_t)MEM32(esp + 4) < (int32_t)bb_panel_y(MEM32(esp))) { esp += 8; eax = 0; } '
     'else { MEM32(esp) = bb_panel_x(MEM32(esp)); RECOMP_CALL(sub_0041A7B0); }'),        # clicks
    (0x0042AC6C, 'MEM32(esp + 0x10)', 'bb_panel_x(MEM32(esp + 0x10))'),                  # hints
    (0x0042AC27, 'MEM32(0x5F90E8)', 'bb_panel_y(MEM32(esp + 0x10))'),
    (0x004057E4, 'MEM32(0x5F90E8)', 'bb_panel_y(MEM32(0x4846B8))'),                       # what a right drag scrolls
    (0x0040BA0A, '0x002FFFFFu', 'bb_map_deep()'), (0x0040BAD3, '0x2FFFFF', 'bb_map_deep()'), (0x0040BB75, '0x002FFFFFu', 'bb_map_deep()'),   # things that far down
    (0x0040BE27, 'MEM32(0x5F90E8)', 'bb_map_h'),                                  # the map to the bottom
    (0x0041AA01, 'MEM32(eax + 0x44)', '(bb_tile() + 1)'),                            # how far it scrolls
    # the screen's edges scroll the map over the panel too
    (0x00414D76, 'MEM32(0x5F90DC)', 'MEM32(0x484448)'), (0x00414DC1, 'MEM32(0x5F90DC)', 'MEM32(0x484448)'),
    (0x00414E0C, 'MEM32(0x5F90DC)', 'bb_panel_side()'), (0x00414E65, 'MEM32(0x5F90DC)', 'bb_panel_side()'),
    (0x00414D48, '0x190u', '0x7FFFu'),                               # (but for the tab, before)
    # the villagers' way-finding (path.c)
    (0x00451CFF, 'ecx = MEM32', 'if (bb_path(esi, esp, eax, 0)) goto L_00452678; ecx = MEM32'),
    (0x004520C5, 'ecx = MEM32', 'if (bb_path(esi, esp, eax, 1)) goto L_00452678; ecx = MEM32'),
    (0x00452678, 'SET_LO8(ecx', 'bb_path_check(esp); SET_LO8(ecx'),
    (0x004528D0, 'SET_LO8(eax', 'if (bb_path_clear(ecx, eax != 0)) goto L_00452986; SET_LO8(eax'),
    (0x0043FB84, 'RECOMP_CALL', 'bb_path_new(); RECOMP_CALL'),
    (0x0043FB91, 'SET_LO8(eax', '{ int y = bb_path_near(esi, esp + 0x1C); if (y >= 0) { SET_LO8(ebx, y); goto L_0043FC67; } } SET_LO8(eax'),
    (0x00450528, 'MEM8(edi', 'if (bb_path_more(edi)) goto L_00450576; MEM8(edi'),
    # night and day: all the artwork's colors, without the pause
    (0x0043023B, 'eax = MEM32', 'bb_recolor(esi, esp, LO8(ebx)); goto L_0043027D; eax = MEM32'),
    # whoever is chosen: the face, and the spells' wheel
    (0x0040BF2F, 'RECOMP_CALL', 'bb_face_begin(); RECOMP_CALL', 'bb_face_end(0); RECOMP_CALL(bb_jobs_draw);'),
    (0x0042A123, 'RECOMP_CALL', 'bb_face_end(esp); RECOMP_CALL'),
    (0x004059F4, 'sub_0042A480', 'bb_face_click'), (0x00419BF2, 'if (', 'if (bb_up || '),
    (0x004059D5, 'RECOMP_CALL', 'MEM32(esp) -= bb_extra; MEM32(esp + 4) += bb_up - bb_wheel_down(); RECOMP_CALL'),                  # clicks on the wheel
    (0x0042AE45, 'sub_0041B950', 'bb_wheel_hint'),                  # its hints
    *[(a, 'MEM32(0x484448)', '(MEM32(0x484448) - bb_lines_up())') for a in (0x41DEE6, 0x41DF24, 0x41DF57, 0x41DFC4, 0x41E001, 0x41E014)],
    # zoom (ddraw.c): the map's size and not the screen's
    *[(a, 'MEM32(0x484444)', 'bb_map_w') for a in (0x40BBB9, 0x40BD75, 0x40BDB5, 0x40BDFB, 0x418920, 0x435781)],
    *[(a, 'MEM32(0x484448)', 'bb_map_h') for a in (0x40BBAD, 0x40BD92, 0x40BDAF, 0x40BE0F, 0x418931, 0x435791)],
    (0x0040BE44, 'sub_0040B9E0', 'bb_map_pass'),
    (0x004151F8, 'RECOMP_CALL', 'MEM32(esp) = bb_big(MEM32(esp)); MEM32(esp + 4) = bb_big(MEM32(esp + 4)); RECOMP_CALL'),   # the pointer's place on the map
    (0x0040C129, 'esi = ', 'bb_held[0] = MEM32(0x4846B8); bb_held[1] = MEM32(0x4846BC); MEM32(0x4846B8) = bb_big(bb_held[0]); MEM32(0x4846BC) = bb_big(bb_held[1]); bb_held[2] = 1; esi = '),
    (0x0040C295, 'eax = ', 'if (bb_held[2]) { bb_held[2] = 0; MEM32(0x4846B8) = bb_held[0]; MEM32(0x4846BC) = bb_held[1]; } eax = '),   # what is under it
    (0x0042ACE2, 'ecx = ', 'bb_held[3] = MEM32(esp + 0x10); bb_held[4] = ebp; MEM32(esp + 0x10) = bb_big(bb_held[3]); ebp = bb_big(ebp); bb_held[5] = 1; ecx = '),
    (0x0042AE36, 'eax = ', 'if (bb_held[5]) { bb_held[5] = 0; MEM32(esp + 0x10) = bb_held[3]; ebp = bb_held[4]; } eax = '),   # its name
    (0x0042AFC1, '= ecx', '= bb_small(ecx)'), (0x0042AFE8, '= ecx', '= bb_small(ecx)'),
    (0x00405704, 'RECOMP_CALL', 'for (int i = 0; i < 16; i += 4) MEM32(esp + i) = bb_big(MEM32(esp + i)); RECOMP_CALL'),   # a frame drawn around people
    (0x0041E0E7, 'ecx = ', 'ebp = bb_small(ebp); ebx = bb_small(ebx); ecx = '),       # numbers that float up
    *[(a, '+ eax', '+ bb_scroll(eax)') for a in (0x414F7A, 0x414FB1, 0x41502D, 0x41506A)],
    (0x0043251C, 'RECOMP_CALL', 'bb_box_begin(esp); RECOMP_CALL'),
    # the title's menu: MULTIPLAYER (ui.c)
    *[(a, 'sub_0041ED10', 'bb_menu_page') for a in (0x405417, 0x419FED, 0x41E6E4, 0x41F7B7)],
    *[(a, 'sub_0041E700', 'bb_menu_draw') for a in (0x40B2C7, 0x40B7FC)],
    *[(a, 'sub_004193F0', 'bb_menu_pointer') for a in (0x40B32C, 0x40B81E)], (0x0041E74D, 'sub_0042FD90', 'bb_title_logo'), (0x00432ECB, 'sub_0046BDD0', 'bb_video_open'),
    *[(a, 'sub_0041F810', 'bb_menu_pick') for a in (0x41EB29, 0x41EB7D, 0x41EC7F)],
    *[(a, 'sub_00415ED0', 'bb_loaded') for a in (0x0041FAF7, 0x0041FDFB)],              # a saved game (ach.c)
    # Quick Play (quick.c)
    (0x0041FE71, 'sub_00414A20', 'bb_again'), (0x004255C0, 'sub_00414A20', 'bb_after'), (0x00426AF0, 'sub_00414A20', 'bb_after'), (0x00426B0A, 'sub_00414A20', 'bb_after'),
    *[(a, 'sub_0041CED0', 'bb_build_list') for a in (0x403FF0, 0x405127, 0x414BC8, 0x415D96, 0x41B0FF, 0x41B16C, 0x4269AD)],
    # the mouse (ui.c)
    (0x00405A76, 'sub_0041B5D0', 'bb_spell_left'),
    (0x004057D6, 'sub_0041C490', 'bb_right_down'), (0x00405871, 'sub_00427810', 'bb_right_up'),
    (0x00405876, '(uint8_t)(0)', '(uint8_t)(bb_kept())'),
    # building (build.c)
    (0x00405AA7, 'sub_00403950', 'bb_unmark'), (0x00405ACA, 'sub_004033F0', 'bb_can_build'), (0x00405C02, 'sub_0042E4E0', 'bb_build'), (0x00405C2D, 'MEM32(eax * 2 + 0x6638BE)', 'bb_another(MEM32(eax * 2 + 0x6638BE))'),
    (0x0040BC40, 'sub_00403950', 'bb_unmark'), (0x0040BC63, 'sub_004033F0', 'bb_mark'), (0x0040BC95, 'sub_00403950', 'bb_unmark'),
    (0x00403539, 'sub_00433E20', 'bb_first_at'), (0x00403555, 'sub_00433F10', 'bb_next_at'),
    # A path's neighbours are drawn anew, those past the edge of the land too: that broke the picture's address that comes next.
    (0x004183ED, 'if (TEST_Z', 'if (MEM8(esp + 0x10) > 191 || MEM8(esp + 0x14) > 191) goto L_0041846A; if (TEST_Z'),
    (0x00448F22, 'PUSH32(esp, 0x31u);', 'if (bb_spares(edi, esi)) goto L_004497A6; PUSH32(esp, 0x31u);'),
    (0x004490DF, 'PUSH32(esp, 0x31u);', 'if (bb_spares(esi, edi)) goto L_004497A6; PUSH32(esp, 0x31u);'),
    (0x00451346, 'sub_00421A80', 'bb_bridge_down'), (0x00438524, 'sub_0043F310', 'bb_mirror'),
    (0x004434F4, 'SET_LO8(eax, LO8(eax) + 1);', 'if (!bb_ages(esi)) goto L_00443528; SET_LO8(eax, LO8(eax) + 1);'),
    (0x0044B8D5, 'MEM8(esi + 0xF5) = ', 'bb_tower_shot(esi, edi); MEM8(esi + 0xF5) = '),
    (0x004034FE, '/* test eax, 0x00020800u */', 'if (bb_edge(MEM8(esp + 0x34), eax)) goto L_00403509; /* test eax, 0x00020800u */'),
    (0x004014E2, '_flag_a = (uint32_t)(LO8(ecx)) << 24;', 'if (bb_drives(MEM32(0x4EEB6C))) goto L_004014E7; _flag_a = (uint32_t)(LO8(ecx)) << 24;'),
    (0x00448DEB, 'SET_LO8(ecx, MEM8(esi + 0xD4));', 'if (bb_bolt_past(edi, esi)) goto L_004497A6; SET_LO8(ecx, MEM8(esi + 0xD4));'),
    (0x00444E30, 'LO8(ecx) - 1', 'bb_cradle(LO8(ecx))'),
    (0x0043A022, 'MEM32(0x602298)', 'bb_turret(edi)'), (0x0043A050, 'MEM32(0x602298)', 'bb_turret(edi)'),
    # the barracks and its flamethrower men (build.c)
    (0x00435367, 'MEM8(ebp + 0x129)', 'MEM16(ebp + 0x132) = 0; MEM32(ebp + 0x134) = 0; MEM8(ebp + 0x129)'),
    (0x00445901, 'ecx = ', 'bb_raised(edi, eax); ecx = '), (0x0043DA85, 'MEM32(edi + 0x58)', 'bb_house_pic(edi)'),
    # the cabin, the pub and the castle (build.c): how they look, what they are called, who lives or hides there
    (0x00438545, '_flag_a = ', 'if (bb_lodge_draw(edi)) goto L_0043DE2B; _flag_a = '),
    (0x0042AF0B, 'MEM8(eax + 0xD4)', 'MEM8(bb_named(eax) + 0xD4)'), (0x0042AF31, 'ecx * 2 + 0x663538', 'bb_name(ecx * 2 + 0x663538)'),
    (0x00436EC8, 'ecx = MEM32', 'if (bb_only_fire()) { MEM32(ebp + 0x58) = eax; MEM32(ebp + 0x82) = 0x10000u; goto L_00437AC7; } ecx = MEM32'),
    (0x00434280, 'MEM8(eax + 0xD4)', 'bb_home(eax)'), (0x0043429A, 'MEM32(eax + 0x20)', 'bb_room(eax)'),
    (0x0043FFF3, 'MEM8(ecx + 0xD4)', 'bb_arrive(esi, ecx)'), (0x00442DC0, 'MEM8(eax + 0xD4)', 'bb_home(eax)'), (0x0044638F, 'MEM8(eax + 0xD4)', 'bb_home(eax)'),
    (0x00453B29, 'MEM8(eax + 0xD4)', 'bb_home(eax)'), (0x00453B5D, 'MEM8(eax + 0xD4)', 'bb_home(eax)'),
    # reported faults: old soldiers, a led cow at a gate, mission 12's prisoner (build.c)
    (0x00443389, 'eax = MEM32(esi + 0x9C);', 'eax = bb_aged(esi);'), (0x00442D36, 'MEM16(eax + 0x555108)', 'bb_many(eax + 0x554FBC)'), (0x00442D4C, 'RECOMP_CALL(sub_00446300);', 'RECOMP_CALL(bb_call);'), (0x00449ADD, 'RECOMP_CALL(sub_00448D70);', 'RECOMP_CALL(bb_bump);'), (0x00441A39, 'RECOMP_CALL(sub_00435270);', 'if (!bb_led(esi)) RECOMP_CALL(sub_00435270);'), (0x00441A90, 'RECOMP_CALL(sub_004352D0);', 'if (!bb_led(esi)) RECOMP_CALL(sub_004352D0);'),
    (0x00423326, 'SET_LO8(ecx, MEM8(0x4843F0));', 'SET_LO8(ecx, bb_rescuer(eax) ? MEM8(0x4843F0) : 0xFF);'),
    # couples: a woman whose man has died or left looks again, and takes a single one first (build.c)
    (0x0044A2E2, 'SET_LO8(eax, MEM8(esi + 0x11D));', 'if (bb_there(esi)) { ecx = esi; RECOMP_CALL(sub_0043FE30); RECOMP_FLAGS_IN(); } SET_LO8(eax, MEM8(esi + 0x11D));'), (0x00442C8C, 'eax = MEM32(0x484288);', 'eax = bb_dark(ebx);'), (0x00442CBD, 'SET_LO8(eax, MEM8(ebx + 0x10D));', 'SET_LO8(eax, bb_law(ebx, esi | MEM32(esp + 0x10)));'), (0x00442DE3, 'MEM32(esp + 0x18) = eax;', 'eax = bb_store(ebx, eax); MEM32(esp + 0x18) = eax;'), (0x0044612B, 'ecx = MEM32(esi + 0x38);', 'ecx = bb_larder(esi);'), (0x00442CD2, 'SET_LO8(eax, MEM8(ebx + 0x113));', 'bb_couple(ebx); SET_LO8(eax, MEM8(ebx + 0x113));'), (0x00446557, 'esi = edi;', 'esi = bb_suitor(esi, edi);'),
    (0x00440417, 'PUSH32(esp, 4)', 'PUSH32(esp, bb_brew(ecx))'), (0x004508AD, 'ebp = ecx;', 'if (bb_safe(ecx)) goto L_004518E8; ebp = ecx;'),
    (0x0041AAEE, 'PUSH32', 'bb_night(); PUSH32'),
    (0x00448EEA, 'SET_LO8(eax', 'if (bb_worm()) goto L_004497A6; SET_LO8(eax'),
    (0x0044121F, '0x96u', 'bb_fee(ecx)'), (0x00441230, 'MEM8(esi', 'bb_trained(esi); MEM8(esi'),
    (0x0043A575, 'if (', 'if (bb_flame_draw(edi)) goto L_0043C174; if ('),
    (0x0044B66B, 'MEM32(eax + 0x72) = ecx;', 'bb_bolt(eax, ecx);'),
    (0x00439E62, 'SET_LO8(ecx, LO8(eax));', 'SET_LO8(ecx, MEM8(edi + 0xD4) == 71 ? MEM8(edi + 0xE5) >> 5 : LO8(eax));'),
    (0x004036EC, '/* test eax, eax */', 'if (eax && bb_far(MEM8(esp + 0x34))) goto L_0040393F; /* test eax, eax */'),
    (0x00433C95, 'MEM16(ebp)', 'bb_price(ebx, ebp)'),
    # who has not come to where they were sent (build.c)
    (0x00446D56, 'ecx = MEM32(edi + 0x14);', 'if (bb_unsafe(edi, ebx)) goto L_00446D96; ecx = MEM32(edi + 0x14);'),      # a body a priest would bury
    (0x00447491, 'RECOMP_CALL(sub_00441710);', 'if (!bb_in_hand(edi)) RECOMP_CALL(sub_00441710);'),      # whom a fighter picks out
    (0x0044749C, 'MEM32(edi + 0x14) = ebx;', 'if (!bb_in_hand(edi)) MEM32(edi + 0x14) = ebx;'),
    (0x0044608F, 'eax = MEM32(esi + 0xC);', 'if (bb_sleeper(esi)) goto L_004460DF; eax = MEM32(esi + 0xC);'),      # whom a fighter calls to help
    (0x0043FE78, 'SET_LO8(ecx, MEM8(esi + 0xF6));', '{ int out = bb_stranded(esi, ebx); if (out) { if (out > 1) { PUSH32(esp, (uint32_t)out >> 8 & 255); PUSH32(esp, (uint32_t)out >> 16); ecx = esi; RECOMP_CALL(sub_0043F970); RECOMP_FLAGS_IN(); } goto L_00440010; } } SET_LO8(ecx, MEM8(esi + 0xF6));'),
    # where a computer's village builds (build.c)
    (0x00428DEB, 'esi = ecx;', 'esi = ecx; bb_ai_site(esi, MEM32(esp + 0x34));'), (0x0042910D, 'ebp = POP32_VAL(esp);', 'bb_ai_site(0, 0); ebp = POP32_VAL(esp);'),
    (0x00428FBA, 'ebp = POP32_VAL(esp);', 'bb_ai_site(0, 0); ebp = POP32_VAL(esp);'),
    (0x00429061, 'ecx = MEM32(esp + 0x30);', 'if (!bb_ai_spot(ebx, eax)) goto L_00429097; ecx = MEM32(esp + 0x30);'),
    (0x00429097, 'ebp = ebp + 4;', 'ebp = ebp + bb_ai_ring();'), (0x0042909A, 'edi = edi + 8;', 'edi = ebp * 2;'),
    (0x004185AB, 'MEM8(ebx + (-0x7))', 'bb_ai_road(ebx - 7)'), (0x0040378B, 'MEM8(ebp + 0x559B61)', 'bb_ai_road(ebp + 0x559B61)'),
    # the easy story (easy.c): costs, for the player's own; then health
    *[(a, 'MEM16(%s * 2 + 0x6638B8)' % r, 'bb_cost(MEM16(%s * 2 + 0x6638B8), MEM8(0x4843F0))' % r) for a, r in ((0x00405B98, 'esi'), (0x0041A5A5, 'esi'), (0x0041A6B2, 'esi'), (0x0041A830, 'ebx'))],
    *[(a, 'MEM16(ebx * 2 + 0x6638B8)', 'bb_cost(MEM16(ebx * 2 + 0x6638B8), MEM8(esi + 0x48))') for a in (0x00428FA4, 0x004290F7)],
    (0x00433CC7, 'MEM16(ebp)', 'bb_cost(MEM16(ebp), MEM8(esp + 0x14))'),
    (0x00455004, 'MEM32(esp + 0x2C)', 'bb_cost(MEM32(esp + 0x2C), MEM8(esi + 0xF7))'),      # learning a trade
    *[(a, 'sub_00453EE0', 'bb_heal') for a in (0x00440689, 0x00440E40, 0x00440F96, 0x00441287, 0x004434E3, 0x00443A75, 0x0044CC68, 0x0044DDD4, 0x0044DE7D)],
    (0x00437F47, 'esi = ecx;', 'bb_plain(ecx); esi = ecx;'), (0x00443938, 'ecx = ', 'bb_plain(esi); ecx = '),
    (0x00453BE3, 'eax = ', 'bb_plain(esi); eax = '), (0x00453BF9, 'eax = ', 'bb_plain(esi); eax = '),
    (0x00427E96, 'MEM8(esi + 0xA0)', 'bb_hurt(esi)'), (0x004432DC, 'PUSH32(esp, edi);', 'PUSH32(esp, bb_sick(esi, edi));'), (0x0044EF3C, 'RECOMP_CALL(sub_00442F40);', 'if (!bb_den_waits(esi)) { RECOMP_CALL(sub_00442F40); }'), (0x00443DA2, 'MEM8(esi + 0xE6)', 'bb_den_most(esi)'),
    # soldiers who fight as a group (squad.c)
    *[(a, 'sub_0043FAE0', 'bb_walk') for a in (0x0040143F, 0x0040145E, 0x00401510)], (0x00401644, 'sub_0043F440', 'bb_charge'),
    *[(a, 'sub_004473A0', 'bb_look') for a in (0x004447B6, 0x0044C491, 0x0044CE24)],
    (0x0044E271, 'MEM8(ebp * 4 + 0x559B66)', 'bb_over(esi, MEM8(ebp * 4 + 0x559B66))'),
    (0x0045095E, 'esi = MEM32(esp + 0x24);', 'esi = MEM32(esp + 0x24); ebx = bb_blow(ebp, esi, ebx);'),
    (0x00401979, 'sub_0043F740', 'bb_task'),                                             # letting a cow go
    *[(a, 'sub_00453BA0', 'bb_manner') for a in (0x00401A69, 0x00401AEB)],               # and standing still
    (0x0041A577, 'sub_0042FD90', 'bb_icon'), (0x0041A684, 'sub_0042FD90', 'bb_icon'),
    # playing together (net.c)
    (0x0040B3E8, 'sub_004012B0', 'bb_net_mission'), (0x0040B53F, 'sub_0040CD60', 'bb_net_step'),
    (0x0040B55B, 'sub_004347E0', 'bb_net_objects'), (0x0040B577, 'sub_004012E0', 'bb_net_ready'),
    (0x0040B5B7, 'sub_004012F0', 'bb_net_exec'), (0x0040B5C1, 'sub_004012B0', 'bb_net_send'),
    (0x0040B605, 'sub_004012E0', 'bb_net_ready'), (0x004347BF, 'sub_00449C50', 'bb_net_object'),
    (0x004013AF, 'sub_004013D0', 'bb_net_order'), (0x00422679, 'sub_004013D0', 'bb_net_script'),
    (0x00405726, 'sub_00420CC0', 'bb_left_up'), (0x00464D5A, 'sub_0046BE20', 'bb_net_sound_rand'),
    (0x0040CDEB, 'sub_004202C0', 'bb_net_events'),
    *[(a, 'sub_00427560', 'bb_choose') for a in (0x420E89, 0x42799E, 0x427FB0, 0x434C67, 0x434D07, 0x434DB0)],     # no more than there is room for
    (0x00403EFE, 'sub_00427880', 'bb_group_set'), (0x00403F16, 'sub_00427930', 'bb_group_add'), (0x00403F45, 'sub_0041AD70', 'bb_group_stay'),
    (0x00403F4C, 'sub_00427930', 'bb_group_pick'),                   # Ctrl, Shift or nothing with a number (ui.c)
    (0x00453A52, 'sub_00415740', 'bb_net_voice'), (0x0045319E, 'sub_0041E310', 'bb_net_line'),
    (0x004531A9, 'sub_00415860', 'bb_net_noise'), (0x00455139, 'sub_0041E310', 'bb_net_line'),
    (0x0042A4F9, 'sub_00455AE0', 'bb_net_hover'), (0x0042A5A1, 'sub_00441600', 'bb_net_hover1'),
    (0x00453B08, 'MEM32(eax + 0x82)', 'bb_answer(MEM32(eax + 0x82))'),
    (0x00453A5A, 'MEM8(edi + 0x82)', 'bb_talk(esi, MEM8(edi + 0x82))'),
    (0x0040CEA2, 'MEM32(0x4844A8)', 'bb_my_block()'), (0x0041A9EF, 'MEM32(0x4844A8)', 'bb_my_block()'),
    (0x00447A83, 'MEM8(0x4843F0)', 'bb_fog(ecx)'),
    *[(a, 'MEM8(0x4843F0)', 'bb_me()') for a in (0x4423A0, 0x45509D, 0x4551B3, 0x4534EF, 0x445DBA, 0x4409CF, 0x44225C, 0x433CA9, 0x41CEF8,
        0x41D162, 0x41D1D3, 0x41D21B, 0x41D2F3, 0x41D337, 0x41D37B, 0x41D49D, 0x41D4E1, 0x41D647)],
    (0x0041B0B4, 'sub_00427BF0', 'bb_computer'), (0x0042801F, 'sub_004282B0', 'bb_target'),      # the computer's villages in a battle (battle.c)
    # "of the same village" where it means friend or foe
    *[(a + 12, '(uint32_t)(LO8(', '(uint32_t)bb_team(LO8(') for a in (0x445CBE, 0x445DA0, 0x446E14, 0x4473D0, 0x4474C8, 0x448FC8, 0x449092, 0x44911A, 0x44955D,
        0x449599, 0x44D508, 0x44D6C3, 0x44DB8A, 0x455381, 0x446F5D, 0x447077, 0x4471A8, 0x4472E8)],
]


NET = 'void bb_bar_click(void); uint32_t bb_law(uint32_t, uint32_t); int bb_in_hand(uint32_t); uint32_t bb_sick(uint32_t, uint32_t); uint32_t bb_hint_y(uint32_t); int bb_den_waits(uint32_t); uint8_t bb_den_most(uint32_t); uint32_t bb_aged(uint32_t); void bb_bump(void); void bb_call(void); uint32_t bb_many(uint32_t); int bb_led(uint32_t); int bb_rescuer(uint32_t); void bb_walk(void); void bb_charge(void); void bb_look(void); uint32_t bb_blow(uint32_t, uint32_t, uint32_t); uint8_t bb_over(uint32_t, uint8_t); void bb_loaded(void); void bb_task(void); void bb_manner(void); uint32_t bb_cost(uint32_t, uint32_t); void bb_plain(uint32_t); void bb_heal(void); uint32_t bb_hurt(uint32_t); void bb_night(void); int bb_lodge_draw(uint32_t); uint32_t bb_named(uint32_t); uint32_t bb_name(uint32_t); uint32_t bb_home(uint32_t); uint32_t bb_room(uint32_t); void bb_couple(uint32_t); uint32_t bb_larder(uint32_t); uint32_t bb_store(uint32_t, uint32_t); uint32_t bb_dark(uint32_t); void bb_ai_site(uint32_t, uint32_t); int bb_ai_spot(uint32_t, uint32_t); uint32_t bb_ai_ring(void); uint8_t bb_ai_road(uint32_t); int bb_stranded(uint32_t, uint32_t); int bb_sleeper(uint32_t); int bb_unsafe(uint32_t, uint32_t); uint32_t bb_another(uint32_t); int bb_only_fire(void); int bb_there(uint32_t); uint32_t bb_suitor(uint32_t, uint32_t); uint32_t bb_arrive(uint32_t, uint32_t); uint32_t bb_brew(uint32_t); int bb_safe(uint32_t); int bb_worm(void); void bb_raised(uint32_t, uint32_t); uint32_t bb_house_pic(uint32_t); uint32_t bb_fee(uint32_t); void bb_trained(uint32_t); int bb_flame_draw(uint32_t); uint32_t bb_turret(uint32_t); uint32_t bb_cradle(uint32_t); int bb_bolt_past(uint32_t, uint32_t); void bb_tower_shot(uint32_t, uint32_t); int bb_spares(uint32_t, uint32_t); void bb_bridge_down(void); void bb_mirror(void); int bb_ages(uint32_t); void bb_bolt(uint32_t, uint32_t); int bb_drives(uint32_t); void bb_land(void); void bb_land_at(void); int bb_far(uint32_t); int bb_edge(uint32_t, uint32_t); void bb_land_click(void); uint32_t bb_kept(void); uint32_t bb_price(uint32_t, uint32_t); void bb_can_build(void); void bb_build(void); void bb_mark(void); void bb_unmark(void); void bb_first_at(void); void bb_next_at(void); void bb_icon(void); void bb_choose(void); void bb_group_set(void); void bb_group_add(void); void bb_group_stay(void); void bb_group_pick(void); uint32_t bb_talk(uint32_t, uint32_t); uint32_t bb_answer(uint32_t); void bb_net_hover(void); void bb_net_hover1(void); void bb_again(void); void bb_after(void); void bb_build_list(void); void bb_net_mission(void); void bb_net_click(void); void bb_net_step(void); void bb_net_objects(void); void bb_net_ready(void); void bb_net_exec(void); void bb_net_send(void); void bb_net_object(void); void bb_net_order(void); void bb_net_script(void); void bb_net_sound_rand(void); void bb_net_events(void); void bb_net_voice(void); void bb_net_line(void); void bb_net_noise(void); uint32_t bb_me(void); uint32_t bb_my_block(void); uint32_t bb_fog(uint32_t); void bb_computer(void); void bb_target(void); uint32_t bb_team(uint32_t); uint32_t bb_lines_up(void); uint32_t bb_tile(void); void bb_season(void); void bb_lines(void); uint32_t bb_box_y(void); void bb_news(void);\n'


def patch():
    files = {f: open(f, encoding='utf-8', newline='').read() for f in glob.glob(OUT + '/recomp_00*.c')}
    for va, old, new, *after in PATCHES:
        mark = '/* 0x%08X:' % va
        f = [f for f in files if mark in files[f]]
        assert len(f) == 1, hex(va)
        text = files[f[0]]
        at = text.index(mark)
        a, b = text.rfind('\n', 0, at) + 1, text.index('\n', at)
        if '/* cmp' in text[a:b]:                                  # the compared number is on the next line
            a, b = b + 1, text.index('\n', b + 1)
        line = text[a:b]
        if line.endswith('/*BB*/'):
            continue
        assert old in line, (hex(va), line)
        line = line.replace(old, new) + (' ' + after[0] if after else '') + ' /*BB*/'
        files[f[0]] = text[:a] + line + text[b:]
    for f, text in files.items():
        if '/*BB*/' in text and 'extern uint32_t bb_extra' not in text:
            i = text.index('\n', text.rfind('#include')) + 1
            text = text[:i] + ('extern uint32_t bb_extra, bb_up; void bb_bar_begin(int); void bb_bar_end(int); void bb_bar_at(uint32_t); void bb_bar_money(void); int bb_path(uint32_t, uint32_t, uint32_t, int); void bb_path_check(uint32_t); int bb_path_clear(uint32_t, int); void bb_path_new(void); int bb_path_near(uint32_t, uint32_t); int bb_path_more(uint32_t); void bb_recolor(uint32_t, uint32_t, uint32_t); void bb_land_begin(void); void bb_land_end(void);\n'
                'void bb_panel_begin(void); void bb_panel_end(uint32_t); uint32_t bb_panel_x(uint32_t); uint32_t bb_panel_y(uint32_t);\n'
                'uint32_t bb_panel_side(void); void bb_face_begin(void); void bb_face_end(uint32_t); void bb_face_click(void);\n'
                'void bb_bar_food(void); void bb_bar_hint(void); void bb_jobs_draw(void); void bb_wheel_hint(void); uint32_t bb_wheel_down(void); void bb_left_up(void); void bb_right_down(void); void bb_spell_left(void); void bb_right_up(void); void bb_menu_page(void); void bb_menu_pointer(void); void bb_title_logo(void); void bb_video_open(void); void bb_menu_pick(void); void bb_menu_draw(void);\n'
                'extern uint32_t bb_map_w, bb_map_h, bb_map_top, bb_held[6]; uint32_t bb_map_deep(void); uint32_t bb_big(uint32_t); uint32_t bb_small(uint32_t); uint32_t bb_scroll(uint32_t); void bb_map_pass(void); void bb_box_begin(uint32_t);\n') + text[i:]
        if re.search(r'bb_(loaded|only_fire|task|manner|cost|plain|heal|hurt|night|lodge_draw|name|home|room|arrive|brew|safe|worm|bolt|raised|house_pic|fee|trained|flame_draw|turret|cradle|tower_shot|spares|bridge_down|mirror|season|tile|news|box_y|ages|drives|far|edge|land_click|kept|price|can_build|build|mark|unmark|first_at|next_at|icon|choose|computer|target|net_|group_|me|my|fog|team|lines)', text) and NET not in text:
            i = text.index('\n', text.rfind('#include')) + 1
            text = text[:i] + NET + text[i:]
        if text != open(f, encoding='utf-8', newline='').read():
            open(f, 'w', encoding='utf-8', newline='').write(text)


def main():
    if '--patch' in sys.argv:
        return patch()
    if not os.path.exists(EXE):
        sys.exit('game/BEASTS.EXE is missing: copy it from your own disc (python tools/extract_disc.py IMAGE.bin game)')
    if hashlib.md5(open(EXE, 'rb').read()).hexdigest() != MD5:
        sys.exit('game/BEASTS.EXE is not the supported version (md5 %s)' % MD5)
    os.makedirs(os.path.dirname(CATALOG), exist_ok=True)
    if '--catalog' in sys.argv or not os.path.exists(CATALOG):
        subprocess.run([sys.executable, os.path.join(PC, 'tools', 'disasm', 'disasm32.py'),
                        EXE, '-o', CATALOG], check=True)
    seeds = [int(a, 0) for a in json.load(open(SEEDS))] if os.path.exists(SEEDS) else []
    t = time.time()
    st, entries = lift_image(EXE, CATALOG, OUT, seeds=seeds)
    with open(os.path.join(OUT, 'recomp_funcs.h'), 'w', newline='\n') as f:
        f.write('/* AUTO-GENERATED by run_lift.py */\n#pragma once\n#include <stdint.h>\n')
        f.writelines('void sub_%08X(void);\n' % a for a in entries)
    with open(os.path.join(OUT, 'recomp_dispatch.c'), 'w', newline='\n') as f:
        f.write('/* AUTO-GENERATED by run_lift.py */\n#include "recomp_types.h"\n#include "recomp_funcs.h"\n\n'
                'const recomp_dispatch_entry_t recomp_dispatch_table[] = {\n')
        f.writelines('    { 0x%08Xu, sub_%08X },\n' % (a, a) for a in entries)
        f.write('};\nconst uint32_t recomp_dispatch_count = %d;\nconst uint32_t bb_entry_va = 0x%08Xu;\n'
                % (len(entries), ENTRY))
    patch()
    mb = sum(map(os.path.getsize, glob.glob(OUT + '/*.c'))) / 1e6
    print('[*] %d entries, %.0f MB of C, %.0f s' % (len(entries), mb, time.time() - t))


if __name__ == '__main__':
    main()
