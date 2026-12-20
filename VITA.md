# Sonic Adventure for the PlayStation Vita

A native PlayStation Vita port of *Sonic Adventure*, built from
[reshaped's matching decompilation](https://github.com/reshaped/sonic-adventure).
It isn't an emulator: the game's own C code runs on the Vita's CPU, with a
Vita engine for drawing, sound, movies, pads and saves.

This project isn't affiliated with or endorsed by SEGA. You need your own copy
of the game.

## What works

- The game is playable, aimed at 30 fps on a Vita at 444 MHz. Not every
  stage and story has been played through on the Vita yet: reports welcome
- Music, sound effects, voices and movies
- Saves (a memory card file in the app's folder)
- 4:3 (original) or 16:9, chosen in the settings menu (**Select**)
- LiveArea pictures made from your disc's own art

## What you need

- A PlayStation Vita with HENkaku/Ensō, VitaShell and
  [kubridge](https://github.com/bythos14/kubridge) (`kubridge.skprx` under
  `*KERNEL` in taiHEN's `config.txt`)
- Sony's shader compiler at `ur0:data/libshacccg.suprx`, extracted on your
  own Vita (for example with
  [ShaRKBR33D](https://github.com/Rinnegatamante/ShaRKBR33D))
- Your own dump of the **European** Dreamcast disc, *Sonic Adventure*
  MK-5100050 V1.003, as a `.gdi` with its track files. Other regions aren't
  supported yet.

## Installing

1. Install `Sonic Adventure.vpk` with VitaShell.
2. Copy your whole disc dump (the `.gdi` and every track file) to
   `ux0:data/sonicadventure/disk/`.
3. Start the game. Each start reads the game's data from the disc behind a
   short loading screen.

Everything the port writes lives in `ux0:data/sonicadventure/`: the save
(`card.bin`), the settings (`settings.ini`) and the shader cache.

## Making the vpk yourself

The vpk is made from your disc by the maker in `tools/maker/`:

    python3 tools/maker/maker.py DISC.gdi "Sonic Adventure.vpk"

The maker needs its kit (`tools/maker/kit/`: the app's program and the
recipe that says where on the disc each byte of the game's data lies). The
kit is attached to each release; the kit holds no byte of the disc.

To build the kit from source you need [VitaSDK](https://vitasdk.org) and the
same disc; see `tools/maker/kit.py` and `tools/recipe.py`.

## Settings

Press **Select** on the title, in the menus or in play (play pauses first).
Left/Right changes a value; Circle or Select closes. The choice is kept in
`ux0:data/sonicadventure/settings.ini`:

    [video]
    aspect = 16:9        ; 4:3 (original) or 16:9

The settings panel isn't available during cutscenes and movies. Menus and
movies always show 4:3, as on the Dreamcast.

## Credits

The port stands on these projects. Thank you to everyone behind them.

**The game's code**

- [reshaped/sonic-adventure](https://github.com/reshaped/sonic-adventure):
  the matching decompilation this port is built from, and its contributors,
  who allowed its use for this port (MIT for its tools and engine)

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

As in [README.md](README.md#license): the Vita engine and tools under
`engine/` and `tools/` are MIT ([tools/LICENSE](tools/LICENSE)). The MIT
license doesn't cover the rest of the repository, and nothing here licenses
SEGA's game.
