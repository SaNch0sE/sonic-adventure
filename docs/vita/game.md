# How the game works

A tour of the original game's code, for finding your way around `src/`, `modules/` and `events/`. All of it is reshaped's work. Names such as `task_create` are theirs, or Sega's where those survive.

## Programs

The Dreamcast has 16 MB of RAM, so the game isn't one program. `1ST_READ.BIN` ([`src/`](../../src), with Sega's libraries in [`sdk/`](../../sdk)) stays in memory. Everything else loads over a shared area as needed: stages and bosses, the adventure fields, the menus, and more than 200 story scenes with a program each ([`modules/`](../../modules), [`events/`](../../events)).

The port links all of them at once. When the game "loads" a program, [`loads.c`](../../engine/native/loads.c) puts that program's starting data back, as a fresh read from the disc would.

## A frame

[`main`](../../src/main.c) is a loop:

1. feed the music streams;
2. `game_mode_step` runs the current mode: the title, the menus, a stage, a field, a movie;
3. update the memory card and the VMU's little screen;
4. send the queued sound commands;
5. `frame_wait` waits for the screen.

Play is counted in 60ths of a second. A normal frame lasts two vertical blanks and runs **two steps of play for one picture**: the world updates 60 times a second and is drawn 30 times. That is why the port aims at 30 fps. It is the game's own rate, not half of something. An optional mode [draws twice for each frame](drawing.md#60-fps).

## Tasks

Nearly everything alive in the game is a **task** ([`task.h`](../../src/system/task.h)): Sonic, a ring, an enemy, the camera, the ring counter. A task has a function that steps it, one that draws it and one that cleans up. It also has a small work record with its position, angles, scale, timers and a `mode`.

Tasks sit in eight levels that run in a fixed order, and a task may have children. Most objects are state machines: `switch (work->mode)`, with a `case` for waiting, moving, breaking and so on. A change made by an earlier task is seen by a later one in the same step, so the order is part of the gameplay.

The game also has cooperative threads ([`thread.h`](../../src/system/thread.h)), which take turns with the main flow. The port gives each a stack of its own ([`threads.c`](../../engine/native/threads.c)).

## Stages, acts and fields

A stage number covers action stages (Emerald Coast is `STAGE_BEACH`), bosses, fields such as Station Square and Mystic Ruins, and the mini-games ([`stage.h`](../../src/stage/stage.h)). Each has up to eight acts. `stage_step_action` runs the ones with an end to reach, and `stage_step_field` the ones you walk around in.

### Placed objects

A stage's objects come from **set files** on the disc: lists of a kind, a position, angles and a few numbers. [`placement.c`](../../src/object/placement.c) holds up to 1,023 of them. It makes a task for an object when a player comes near, and removes it when they leave. A placement can be stopped, as when its enemy is destroyed, so it isn't made again.

### Collision

Two systems work side by side:

- **The land.** A stage's land is a list of parts, each with flags ([`world.h`](../../src/collision/world.h)): drawn, solid, water, sand, slippery, hurts. A part can be solid and never drawn, or drawn and never solid. [`world.c`](../../src/collision/world.c) finds the parts near a player and [`polygon.c`](../../src/collision/polygon.c) tests their triangles. Loops and slopes work because Sonic's "down" can follow the surface.
- **Shapes.** Objects carry spheres, cylinders and boxes. Each step, tasks register theirs in lists by kind (player, attack, item, enemy, ring, wall), and [`collision.c`](../../src/collision/collision.c) tests the lists that matter to each other.

A fast player would jump over thin objects between steps, so the code sweeps along the path in points about 2.5 units apart. That number matters in [one of the quirks](quirks.md#ice-cap-falling-out-of-the-loop).

### Snowboarding

The board in Ice Cap and Sand Hill is the normal player with another set of motions and another way to move. Sonic's board comes with one of two textures, picked by whether the play time is even or odd as the ride begins.

## Models and animation

Models use Sega's Ninja format: a tree of parts, each with points, normals and meshes of strips with a material. An animation gives key frames for each part. [`motion.c`](../../src/draw/motion.c) finds the two keys around the current time and blends between them, and blends one action into the next.

Characters' joints are closed by **welds** ([`weld.c`](../../src/player/weld.c)): lists of points on two parts that must meet. Each frame moves those points together, so an elbow shows no gap.

Most models are lit by a **palette**, not by a formula: a table of 256 colors is indexed by how far a surface turns from the light. An artist could give each stage its own mood by painting a table. [Drawing](drawing.md#models-on-the-gpu) shows how the port keeps that.

## Events

Story scenes are programs too. An event takes control from the player, then runs a script that moves actors along paths, plays motions, moves the camera, opens text and starts voices. `event_in_control` says whether one is running. Mouths move by a list that goes with the text.

Start skips a scene. [`skip.c`](../../src/event/skip.c) comes from the decompilation: it drops a black curtain and runs the script to its end at speed, so everything the scene should change has changed.

The staff roll asks first: Start shows a prompt, and a second Start skips to the story's emblem, which is counted and saved as after the whole roll ([`roll_skip.h`](../../modules/summary/roll_skip.h)).

## Randomness and replays

The attract demos are recordings of button presses, not of positions. They only stay in step if each calculation gives the same result, down to the last bit. Some objects even take a random number only while they are on screen, so what is *visible* can change what *happens*. The port keeps the game's own visibility tests for that reason, and gives wide screens to the drawing alone.

## Downloads

Sega's events are files on the memory card, named `SONICADV_` and three hex digits. As each act starts, [`download.c`](../../src/object/download.c) looks for the highest number and reads that one file: objects to put in the act, texts, textures, a model, sometimes sounds. So one event works at a time, and a change needs no restart. The menus' voices are files too, `SONICADV_V11` to `V19`, of which only the names count: the game picks one of those it finds.

The port shows such files to the game as if they lay on the card ([`card.c`](../../engine/native/card.c)'s lent files), so they take none of its 200 blocks and the save's file stays as it is. [`downloads.c`](../../engine/sa1/downloads.c) reads the player's folder and keeps the choice.

The game believes all that an event says, so [`download_file.c`](../../engine/sa1/download_file.c) checks each place and number in it first. It also makes the file fit this machine: an event's model holds the Dreamcast's own addresses, in the view of its memory without the cache, which is not mapped here.

Two things about the real files:

- Their header has no checksum. On a real card the port's save check would take the whole card for damaged.
- AT&T's third event says it has six textures and brings seven. Ninja goes by the archive's count, and so does the check.
