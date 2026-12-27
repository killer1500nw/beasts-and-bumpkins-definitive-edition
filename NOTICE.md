# Legal notice

**Beasts & Bumpkins: Definitive Edition** is an unofficial, non-commercial fan
project. It is not affiliated with, endorsed by or sponsored by Electronic Arts,
Worldweaver, or any other holder of rights in the original game.

## The original game

The notice on the original disc reads:

> © 1997 ELECTRONIC ARTS LTD. ELECTRONIC ARTS, BEASTS & BUMPKINS AND DEMONS &
> MENANTS ARE TRADEMARKS OR REGISTERED TRADEMARKS OF ELECTRONIC ARTS IN THE UNITED
> STATES AND/OR OTHER COUNTRIES. ALL RIGHTS RESERVED.

The original program, its art, sound, music, video, text and characters belong to
their owners and are not ours to license. All other trademarks belong to their owners.

## What is not in this repository

No file of the original game is here, and neither is code translated from it:
not `BEASTS.EXE`, not the disc's data files, not the CD's music, not
`src/recomp/gen`. `.gitignore` keeps them out. You must supply your own disc.

The program in the releases contains none of the disc's files, but it is built from
C code translated from `BEASTS.EXE`, so the MIT licence does not cover it as a whole.

## What the licence covers

The MIT licence in [LICENSE](LICENSE) covers only this project's own work: the host
program in `src/runtime`, the scripts and the documentation. It does not cover:

- the original game, or anything taken from it;
- the C code that `run_lift.py` makes from `BEASTS.EXE`, and any program built
  from it. Those are derived from the original program and stay subject to the rights in it;
- third-party code, which has its own licences: see [THIRD_PARTY.md](THIRD_PARTY.md).

Some addresses, numbers and short names in the source describe how the original
program behaves, so that ours can work with it.

## Disc images

The program reads only a disc image or disc that you choose, on your own PC. It
sends no game files anywhere. Making a copy of a disc you own is allowed in some
countries and not in others: check what applies to you.

## No warranty

This is beta software, provided as it is and without any warranty. Keep copies of
saves that matter to you.

## Rights holders

If you hold rights in the original game and have a concern, please open an issue
on this repository and it will be looked at promptly.
