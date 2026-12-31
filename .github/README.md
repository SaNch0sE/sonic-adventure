<div align="center">
  <img src="logo.svg" alt="Sonic Adventure" width="160">
  <h1>Sonic Adventure for PS Vita</h1>
  <p>
    A native PlayStation Vita port of <em>Sonic Adventure</em>, built from
    <a href="https://github.com/reshaped/sonic-adventure">reshaped's matching decompilation</a>
    <br /><br />
    <a href="https://github.com/SaNch0sE/sonic-adventure/releases/latest"><strong>Download the latest release »</strong></a>
  </p>
</div>

This isn't an emulator: the game's own C code runs on the Vita's CPU, with a
Vita engine for drawing, sound, movies, pads and saves. You need your own copy
of the game.

This project isn't affiliated with or endorsed by SEGA.

> This page is about the Vita port. The decompilation's own readme, with its
> Dreamcast and Linux builds, is [README.md](../README.md).

## Status

- The game is playable, aimed at 30 fps on a Vita at 444 MHz. The whole main
  story has been finished on the Vita, with the C missions. Not every B and A
  mission has been tried yet: reports welcome
- Music, sound effects, voices and movies
- Saves, in a memory card file in the app's folder
- 4:3 (original) or 16:9, chosen in the settings menu (**Select**)
- Optional CRT screen filters (Trinitron, Slot mask, Shadow mask, Sharp)
- LiveArea pictures made from your disc's own art, and a short guide (the book
  button on the LiveArea page)
- Backups of your save, in the settings menu
- Your Chao's numbers in the gardens, the VMU's picture in play, and
  **Chao Adventure**, the VMU's minigame, from your own disc
- The original's downloads, its events and menu voices, from files you bring
- The VMU with the Vita held sideways or upright, in the look of four handhelds
  or your own

## What you need

