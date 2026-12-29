# Building, testing and releasing

## Build

You need [VitaSDK](https://vitasdk.org), Clang and the European disc, set up as the [decompilation's readme](../../README.md#build) describes.

```sh
export VITASDK=~/vitasdk PATH=~/vitasdk/bin:$PATH REGION=eu
NATIVE_HOST=vita make -j8 vita    # build/engine/native-vita/sonicnative.vpk
make -j8 pc                       # build/engine/native/play
```

This development build has the disc's data compiled into it, so **never share its vpk**. It also has a Debug tab in the settings menu. Don't set `GAMEDATA_OPAQUE` for it: that makes a build which expects a data file and quits without one.

Clang compiles the game to LLVM IR. [`vita.py`](../../engine/tools/vita.py) then makes two changes: it moves hardware addresses to the window past RAM, and it turns each integer-to-float conversion into the one instruction that rounds correctly. VitaSDK's GCC compiles the sound and links the program.

### The profile

[`play.profdata`](../../engine/vita/play.profdata) says how often each piece of the game's code ran on a real Vita, over 16 short runs: the title, both main fields, the Egg Carrier, a boss and eleven stages. Clang uses it to keep busy code together and move the rest out of the way. The game's own work on core 0 takes 5 to 8% less time with it, and plays out exactly the same.

The drawing code in `engine/vita/` is built without it. With it, `gxm.c` grew by a third and core 1 got 2 to 3% slower. The files that draw also skip the rounding the game needs, because it makes clang do vector maths one number at a time (`NATIVE_DRAWING` in `native.mk`).

It doesn't break as the code changes. A function that no longer matches is built as if there were no profile, so it only helps less. To build with none, set `NATIVE_PROFILE=` to nothing. A Clang older than 23 needs that, as it can't read the file.

To record a new one, you need LLVM's source at your Clang's version, and its `llvm-profdata`:

```sh
engine/tools/profile_runtime.sh ~/src/llvm-project build/profile.a
NATIVE_HOST=vita NATIVE=build/engine/native-vita-rec NATIVE_PROFILE=record \
    NATIVE_PROFILE_RUNTIME=build/profile.a make -j8 vita
```

Each [test run](#a-test-run-on-the-console) of that build leaves `sa1.profraw` in its folder on the Vita. Copy it away before the next one, and merge them all: `llvm-profdata merge -o engine/vita/play.profdata *.profraw`. A stage that no run visits gains less, so visit them all.

### Where things are

| Folder | Holds |
|---|---|
| [`engine/vita/`](../../engine/vita) | The Vita: start-up, GXM, sound thread, pad, disc image, and the profile |
| [`engine/sa1/`](../../engine/sa1) | The game's side: records, movies, music, settings menu |
| [`engine/native/`](../../engine/native) | Shared with the PC: SDK calls, threads, memory card, files |
| [`engine/pc/`](../../engine/pc) | The PC, and the sound mixer both use |
| [`engine/tests/`](../../engine/tests) | Tests, the Vita's among them |
| [`tools/maker/`](../../tools/maker) | What makes the vpk from a player's disc |

## A test run on the console

With no `run.txt`, the app just plays. Put one in `ux0:data/sonicadventure/` and the next start is a test run. The app deletes the file as it reads it. One setting goes on each line:

```text
disc=ux0:data/sonicadventure/disk/track03.bin
vsyncs=3600
stage=1
act=0
character=0
keys=ux0:data/sonicadventure/run.keys
draw=2
sound=1
pace=1
wide=1
```

That starts Emerald Coast as Sonic, plays a script of button presses for a minute, and quits. The top of [`runner.c`](../../engine/vita/runner.c) lists every setting. For a test, give `card=` a file of its own, so your real save stays out of it.

A keys file has one line for each change: the vsync, the held buttons in hex, and the stick's x and y if it isn't centered.

### Reading the log

`log.txt` is written as the run goes, so it survives a crash. The lines to look at:

| Line | Good | Means |
|---|---|---|
| `pace: N of M vsyncs came late` | Few, at loading | Beats of the screen that were lost |
| `sound: ... N late` | 0 | Blocks of sound that weren't ready in 11.61 ms |
| `time: frames ... mean` | Under 33 ms | The game's own work on core 0, for each 6 seconds |
| `port:`, `vita:` | | The port's version, the Vita's model and firmware, and the card's free space |
| `plugins: ...` | No `NO SUCH FILE` | taiHEN's config and each plugin file's size |
| `start: kubridge allocates 1, handles faults 1` | Both 1 | What this kubridge has. `handles faults 0` is one older than v0.3 |
| `disc: ...` | `ok` for each track | The disc folder's files, and `MISSING`, `DAMAGED` or `CUT SHORT` tracks |
| `sa1: can't start: ...` | None | kubridge is missing or older than v0.3, or the shader compiler or the disc is missing. A player gets the same words on the screen |
| `fault: ...` | None | A crash, with its address and callers |
| `end: 0` | Always | The run ended as asked |

To name an address from a fault, subtract the log's `code at` address and look it up in the build's `names.txt`.

### Comparing with the PC

The strongest test. The game is deterministic: with the same start and the same buttons, two builds must reach the same state. `trace=N` writes the player's place and the random seed every N vsyncs. Build the PC with `NATIVE_ROUNDS_TWICE=1` and its trace should equal the Vita's, line for line. The first line that differs shows when things went wrong.

## Tests on a PC

`make engine-test` runs the engine's tests, with these of the port among them: the sound mixer, movies, settings file, controls, the memory card and its backups, the Vita's pad, texture rows and triangle sorting. Files in `engine/vita/` that don't touch the hardware (`scene.c`, `cut.c`, `loose.c`, `texels.c`, `order.c`, `behind.c`, `pace.h`) are written so that a PC can test them. Their tests are `engine/tests/vita_*`. Those outside `engine-test` (cutting, pacing, the scene, sprites and textures) are built by hand, and some need a capture or the disc.

`make test` runs the decompilation's own suite, which also checks each link in these documents.

## The guide on the LiveArea page

The Vita shows the pictures in `sce_sys/manual/` by itself. [`manual.py`](../../engine/tools/manual.py) draws them from the text in [`translations/`](../../translations), with the fonts Open Sans (Apache License 2.0) and, for Japanese, Noto Sans CJK JP (SIL Open Font License 1.1), into `engine/vita/manual/`. A language's pages lie in a folder named by the Vita's number for it, as `02` for French. The Vita opens those for its own language, and the English ones beside the folders for a language without any. Change the text, run [`translations.py`](../../engine/tools/translations.py), and commit both. The Vita's own bar covers the lowest 60 lines of a page, so the tool stops if a text reaches them.

## How a release holds no game data

The game's code can't be split from its data by hand: models, tables and texts are compiled in all over. So:

1. **Two builds.** One is complete. In the other, [`skeleton.py`](../../tools/skeleton.py) has blanked every number and text that came from the disc. Both lay out exactly alike in memory.
2. **The recipe.** [`recipe.py`](../../tools/recipe.py) compares them. For each stretch that differs, it finds where on the disc the same bytes lie. The recipe holds only addresses, offsets and lengths.
3. **The kit.** [`kit.py`](../../tools/maker/kit.py) packs the blank program and the recipe. This is the download.
4. **The player's disc.** [`maker.py`](../../tools/maker/maker.py) checks that the disc is the right one, follows the recipe to build `gamedata.bin`, draws the home screen's pictures from the disc's art, and packs the vpk.
5. **At the start,** [`gamedata.c`](../../engine/vita/gamedata.c) copies the data over the blanks, behind the loading bar. It refuses a file made for another build.

Textures, music, movies and stage files are never in the vpk. The app reads them from the disc image as it plays.

A vpk made this way does hold game data. It is for the owner of that disc, and it doesn't belong in a public release: **publish only the kit.** The commands are on the [front page](../../.github/README.md#building-from-source).

### Before publishing

1. Build from a clean tree, both builds and the recipe. `recipe.py check` must find no difference.
2. Search the kit for private paths and names.
3. Install the vpk made from *that* kit on a Vita, start it, play a little, and read the log.
4. Push, then publish the kit.

## Languages

[Translating the port](translations.md) tells how to correct or add one. For the code:

- **The port follows the language set on the Vita** ([`language.c`](../../engine/vita/language.c)), and is English where [`translations/`](../../translations) has no file for it. The game takes the same setting for the Dreamcast's own language, so a new save starts with its text, and Japanese with its voices too. A choice made in the game's Options is kept, as on the Dreamcast.
- **The code holds the English:** `tr("Saves")`, or `TR("Saves")` in a table. A new text also goes into `translations/en.json`. Then [`translations.py`](../../engine/tools/translations.py) makes [`words_table.h`](../../engine/sa1/words_table.h) and the guide's pages, which are committed with it. `tests/test_words.py` finds a text without its line, and a table that is out of date. Logs stay English.
- **The room:** the panel draws a translation no wider than its English text, and makes a longer one smaller, but for a short word, which has room.
- **Backup names** the port makes stay English in the files, so that every language finds them. The list shows them translated.

To see a language without changing the Vita's setting, put `language=2` in `run.txt`: the Vita's number for it.
