# MAME — Atari 2600 / 7800 / 8-bit patch set (unofficial)

An unofficial patch set for MAME that improves the Atari 2600, Atari 7800 and
Atari 8-bit (400/800/XL/XE/XEGS) drivers, and the Mattel Intellivision's. It is not a MAME release and is not supported by MAMEdev:
please report problems on this fork, not to MAME. MAME is a registered trademark of Gregory Ember.

Each change is its own commit with a description of what was measured. The same work is on three
branches:

- **`master`**: current MAME (upstream's master) with all of it merged in.
- **`atari-dev`**: where the work is done, on a recent upstream MAME; it is what `master` merges.
- **`atari-0.289`**: the same changes on MAME 0.289 (tag `mame0289`): `git log mame0289..atari-0.289`.

## What cartridge is this? (2600 and 7800)

Machine Information (in the menu) and Media Control show, under the mounted file, the board it
runs on and how that was found. For example:
- 7800: "SuperGame Bankswitch + POKEY (board from the .a78 header, saves to the High Score Cart, or
  uses a SaveKey or AtariVox in port 2)", or "no header, board detected from the image";
- 2600: "HARMONY/MELODY, DPC+ driver", "F8 bankswitch, 128 bytes of RAM (Super Chip)",
  "FA2 bankswitch, saves to the Harmony's flash".

Lua scripts can read the same text as `image.media_details`.

## Colours (2600 and 7800)

Both consoles now use Robert Tuccitto's measured palettes, the ones the MiSTer and Analogue
Pocket 7800 cores use. The 7800's colours drift as the console warms up, so there are three
(Machine Configuration, **Palette**): Warm (default, 26.7 degrees a hue step), Cool (25.7), Hot
(27.7), or Original for the palettes MAME had before. One setting covers the 7800 and its 2600
mode. With Warm, every colour matches the Pocket core's own screenshots of a colour test cartridge.

## Atari 7800 (`a7800`, `a7800p`)

- **One cartridge slot for everything.** The Cartridge slot (File Manager, `-cart`) takes `.a78`,
  `.bin` and `.a26` files:
  - a 2600 game is passed to the 2600 slot and runs in 2600 mode (`-cart2600` still works too);
  - a 7800 image without its header is recognised: known dumps from the software list (with their
    exact board), others by the 7800 BIOS's own cartridge check, mapped flat up to 48K or as a 128K
    or 144K SuperGame board;
  - the Software menu also lists the 2600 software list (`a2600:name` on the command line).
- **2600 mode.** A 2600 cartridge runs as on a real 7800. The BIOS finds it,
  runs its 2600 bootstrap and locks INPTCTRL with MARIA off. From then on:
  - the TIA draws the screen;
  - the CPU and the RIOT run at 1.19 MHz;
  - the CPU sees a 6507's 13-bit bus.

  All of MAME's 2600 cartridge types work, including the new ones below, and Harmony/ARM carts too.
  Without a BIOS (or with `-bios skip`) a 2600 cartridge starts straight in 2600 mode. Results:
  - **Compared with the `a2600` driver** on 251 USA games: 242 are pixel-identical at 10 s. The other
    9 keep identical RAM; `a2600` uses a 3.579575 MHz clock, the 7800 its own 3.579545 MHz crystal.
  - **Through 7800OpenBIOS:** all 16 games tested boot into their attract modes.
  - **Soft reset and save states** work.
  - **Known limit:** Harmony ARM games (DPC+, CDF) stay on a black screen when started through a
    BIOS: its 7800-mode cartridge check reads `$FFF8`, which switches their bank. Use `-bios skip`.
- **BankSet cartridges**, all 11 forms (CPU half and MARIA half, BankSet RAM, 52K halves, POKEY at
  `$4000` or `$0800`), plus the spec's rules: display lists must be in console RAM, and no code may
  run from cart RAM. Also header `$2006` (and `$a006` with POKEY at `$0800`): a SuperGame bankset with
  one 16K RAM at `$4000` that the CPU and MARIA share, as on the MiSTer and Pocket cores; display
  lists and code may be in that RAM. All 10 programs of the Bankset Test Suite v1 (`.a78`) pass.