- A PlayStation Vita with HENkaku/Ensō and VitaShell
- [kubridge](https://github.com/bythos14/kubridge/releases) by bythos14,
  **at least v0.3** (v0.3.1_hotfix is recommended): `kubridge.skprx` under
  `*KERNEL` in taiHEN's `config.txt`. The game can't start with v0.1 or v0.2,
  so if another game installed kubridge for you, check that it isn't one of
  those
- Sony's shader compiler at `ur0:data/libshacccg.suprx`, extracted on your
  own Vita (for example with
  [ShaRKBR33D](https://github.com/Rinnegatamante/ShaRKBR33D))
- Your own dump of the **European** Dreamcast disc, *Sonic Adventure*
  MK-5100050 V1.003, as a `.gdi` with its track files. Other regions aren't
  supported yet

## Installing

You make the app on a PC from your own disc. The PC needs Python 3
and [Pillow](https://pypi.org/project/pillow/).

1. Get this repository at the
   [latest release](https://github.com/SaNch0sE/sonic-adventure/releases/latest)'s
   tag, and unpack that release's `maker-kit.zip` into `tools/maker/`, so its
   files sit in `tools/maker/kit/`.
2. Run `python3 tools/maker/maker.py DISC.gdi "Sonic Adventure.vpk"`, where
   `DISC.gdi` is your disc dump. It checks the disc, then makes the vpk.
3. Install the vpk with VitaShell.
4. Copy your whole disc dump (the `.gdi` and every track file) to
   `ux0:data/sonicadventure/disk/`.
5. Start the game. Each start reads the game's data from the app behind a
   short loading screen.

If something is missing, the game says so on the screen instead of starting:
kubridge isn't running or is too old, the shader compiler isn't there, or the
disc folder is missing, incomplete or holds another disc.

If the game stops by itself later, it starts again only to say so. To report
it, send `ux0:data/sonicadventure/log.txt` as it is then, because each start of
the game writes a new one. It holds the port's version, your Vita's model and
firmware, the plugins in taiHEN's `config.txt`, and the names and sizes of the
files in the disc folder.

Your save is `ux0:data/sonicadventure/card.bin`, and `card.bin.old` beside it
is the save before the last one. If `card.bin` is missing or damaged, the game
puts `card.bin.old` in its place at the next start and tells you. The damaged
file is kept as `card.bin.damaged`. To go back by hand, close the game, delete
`card.bin` and rename `card.bin.old` to `card.bin`. To start a new save, move
both away. If you copy in a `card.bin` from elsewhere, move `card.bin.old` away
too: it still belongs to the save you replaced.

The settings menu's **Saves** tab makes backups of your own: press Select, go to
**Saves** and choose "Back up now". Cross switches to a backup, Triangle renames
it and Square deletes it. A switch keeps your current save in the list as
"Before switching" and restarts the game. A backup holds everything on the
memory card (all three files and the Chao), as it was last saved. Backups are
files in `ux0:data/sonicadventure/saves/`, each a `card.bin` whose name starts
with its date, so you can copy them to a PC and back. If your save and its copy
are both damaged, the game offers the newest backup at its start.

If you installed an earlier build, delete it first: the Vita only takes an
app's LiveArea pictures on its first install.

## Controls

| Vita | Dreamcast |
|---|---|
| Cross / Circle / Square / Triangle | A / B / X / Y |
| L / R, right stick left / right | L / R triggers (turn the camera) |
| Right stick up / down | D-pad for the camera: look around while you stand still, zoom in the Chao garden |
| Left stick, D-pad | analog stick (walk); the D-pad also moves in menus |
| Start | Start |
| Select | the port's settings menu (L / R switch its tabs) |

The face buttons, L, R and the right stick can be changed in the settings
menu's **Controls** tab. It can also give the camera to the D-pad. The right
stick then leaves the camera alone, and only the left stick walks.

## Settings

Press **Select** on the title, in the menus or in play (play pauses first).
Up/Down picks a line, Left/Right changes a value, **L** / **R** switch between
the five tabs, and Circle or Select closes. A change applies as soon as the
menu closes, with no restart. The menu isn't available during cutscenes and
movies.

**Display**

| Setting | Values |
|---|---|
| Aspect ratio | 4:3 (original), 16:9 |
| Frame rate | 30 fps (original), 60 fps |

Menus, movies and attract demos always show 4:3, as on the Dreamcast.

60 fps draws twice as many pictures in stages and fields. The game runs at the
same speed. In heavy places it goes back to 30 by itself, and returns to 60 when
it can.

**Graphics**

| Setting | Values |
|---|---|
| Screen filter | Off, Trinitron, Slot mask, Shadow mask, Sharp |
| Scanlines | how dark the gaps between lines are |
| Mask | how strong the phosphor mask pattern is |
| Curve | how much the screen bulges (not for Sharp) |
| Brightness | 0-100 % |
| Line count | 240 (thick lines, like a 90s TV) or 480 (fine lines, like the Dreamcast's real output) |
| Reset to default | **Cross** puts the filter's settings back |

The lines below Screen filter show once a filter is picked. You see the result live
while you change them, and it applies when the menu closes. Each filter keeps
its own settings. A filter costs about 2 ms of GPU time a frame and the game
keeps 30 fps; Off costs nothing.

The choices are kept in `ux0:data/sonicadventure/settings.ini`, which the menu
writes and you can also edit by hand:

    [video]
    aspect = 16:9        ; 4:3 (original) or 16:9
    fps = 30             ; 30 (original) or 60

    [hud]
    chao_stats = on      ; on or off
    vmu = on             ; on or off
    vmu_colors = lcd     ; lcd, mono, brown, red, blue, green, pastel, night
    vmu_visible = auto   ; auto or 10-100
    vmu_size = auto      ; auto or 1-10, and vmu_x and vmu_y for its middle
    vmu_upright = off    ; on or off: how you hold the Vita for the VMU by itself
    vmu_skin = vmu       ; its skin upright: a file's name in skins/, or off
    vmu_side_skin = off  ; and sideways

    [downloads]
    event = off          ; an event's file in dlc/ without .VMS, or off
    voice = random       ; sonic, tails, knuckles, amy, gamma, big, eggman,
                         ; tikal, random, or off

    [graphics]
    filter = slot-mask   ; off, trinitron, slot-mask, shadow-mask or sharp
    slot-mask.scanlines = 50
    slot-mask.mask = 40
    slot-mask.curve = 20
    slot-mask.brightness = 50
    slot-mask.lines = 240

Each filter has its own keys, named like the filter (`trinitron.`,
`slot-mask.`, `shadow-mask.`, `sharp.`).

**Controls**

Each line is a Dreamcast button and each column one of the Vita's: the face
buttons, L, R and the right stick's four directions. The D-pad moves over
them, and **Cross** gives the line's button that input or takes it away.
A button can have several inputs and never loses its last one: if a choice
would take it, the two buttons trade. Start, Select and the left stick stay as
they are, and so do the buttons of this menu itself. The game's own menus
follow your choice.

**Camera** picks what moves the camera: the right stick, with the D-pad for
walking, or the D-pad, with the right stick off. Left and right turn it, and up
and down look around while you stand still or zoom in the Chao garden. A side
of the right stick that you gave to a button keeps that button. **Reset to
default** puts everything back.

**VMU**

| Setting | Values |
|---|---|
| VMU screen | On, Off: the picture the game draws on the controller's memory card. A Chao's numbers bring it along in the gardens, even when it is off |
| Colors | Original, Black and white, and six palettes like a Game Boy Color's |
| Visibility | 10-100 % |
| Placement | **Cross** hides the menu, and you put the screen where you like: touch to move it (or the D-pad, for a fine touch), **L** makes it smaller and **R** bigger, **Cross** confirms and **Circle** puts it back |
| Chao stats | On, Off: the numbers of the Chao you hold or stand near |
| Reset to default | **Cross** puts all of these back |

**DLC** is there once you have [downloads](#downloads-dlc).

**Saves**

"Back up now", then your backups with their name, date and time, the newest
first. The line under the list tells the emblems and play time of the three
files in the chosen one. "Automatic: previous save" is the copy the game keeps
itself: you can switch to it, but not rename or delete it. Names are typed on
the Vita's keyboard, in English, with up to 24 letters.

## The VMU

On the Dreamcast, a Chao could travel in the memory card, the VMU, and play
**Chao Adventure** on its little screen. It is also the place to name a Chao.

1. In a Chao Garden, carry a Chao to the machine that sends it to the VMU, and
   choose the first slot. The minigame goes onto the memory card with it, which
   takes 128 free blocks.
2. Close the game, and tap the VMU on its LiveArea page.
3. Play. The D-pad is the VMU's, Cross is A and Circle is B, Select puts it to
   sleep, Start closes it and Triangle changes the colors. Hold Cross and Circle
   together at the title.
4. To bring the Chao back, press the same machine's button in the garden with
   empty hands.

**Hold the Vita upright:** Square turns the VMU, for a Vita turned clockwise. The
right stick is the D-pad then, Circle is A, Triangle is B and Cross changes the
colors.

**Skins:** L and R go through the looks around the VMU's screen: a VMU, a gray, a
violet and a dark handheld, and the plain design. Their buttons work by touch,
and the app remembers one skin for each way you hold the Vita. They are text
files in `skins/`, so you can change them or add your own:
[how to make a skin](../docs/vita/skins.md).

Leave with Start. The minigame saves how far your Chao has come as it closes,
and the port has it do so every half minute as well, so closing the app from
its LiveArea page loses that much at most. The VMU uses the game's own save,
with the one before it as `card.bin.old`. No VMU BIOS is needed. Linking two VMUs
isn't planned, so **Mating** and **Battle** only ask for a connection.

## Downloads (DLC)

Sega once gave events and menu voices away over the Dreamcast's modem: Christmas
in Station Square, a kart race, time trials. The game still knows how to read
them, and so does this port. None of them comes with it. If you have the files,
for example from an old memory card or a fan archive:

1. Make the folder `ux0:data/sonicadventure/dlc/` and put them there. A download
   is two files of the same name, a `.VMI` and a `.VMS`: keep them together.
2. Press **Select**. The settings now have a **DLC** tab.
3. Choose an **Event** and a **Menu voice**.

**Already playing?** The game reads an event only as an area or stage starts. So
after you choose one, press Start, **Quit** to the menu and start again. Going to
another area works too. The app itself needs no restart.

The game takes one event at a time. The menu voice is one character's, or **Random** for
another of yours each time, and changes when you next choose a save file. The tab tells who an event is for, as some
are for one character. A file that is damaged, or isn't for this game, is named
in red and left alone.

Your save isn't touched, and the downloads take no blocks of its memory card.
Files for Japan, America and Europe all work. The four oldest events have their
messages in Japanese only.

## Files on the Vita

Everything lives in `ux0:data/sonicadventure/`:

| Path | What it is |
|---|---|
| `disk/` | your disc dump |
| `card.bin`, `card.bin.old` | your saves, and the copy the game keeps of the ones before |
| `saves/` | the backups you make in the **Saves** tab |
| `settings.ini` | the settings menu's choices |
| `dlc/` | your downloads, `.VMI` and `.VMS` files |
| `skins/` | the VMU's skins, [yours too](../docs/vita/skins.md) |
| `shaders.bin` | compiled shaders, made on the first start |
| `log.txt` | the last run's log, useful in bug reports |

## How it works

[The Vita port, inside](../docs/vita/README.md) explains the port: how the
game's code works, how it draws with GXM, the sound, the original's quirks and
our patches, and how to build and test it.

The release's kit holds the app's program and a recipe, which says where on
the disc each byte of the game's data lies. It holds no byte of the disc.
[More on that](../docs/vita/development.md#how-a-release-holds-no-game-data).

## Building from source

The kit itself is built from this repository with
[VitaSDK](https://vitasdk.org) and the same European disc, set up for the
decompilation's build as [README.md](../README.md#build) describes. These
are the steps the release was built with:

    export VITASDK=~/vitasdk PATH=~/vitasdk/bin:$PATH NM=~/vitasdk/bin/arm-vita-eabi-nm
    export REGION=eu GAMEDATA_OPAQUE=1
    # the full program, and the stand-in that holds no game data
    NATIVE=build/engine/native-vita-op NATIVE_HOST=vita make -j8 vita
    python3 tools/skeleton.py build/skel    # build/gen's bodies with their numbers blanked
    NATIVE=build/engine/native-vita-stub NATIVE_BODIES=build/skel NATIVE_HOST=vita make -j8 vita
    # the recipe: where the full program's data lies on the disc
    python3 tools/recipe.py make build/engine/native-vita-op/sa1.elf build/engine/native-vita-stub/sa1.elf build/gamedata/recipe.bin
    python3 tools/recipe.py check build/gamedata/recipe.bin build/engine/native-vita-stub/sa1.elf build/engine/native-vita-op/sa1.elf
    # the kit, then the vpk
    python3 tools/maker/kit.py build/engine/native-vita-stub build/gamedata/recipe.bin DISC.gdi tools/maker/kit
    python3 tools/maker/maker.py DISC.gdi "Sonic Adventure.vpk"

The Vita engine is in `engine/vita/`, the game's side of it in `engine/sa1/`.

## Credits

The port stands on these projects. Thank you to everyone behind them.

**The game's code**

- [reshaped/sonic-adventure](https://github.com/reshaped/sonic-adventure):
  the matching decompilation this port is built from, and its contributors,
  who allowed its use for this port

**Testing and contributions**

- [lurka11](https://github.com/lurka11): played the whole main story on the
  Vita, and reported many of the problems fixed since, with logs and pictures
- [Pathz0rum](https://github.com/Pathz0rum): the French translation, and
  fixes to the build
- [RinMaru](https://github.com/RinMaru) and
  [bullthunder96-art](https://github.com/bullthunder96-art): problem reports

**In the Vita app**

- [VitaSDK](https://vitasdk.org): the toolchain, libraries and system stubs
- [vita2d](https://github.com/xerpi/libvita2d) by xerpi: drawing (MIT)
- [vitaShaRK](https://github.com/Rinnegatamante/vitaShaRK) by Rinnegatamante:
  compiling shaders on the console (LGPL-3.0; this repository holds the
  source to relink it)
- [kubridge](https://github.com/bythos14/kubridge) by bythos14: placing the
  game's memory where it expects it
- [taiHEN](https://github.com/yifanlu/taiHEN) by yifanlu: the plugin
  framework kubridge runs in
- [pl_mpeg](https://github.com/phoboslab/pl_mpeg) by phoboslab: the movies'
  MPEG-1 decoder (MIT)
- [Open Sans](https://fonts.google.com/specimen/Open+Sans) by Steve Matteson:
  the letters of the Chao's numbers (SIL Open Font License 1.1)
- [crt-lottes and CRTS](https://github.com/libretro/glsl-shaders/tree/master/crt/shaders)
  by Timothy Lottes: the Trinitron, Slot mask and Shadow mask screen filters
  (public domain)
- [crt-hyllian](https://github.com/libretro/glsl-shaders/tree/master/crt/shaders/hyllian)
  by Hyllian: the Sharp screen filter (MIT)

**The VMU emulator**, which plays Chao Adventure

- [libevmu](https://github.com/gyrovorbis/libevmu) by Falco Girgis: the
  emulator itself, the core of ElysianVMU (MIT)
- [PSP2DC](https://github.com/pleft/PSP2DC) by pleft and its contributors: its
  form in plain C (MIT)
- [VMZero](https://github.com/bjmc/vmzero) by Brendan McCollam: the version in
  this port, which can wake a sleeping VMU (MIT,
  [license](../engine/vmu/LICENSE))
- [SameBoy](https://github.com/LIJI32/SameBoy) by Lior Halphon: where the Game
  Boy Color's palettes were checked

**On the PC** (the Linux build used to test the port)

- [SDL3](https://libsdl.org): the window, sound and pads (zlib)

**For development and testing**

- [Flycast](https://github.com/flyinghead/flycast) and
  [flycast-vita](https://github.com/Rinnegatamante/flycast-vita): the
  emulators the port was compared against
- [SARecomp3DS](https://github.com/EthanB100/SARecomp3DS) by EthanB100: the
  static recompilation this project started from, before it moved to the
  decompilation
- [vita-agent-use](https://github.com/shoui520/vita-agent-use) by shoui520:
  driving the console for tests (installs, screenshots, files, pads)
- [VitaShell](https://github.com/TheOfficialFloW/VitaShell) by TheFloW:
  installing and moving files

SEGA and Sonic Team made *Sonic Adventure*. This project isn't affiliated
with or endorsed by SEGA.

## License

As in the decompilation's [readme](../README.md#license): the files under
`engine/` and `tools/` (the Vita engine and tools among them) are under the
[MIT license](../tools/LICENSE). The MIT license doesn't cover the rest of
the repository, and nothing here licenses SEGA's game.
