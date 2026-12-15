Solitaire for MS-DOS, FreeDOS and vmdos
=======================================

Klondike, FreeCell, Spider and Pyramid as 32-bit protected-mode (DPMI) DOS
programs. They are the SDL front end in ../sdl, built with DJGPP on SDL3's DOS
port, which provides the VESA screen, the Sound Blaster, the keyboard and the
mouse. The same source builds for Linux and Windows (see ../sdl/Makefile).


Running them
------------

    C:\SOLITAIR> KLONDIKE.EXE
    C:\SOLITAIR> FREECELL.EXE
    C:\SOLITAIR> SPIDER.EXE
    C:\SOLITAIR> PYRAMID.EXE
    C:\SOLITAIR> KLONDIKE.EXE 12345      game number 12345
    C:\SOLITAIR> KLONDIKE.EXE -nosound

CARDS.ZIP (the card pictures) and SOUND.ZIP go next to the EXEs. Without
CARDS.ZIP the cards are drawn by the program; without SOUND.ZIP (or a Sound
Blaster) the games are silent. Any other deck ZIP in the folder (PNGs named
like the GTK version's: ace_of_spades.png, 10_of_hearts.png, king_of_clubs.png,
back.png) can be picked in Options > Card Deck, and a card-shaped PNG in
Options > Card Back.

The DPMI host (CWSDPMI) is built into each EXE; under Windows 9x or with
HDPMI32 loaded, that one is used instead.

Requirements:

  * A Pentium or better is best (a 486DX works, slowly). In DOSBox,
    `cycles=max`. Under vmdos the CPU runs natively.
  * 16 MB of RAM or more.
  * A VESA BIOS (or UniVBE) with a hicolor (15/16/24/32-bit) mode of 640x480
    or more. vmdos provides VESA 3.0.
  * A mouse driver (CTMOUSE; vmdos has one built in). Everything can also be
    done with the keyboard.
  * Optional: a Sound Blaster or compatible with BLASTER set
    (`SET BLASTER=A220 I7 D1 H5 T6`); vmdos emulates one.


Display
-------

800x600 is used when the card has it (16-bit preferred), else 1024x768, else
the smallest mode of at least 640x480. Options > Display Mode lists the
others; or set SOLITAIRE_VIDEO before starting:

    SET SOLITAIRE_VIDEO=640x480x16
    SET SOLITAIRE_VIDEO=1024x768x32

The cards are scaled to fit the screen. Scaling the 53 PNG pictures takes a
while on old machines, so the result is kept in KLONDIKE.CAC (FREECELL.CAC,
...) next to the EXE and reused while the deck and screen size stay the
same. Settings go in KLONDIKE.INI and so on.


Playing
-------

Mouse: drag cards; double-click sends a card to a foundation (FreeCell: or a
free cell); right-click finishes what it can automatically (in FreeCell it
sends the card to a foundation, or else to a free cell, as in the GTK
version).

Keyboard: the arrow keys move a yellow cursor over the piles (Up/Down also
moves along a column), Enter picks up the cards at the cursor and Enter again
puts them down where the cursor is; Esc puts them back. Space: the stock.

    F2 / Ctrl+N   new game          Ctrl+Z / Backspace   undo
    Ctrl+R        restart           F                    auto finish
    Ctrl+G        game number       Ctrl+S               sound on/off
    F10 / Alt     menus             F1                   how to play
    Ctrl+Q        quit

    Klondike: 1 / 3   draw one / draw three
    Spider:   D       deal a row

Game menu: Klondike draw one or three and one to three decks; FreeCell classic
or Double FreeCell; Spider one, two or four suits and relaxed rules (deal with
empty columns).


Building
--------

Like WarpNES, this builds in Docker: with Docker installed (and no DJGPP
on the PATH) `make` pulls the djfdyuruiry/djgpp image and compiles
everything in one container.

    cd msdos
    make            build/klondike.exe ... with CWSDPMI inside
    make dist       build/dist/SOLITAIR: the EXEs, CARDS.ZIP, SOUND.ZIP, README.TXT
    make run GAME=spider       play one in DOSBox-X (or DOSBox)
    make clean

`make DOCKER=1` uses Docker even when there is a local DJGPP;
`make DOCKER=0` uses a local DJGPP cross compiler (i586-pc-msdosdjgpp-g++;
prebuilt ones: https://github.com/andrewwutw/build-djgpp/releases) and no
Docker.

SDL3 (with its DOS port and the small fixes WarpNES made to it for vmdos and
real hardware), its generated config headers and CWSDPMI are not copied here:
they're used from WarpNES's msdos folder
(https://github.com/jasonbrianhall/warpnes), which is also mounted into the
container. A warpnes checkout next to this one (../../warpnes/msdos) is found
by itself; otherwise `make fetch` clones a shallow copy into msdos/warpnes,
or say where it is:

    make WARPNES_MSDOS=/path/to/warpnes/msdos


Testing without a keyboard
--------------------------

SOLITAIRE_SCRIPT names a file of commands run as if typed and clicked
(wait, click, drag, key, pclick, pdrag, set, seed, shot FILE.BMP, dump FILE,
quit; see the end of ../sdl/app.cpp), and SOLITAIRE_TRACE a file the startup
steps and those commands are logged to. Use 8.3 file names on plain DOS.