- **POKEY at `$0800`**, and **dual POKEY** at `$0440`+`$0450` (both chips at half gain).
- **RAM at `$4000` without SuperGame** (header `$0004`, with or without POKEY at `$0450` or `$0800`) on
  an image under 64K is a flat board with the RAM over `$4000`-`$7fff`, as on the Pocket core; MAME
  used to make it SuperGame, where a write to `$8000`-`$bfff` would page in the wrong bank (Star
  Raiders, Mike Saarna's port).
- **The Souper mapper** (header cart type bit 12, `$1000`: Rikki & Vikki's board): 512K of ROM, 32K
  of RAM with its two 4K banks, and MARIA's fetches rerouted (RAM at `$C000`, the two character
  windows at `$A000`), modelled on `souper.v` and checked against it in Verilator. Its BupChip audio
  processor is not emulated: the game runs, but its music is silent.
- **The AstroCart math unit** at `$0420-$043F`, for a cart whose header has `ACM` in bytes 59-61: the
  CORDIC trig block (turn a vector; a vector's angle and length), multiply-accumulate, divide, square
  root and random numbers of the AstroCart branch of MiSTer's core, checked against its Verilog in
  Verilator.
- **Activision `.a78` images in the usual block order** now boot.
- **MARIA timing from the 7800-devtools a7800 fork**, with MARIA's DMA in its own address space, so
  debugger and Lua watches can tell its reads from the CPU's; updated to the 7800 Software Guide's
  revised DMA timing (October 2026): a display list interrupt costs no DMA time, and holey
  character objects cost 6 or 9 cycles.
- **MARIA's DMA cost checked on a real NTSC 7800** with the a7800 toolkit's on-screen measuring
  carts (15 display shapes). The first zone of each frame was drawn one line too tall, which
  cost a line of DMA a frame and put the picture a line low; a line past the DMA limit now holds
  the CPU for 107 cycles (108 on a zone's last line). Every shape now costs what it does on the
  console to within 28 cycles a frame, 12 of the 15 within 7.
- **MARIA's line timing from the openFPGA 7800 core's findings** (November 2026), checked with the
  core's test cartridges, which read the same on a console: WSYNC lets go at MARIA's line reset,
  MSTAT's vblank bit changes 42 MARIA clocks later, a line's DMA starts 8 CPU cycles after the
  reset, and the end of vblank fetches the first zone as 16 clocks of DMA of its own, a line before
  the first line's DMA. `mstat_test.a78` reads as on the console (1960, 21/105, 242/105), and
  `dma_diff.a78`'s DMA cost of each of the frame's 263 lines is the core's on every line. The
  picture sits a line lower than before, on the rows the core shows (27-250).
- **Colour register reads show at the beam,** as on a console: a CPU read of one of MARIA's 25
  colour registers during a visible line puts that colour out for 2 MARIA clocks (one 160-mode
  pixel, two 320-mode ones), dummy reads included; a write repeats the previous pixel for 1 clock.
  (A border in the border colour, `BCNTL`, would show them there too; MAME shows no border.)
- **TIA and RIOT accesses are slow, as on a console.** MARIA runs the CPU's clock at 1.19 MHz for
  a cycle whose address is the TIA's (`$00-$1F`, mirrors at `$100`, `$200`, `$300`) or the RIOT's
  (ports `$280-$2FF`, `$380-$3FF`; RAM `$480-$4FF`, `$580-$5FF`): 6 MARIA clocks instead of 4,
  half a CPU cycle more, for a read, a write or a dummy cycle alike. `BIT INPT4` takes 3.5 cycles
  and `INC` on RIOT RAM 7.5. The driver did not do this (its comment said it should). From
  the openFPGA core's MARIA (its processor clock divider and chip selects), and from Crossbow's
  light gun kernel, which Atari timed on a console: its line of 15 `BIT INPT4` adds up to the
  113.5 cycles of a scan line only so, and now holds its place against the beam for 200 lines.
  The CPU runs whole cycles here, so every second such access takes a whole cycle more; between
  the two the driver knows the CPU is half a cycle on, and places colour register accesses and a
  light gun's reads by that; a `WSYNC` spends the half in its wait, so the reads after it are
  where they are with nothing owed. 2600 mode is as it was. Save states from before do not load.
- **Composite Video** (Machine Configuration, NTSC): MARIA's colour and luma codes go through an
  NTSC encoder and a television's decoder, a clock-for-clock C++ port of MiSTer's core's
  (`composite_out.sv`, `composite_decoder.sv`, Jamie Blanks, MIT; checked sample for sample against
  the RTL in Verilator). It gives the colours a TV makes of fine 320-mode patterns: Tower Toppler's
  tower is solid bricks instead of stripes. Off by default. Composite Smear, AGC and Comb Filter are
  MiSTer's settings; the Palette setting picks the delay line's temperature. Composite Artifact
  Phase is where MARIA's pixels sit against the colour carrier: it turns only the pattern colours,
  a quarter turn a step (1 is the core's, and a console's: the a7800 toolkit's `artifacttest.a78`).
  Composite Colour Pin Offset (On by default) is the one change to MiSTer's model: fitted to photos
  of a console showing the toolkit's `artifacthues.a78`, it makes patterns *in a colour* decode as
  that console's did (`$AA` in blue nearly the solid blue, `$55` magenta); Off is MiSTer's exactly.
- **No BIOS file needed.** Without one the 7800 boots straight into the cartridge, as with
  `-bios skip`, and the system is not shown as missing its ROMs; MAME notes at start that the
  optional BIOS file is missing. `bios skip` in `a7800.ini` (or `a7800p.ini`) makes skipping the
  default and drops that note. With the BIOS file in the ROM folder it runs as before; `-bios skip`
  still skips it. Skipping starts the cartridge where 7800OpenBIOS does in the frame, without the
  signature check, so a signed and an unsigned image of the same game start on the same cycle and
  an input recording plays back the same on both.
- **High Score Cartridge from its own image:** `-cart "High Score Cartridge.a78" -cart2 game.a78`
  (the software list entry `hiscore` works as before). Its scores are saved in the nvram folder.
  Any board runs through it, bankset ones included: its RAM ($1000-$17FF) and ROM are the CPU's
  only, and MARIA sees the game. The same goes for the XM and XBoarD (software list entries `xm`
  and `xboard`, the game as `-cart2`): a game's own POKEY at $0450 or $0800 answers through them.
- **SaveKey / AtariVox in controller port 2** (Machine Configuration, Controller Port 2): Auto plugs
  one in when the cartridge's header asks for it; Joystick or SaveKey / AtariVox force the choice.
  It also works in 2600 mode. The AtariVox's voice is there too (see the 2600's AtariVox below).
  Like all MAME nvram, the memory's file is kept per BIOS choice (`nvram/a7800/` with the default
  BIOS, `nvram/a7800_2/` without a BIOS).
- **XG-1 light gun** in either controller port (`-joyport1 xg1`, `-joyport2 xg1`, or Slot Devices
  in the menu), instead of the port's joystick. A cartridge whose header asks for a light gun in a
  port gets one there without the option (`-joyport1 ""` keeps the joystick). The trigger is on
  pin 1 (SWCHA bit 4 for port 1, bit 0 for port 2: low while released, high while pulled) and the
  light sensor on pin 6 (INPT4 or INPT5: low while it sees light). The sensor sees a round spot
  of what MARIA puts out, 15 lines above and below the aim and 18 MARIA clocks either side of
  it, and answers late: the line goes low 57 clocks after the beam has drawn something bright in
  the spot (a luminance of `$C` or more) and stays low until 28 clocks after the last of it. So
  on a white screen the first answer is 15 lines above the aim and 53 clocks (26 pixels) after
  the beam has passed the aim's column, and for an aim at the right edge it is in horizontal
  blank. These figures are fitted to Crossbow's light gun kernel (from its original source,
  `BM/GUNXBOW.S`), whose constants Atari set on a console: transcribed into a test cartridge, it
  now puts its shot on the aimed line and within 3 pixels of the aim (it was 14 lines low and
  29 pixels left with the first figures, which had the sensor answer as the beam passed, a line
  either side of the aim). The Pocket core's gun (48 clocks late for 64, on the lines 14 to 7
  above the aim) agrees within a few clocks and a line. A game's own gun code must expect a real
  gun's answer, then: early by 15 lines, late by 26 pixels, on some 30 lines. In 2600 mode the
  TIA's sensor is as it was (the beam at the aim, a line either side: an estimate). With no gun
  the machine has the inputs it had, so input recordings play as before; save states made before
  the slots existed do not load. The gun is MAME's player 3 (4 in port 2): assign Lightgun X 3,
  Lightgun Y 3 and Trigger in the input menu. No retail light gun game was run: no ROM was at
  hand, only Crossbow's gun routine built from its source.

