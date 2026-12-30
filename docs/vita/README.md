# The Vita port, inside

How the PlayStation Vita port of *Sonic Adventure* works, and why it is built the way it is. To install and play it, see the [front page](../../.github/README.md).

| Guide | Inside |
|---|---|
| [How the game works](game.md) | The game's own code: frames, tasks, stages, objects, collision, events |
| [Drawing](drawing.md) | From a Ninja draw call to the Vita's screen with GXM |
| [Sound and movies](sound-and-movies.md) | The Dreamcast's sound chip in software, music from the disc, MPEG movies |
| [Quirks and patches](quirks.md) | Bugs of the original, what we changed in the game's code, and lessons from porting |
| [Skins for the VMU](skins.md) | Changing or making what is drawn around the VMU's screen |
| [Translating the port](translations.md) | Correcting or adding a language: the menus, messages and the guide |
| [Building, testing and releasing](development.md) | Builds, test runs on the console, reading the log, how a release holds no game data |

The decompilation has its own guides. [ENGINE.md](../../ENGINE.md) covers the engine shared with the PC and [GCC.md](../../GCC.md) the changes every modern build makes to the game.

## The idea

This isn't an emulator. [reshaped's decompilation](https://github.com/reshaped/sonic-adventure) gives the game back as C. We compile that C for the Vita's ARM processor, so Sonic's movement, the camera, the enemies and the story all run as native code.

That C still expects a Dreamcast around it: 16 MB of memory at a fixed address, a PowerVR graphics chip, a sound processor, a GD-ROM drive and a memory card. The port supplies each of those:

| The game expects | The Vita gives it | Source |
|---|---|---|
| 16 MB of RAM at `0x8C000000` | A real memory block at that very address, through kubridge, which has to be v0.3 or later | [`runner.c`](../../engine/vita/runner.c) |
| Hardware registers | A window of plain memory just past that RAM | [`vita.py`](../../engine/tools/vita.py) |
| Ninja and Kamui, drawing on the PowerVR | Records of each draw, then GXM | [Drawing](drawing.md) |
| The AICA sound chip and its driver | A software mixer | [Sound](sound-and-movies.md) |
| A GD-ROM | The player's own disc image | [`image.c`](../../engine/vita/image.c), [`gdfs.c`](../../engine/native/gdfs.c) |
| A VMU | A 128 KB file, `card.bin` | [`card.c`](../../engine/native/card.c) |
| The VMU's screen, and the minigame in it | Panels over the picture, and an emulator that runs in the game's place | [`hud_draw.c`](../../engine/vita/hud_draw.c), [`vmu_play.c`](../../engine/vita/vmu_play.c) |
| A controller | The Vita's buttons and sticks | [`pad.c`](../../engine/vita/pad.c) |

The Vita suits this well. Both machines are little-endian with 32-bit pointers, so the game's structures and the disc's data keep their exact layout. The 64-bit PC build has to work around that. The Vita's GPU is also a PowerVR, a later relative of the Dreamcast's, and it reads the same 16-bit texture formats in the same scrambled order.

## Three cores

The Vita gives a program three of its four cores. Each has one main job:

```mermaid
flowchart LR
    subgraph core0 [Core 0]
        G[The game: play, collision, story] --> R[Records of each draw]
    end
    subgraph core1 [Core 1]
        D[Read the records, sort, send to GXM]
    end
    subgraph core2 [Core 2]
        S[Sound mixer] --- M[Movie decoder, when one plays]
    end
    R -- two pictures at most --> D
    D --> GPU[GPU] --> Screen
    G -- sound commands --> S --> Speakers
```

The game never waits for the sound. It waits for the drawing only when it is two whole pictures ahead.

## Speed

The target is the original's 30 frames a second, at 444 MHz for the processor and 222 MHz for the GPU. A frame has 33.3 ms. In a survey of the stages in December 2026, at those clocks in 16:9 with sound:

- the game's own work on core 0 stayed at or under 18.2 ms;
- drawing on core 1 took longest in Ice Cap (23.2 ms) and Sonic's Sky Deck act 3 (22.8 ms on average, 28.5 at worst);
- each stage tried held 30 fps.

These are averages over scripted runs, not a promise for every spot. Players still find heavy places, and [Quirks and patches](quirks.md#lessons-from-porting) tells how a few were fixed.

## Memory

| Memory | Size | Use |
|---|---:|---|
| Game RAM and hardware window | 16 + 4.1 MB | Everything the game itself allocates |
| C library heap | 104 MB | Records, open files, music, movies |
| Video: textures | 48 MB | The game's textures |
| Video: meshes | 24 MB | Models as vertices and indices |
| Video: per picture | 4 × 2 MB | Palettes, fog, uniforms and triangles the CPU places |
| Sound memory | 2 MB | The AICA's sample memory |

vita2d takes more video memory for the screen, and a [screen filter](drawing.md#screen-filters) takes about 6 MB, only once one is turned on.

## How the port came about

1. **Static recompilation.** The first version translated the game's SH-4 machine code to C by program, starting from [SARecomp3DS](https://github.com/EthanB100/SARecomp3DS). It had picture, sound and movies on the Vita, and its test demo reached about 29 pictures a second on average. Its slowest stretches stayed too slow.
2. **The decompilation.** A trial ran two routines both ways. reshaped's C was about three times as fast as the translated code. The port moved to it, and reshaped agreed to that use.
3. **Correct first.** The game first ran on the Vita with no picture or sound, and its state was compared with a PC build that rounds numbers the Vita's way.
4. **Picture, sound, controls, movies**, in that order, each checked against the PC build and, where it mattered, Flycast.
5. **Releases**, from v0.1.0 in December 2026.
