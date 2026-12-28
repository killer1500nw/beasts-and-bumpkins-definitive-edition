# Third-party code

| What | Used for | Licence |
|---|---|---|
| [pcrecomp](https://github.com/sp00nznet/pcrecomp) (sp00nznet) | the recompiler, the native32 runtime and the presenter. A submodule in `third_party/pcrecomp`, compiled into the program | MIT, below |
| [Virtual Springfield](https://github.com/sp00nznet/virtualspringfield) (sp00nznet) | `src/runtime/ddraw.c` is adapted from its DirectDraw | MIT, below |
| [beasts-and-bumpkins-multiplayer](https://github.com/Quiggle44/beasts-and-bumpkins-multiplayer) (Quiggle44) | the idea of battles with teams and computer villages, and in `src/runtime/battle.c` code after its own: the edges of water, woods and rocks, the computer's reinforcements and assaults, orders on allies. Also what many of the game's functions do | MIT, below |
| [RecompAchievements](https://github.com/elripalda/RecompAchievements) (RecompLauncher) | tells RecompLauncher about achievements. A submodule in `third_party/recomp-achievements`, compiled into the program with its two parts below | its own, below |
| [rcheevos](https://github.com/RetroAchievements/rcheevos) (RetroAchievements.org) and [cJSON](https://github.com/DaveGamble/cJSON) (Dave Gamble and others) | parts of RecompAchievements | MIT, below |
| [SDL 2](https://libsdl.org) (Sam Lantinga and others) | window, picture, sound and controllers of the Linux program, which contains it | zlib, below |
| [DejaVu Sans](https://dejavu-fonts.github.io) (Bitstream and others) | the letters of the Linux program's menus, in `src/linux/lx_font.h` | Bitstream Vera, below |

pcrecomp has third-party parts of its own (see its NOTICE). None of those are
compiled into this program.

pcrecomp and Virtual Springfield carry this licence:

MIT License

Copyright (c) 2026 sp00nz

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.

## beasts-and-bumpkins-multiplayer

MIT License

Copyright (c) 2026 Quiggle44

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.

## SDL 2

Copyright (C) 1997-2023 Sam Lantinga <slouken@libsdl.org>

This software is provided 'as-is', without any express or implied
warranty.  In no event will the authors be held liable for any damages
arising from the use of this software.

Permission is granted to anyone to use this software for any purpose,
including commercial applications, and to alter it and redistribute it
freely, subject to the following restrictions:

1. The origin of this software must not be misrepresented; you must not
   claim that you wrote the original software. If you use this software
   in a product, an acknowledgment in the product documentation would be
   appreciated but is not required.
2. Altered source versions must be plainly marked as such, and must not be
   misrepresented as being the original software.
3. This notice may not be removed or altered from any source distribution.

## DejaVu Sans

Copyright (c) 2003 by Bitstream, Inc. All Rights Reserved.
Bitstream Vera is a trademark of Bitstream, Inc.
DejaVu changes are in public domain.

Permission is hereby granted, free of charge, to any person obtaining a copy
of the fonts accompanying this license ("Fonts") and associated
documentation files (the "Font Software"), to reproduce and distribute the
Font Software, including without limitation the rights to use, copy, merge,
publish, distribute, and/or sell copies of the Font Software, and to permit
persons to whom the Font Software is furnished to do so, subject to the
following conditions:

The above copyright and trademark notices and this permission notice shall
be included in all copies of one or more of the Font Software typefaces.

The Font Software may be modified, altered, or added to, and in particular
the designs of glyphs or characters in the Fonts may be modified and
additional glyphs or characters may be added to the Fonts, only if the fonts
are renamed to names not containing either the words "Bitstream" or the word
"Vera".

This License becomes null and void to the extent applicable to Fonts or Font
Software that has been modified and is distributed under the "Bitstream
Vera" names.

The Font Software may be sold as part of a larger software package but no
copy of one or more of the Font Software typefaces may be sold by itself.

THE FONT SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS
OR IMPLIED, INCLUDING BUT NOT LIMITED TO ANY WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT OF COPYRIGHT, PATENT,
TRADEMARK, OR OTHER RIGHT. IN NO EVENT SHALL BITSTREAM OR THE GNOME
FOUNDATION BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, INCLUDING
ANY GENERAL, SPECIAL, INDIRECT, INCIDENTAL, OR CONSEQUENTIAL DAMAGES,
WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF
THE USE OR INABILITY TO USE THE FONT SOFTWARE OR FROM OTHER DEALINGS IN THE
FONT SOFTWARE.

Except as contained in this notice, the names of Gnome, the Gnome
Foundation, and Bitstream Inc., shall not be used in advertising or
otherwise to promote the sale, use or other dealings in this Font Software
without prior written authorization from the Gnome Foundation or Bitstream
Inc., respectively. For further information, contact: fonts at gnome dot
org.

## RecompAchievements

Recomp Achievements License, version 1.0

Copyright (c) 2026 Ripalda (github.com/elripalda). All rights not granted below are reserved.

1. What's covered

"The Software" is everything in this repository: the rl-achievements library, its bridges, tests
and build files, the documentation, and the list format and channel described in it.

A "Game" is a recompilation, decompilation, source port or other build of a particular game, or an
original game.

A "Launcher" is software, or a service behind it, whose job is to find, install, start, manage or
show games made by other people: launchers, front-ends, stores, library managers, emulator
front-ends, overlays and the like. RecompLauncher is the Launcher the Software was made for.

2. Free for every game

You may use, copy, modify and distribute the Software in or with a Game, in source or compiled form,
for free or as part of a paid product, without asking us, as long as:
  a. this license and the copyright notice stay with any copy of the Software's source, and
  b. the notices of the third-party parts (section 5) stay with them.
A Game doesn't need to say it uses the Software, though "Supports Recomp Achievements" is welcome.

A Game may also talk to RecompLauncher over the channel with its own code, written from the
documentation, under any license the Game likes.

Open-source games: if a Game is released under the GNU General Public License (any version) or another
license approved by the Open Source Initiative, you may also use the Software in that Game under that
license instead of these terms, so the Game can stay fully open source. This only covers the Software
as part of that Game. It gives no permission for Launchers (section 3) and no rights to our names
(section 4).

3. Launchers need our written permission

The permission in section 2 doesn't cover Launchers. Using the Software, or anything made from it,
in or for a Launcher (for example to receive the channel's messages from a Game, to read or show
Recomp Achievements lists, unlocks, profiles or leaderboards, or to offer the same achievements under
another name) requires our written permission first.

If you'd like Recomp Achievements in your launcher, open an issue on this repository or write to
info@recompstore.com. We're glad to talk about it.

4. Names and logos

This license gives no rights to the names "Recomp Achievements", "RecompLauncher" or "RecompStore",
or to their logos, beyond saying truthfully that a Game supports Recomp Achievements.

5. Third-party parts

sdk/third_party/rcheevos (rcheevos, MIT License) and sdk/third_party/cjson (cJSON, MIT License) are
included under their own licenses, which are in their folders. This license doesn't change them.

6. No warranty

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT
LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN
NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY,
WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE
SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

7. Ending

If you break these terms, your permission under this license ends. It comes back if you fix it
within 30 days of hearing from us, the first time.

## rcheevos

MIT License

Copyright (c) 2018 RetroAchievements.org

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.

## cJSON

Copyright (c) 2009-2017 Dave Gamble and cJSON contributors

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in
all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
THE SOFTWARE.