## Atari 2600 (`a2600`, `a2600p`)

- **XG-1 light gun** (`-joyport1 xg1`): trigger on pin 1, light sensor on pin 6, seeing what the
  TIA has just drawn where it is aimed. Sentinel and Shooting Arcade could not be tested.
- **SaveKey** for a controller port: `-joyport2 savekey` (or Slot Devices in the menu). The 32K
  EEPROM is kept in the nvram folder, shared by all games as a real one is.
- **AtariVox**, the SaveKey's memory and a voice: `-joyport2 atarivox`, with a speaker of its own.
  The voice is Andrew Davie's SpeakJet emulation (github.com/andrew-davie/SpeakJet, MIT; in
  `3rdparty/speakjet`), modelled on measurements of two real AtariVoxes. It takes the serial bytes as
  the chip does, its serial control protocol included. Save states keep its controls (volume, speed,
  pitch, bend) but not the sound being made or the buffer.
  - **AtariVox Voice** (Machine Configuration, taken up at the next reset) picks instead the
    openfpga-7800 (Analogue Pocket) core's speech engine, run clock for clock with the core's program
    and tables: it says what the Pocket says (checked sample for sample against the core's reference
    over its test cartridge's eight phrases). Its serial control mode follows the SpeakJet's manual
    (`\0` enters it; `W` clears the buffer and leaves it; `X`, or a backslash and a letter, leaves
    it), as the core does since 2.2.2: Star Raiders, whose phrases begin with `\V`, speaks.
  - Both voices are at the same level (the library's raised 1.4 times to match).
- **FA2 (Star Castle Arcade) saves** its Hall of Fame to the Harmony's flash, kept in the nvram
  folder.
- **Frame Blending setting** (Machine Configuration menu, on by default; also used by the 7800's
  2600 mode). MAME blends each frame with the one before so flickering sprites look steady; turn it
  off to see each frame as drawn, e.g. for a sprite that changes every frame.
- **Harmony/Melody ARM cartridges: DPC+, CDF, CDFJ and CDFJ+.**
  - **How:** the game's own ARM code runs on MAME's ARM7; the Harmony driver's behaviour is
    implemented natively.
  - **Tested:** 25 Champ Games/SpiceWare demos, Space Rocks, Stay Frosty 2 (demo and later build),
    Draconian and Frantic boot and play. Their attract screens match Stella's, apart from MAME's TIA
    frame blending.
- **New bank-switching boards:**
  - FA2 (Star Castle Arcade);
  - EF/DF/BF and their Super Chip versions;
  - SB, 3E+, 0840, UA with swapped banks, 0FA0, 03E0 and MDM;
  - E7 with 8K and 12K.
- **Supercharger tape images** (`.a26`) load as cartridges, multiload included. All 8 in the USA set
  reach their title screens.
- **Better detection.**
  - 64K images are no longer all taken as 32-in-1 multicarts.
  - Harmony images are recognised by their driver.
  - F8 games that must start in bank 1 are detected (Congo Bongo).
  - Forcing a board with `-cartslot` allocates that board's RAM.

## Atari 8-bit (`a800`, `a800xl`, `a130xe`, `xegs`, ...)

- **ANTIC DMA cycle by cycle**, as documented in the Altirra Hardware Reference Manual. Stock MAME
  charged the CPU 1/8 of a cycle per stolen pixel, so games ran too fast. Karateka (XEGS) showed
  this: a garbled title line, a fast story crawl and a crash in the attract demo, all fixed.
- **CART (`.car`) headers.** Every type in the Atari800 list is named, more are mapped (XEGS
  64K/128K and others), and the checksum is checked. `.car` files load without stripping the
  header.

## Mattel Intellivision (`intv`, `intv2`, `intvoice`, `intvecs`, ...)

Corrections found while writing a clean-room Intellivision core for the Analogue Pocket, from GI's
CP-1600/CP1610 manuals, the Intellivision wiki and recordings of a real console, then checked on a
console (a Model 2609 with the ECS) with five test cartridges: see
[README-intellivision.md](README-intellivision.md).

- **The STIC takes the bus from the CPU.** MAME took its stolen cycles off the CPU from a timer,
  where that did nothing: the CPU had the whole frame. Now the STIC asserts the CP1610's BUSRQ, the
  CPU stops at the end of its next interruptible instruction until it goes (and two cycles more),
  and with the display on it takes 1,365 cycles of a frame's 14,934, as the console does. The
  requests' times, the interrupt path and the STIC's register window follow the Pocket core's fit
  to ten console tests. Games that time themselves against the display (Sewer Sam, TRON Solar
  Sailer) drifted against it.
- **A frame is 14,934 CPU cycles** (262 lines of 57), not 14,934.68.
- **Interrupts are taken after the first interruptible instruction that ends after the request**;
  they were one instruction late.
- **CP1610 cycles:** SETC takes 4 cycles (it was 6), SARC Rr,2 takes 8 (6). HLT halts the CPU
  after the next interruptible instruction; it did nothing.
- **Undefined CP1610 cases as the console runs them:** NEGR of 0 sets the carry; SDBD with R6, with
  an MVO and with a direct address; J with both interrupt bits; MVO@ of an auto-incrementing pointer
  to itself.
- **ECS:** all 16 ROM pages, so IntyBASIC's ECS start-up can page the ECS ROMs out; its second sound
  chip is an AY-3-8917 (no second envelope/volume control bit). The computer keyboard has no diodes,
  as on the console: keys can mask each other, and it reads the same scanned from either port. The
  cassette/printer UART says it is ready, so a tape save finishes (the data goes nowhere).
- **Intellivoice:** the SP0256 speaks at 10 kHz (it was 9,285 Hz, 7.7 % too low and too slow);
  upstream MAME has this too.

## Core and debugging

- **`-debugger script`**: a windowless debugger whose stops hold while Lua runs, so scripts can use
  breakpoints and stepping.
- **`-playback_offset N` / `-playback_force`**: play an `.inp` file on a game that starts on another
  frame.
- **The 6532 RIOT timer is cycle-exact.** It ran one or two cycles early, which broke games that
  poll INTIM for 0 once a line (Stay Frosty 2). A read after the timer runs out now resumes counting
  on the prescaler's own phase. Checked against Stella read by read.
- **The 6532 RIOT keeps its timer count when its clock changes.**

## Downloads

Atari-only builds (a2600, a7800, the Atari 8-bit computers and the 5200, and the Intellivision) are made by
`.github/workflows/atari-release.yml`: every push to `master` or `atari-0.289` keeps them as workflow
artifacts, and a tag named `atari-*` puts them in a draft release on the fork's Releases page:

- **Windows x64**: unzip and run `mame.exe` from that folder. Windows may warn that it is
  unsigned: More info, Run anyway.
- **macOS, Apple silicon (macOS 11 or later)**: unzip, then either right-click `mame` and choose
  Open the first time, or run `xattr -dr com.apple.quarantine` on the folder. The build is not
  signed by a developer.
- **Linux x86-64**: one AppImage carrying its libraries (glibc 2.34 or later). `chmod +x` it and
  run it; without FUSE, add `--appimage-extract-and-run`.

BIOS images are not included; the 7800 does not need one (it starts straight in the cartridge). The
Intellivision needs its EXEC and GROM (`exec.bin`, `ro-3-9503-003.u21`).

## Building

    git clone https://github.com/Miasmark/mame-Atari8bit7800
    cd mame-Atari8bit7800
    make -j$(nproc) SOURCES=src/mame/atari/a7800.cpp,src/mame/atari/atari400.cpp,src/mame/atari/a2600.cpp,src/mame/mattel/intv.cpp

Drop `SOURCES=...` for a full MAME. On Windows, use an MSYS2 MinGW64 shell, as MAME's "Compiling MAME"
documentation describes.

## Licence

MAME as a whole is under the GNU GPL v2 or later. The files this patch set changes or adds are
BSD-3-Clause, as their headers say, except Andrew Davie's SpeakJet library in `3rdparty/speakjet`
(MIT, unchanged). Nothing here was taken from GPL emulators: Stella was used only
as a black-box reference, to compare screens.
