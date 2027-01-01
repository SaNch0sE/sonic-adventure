# Quirks and patches

The rule: **keep the original's behaviour, bugs included, unless it crashes or breaks the game here.** The source tags more than a thousand of its bugs with `@bug`, and most stay ([Source tags](../../TAGS.md)).

Changes to the game's code sit under `#ifdef NONMATCHING`, so the byte-for-byte build is untouched. A commit after an entry holds the details and measurements: `git show COMMIT`.

## Bugs in the original game

These are in the European disc's own code. A Dreamcast often survives them by luck: a read through a null pointer lands in its boot ROM and returns *something*. On the Vita it is a crash.

### Ice Cap: falling out of the loop

Fixed in `0b1e733`, in [`collision.c`](../../src/collision/collision.c).

A player's path is tested at points 2.5 units apart. A head "bumps" the bottom of a box only when it is within 2 units of it. Rise faster than that and no point sees the bump. The code then thinks you are deep inside the box and pushes you out of its nearest *side*.

Over the loop in Ice Cap's act 1 hang wide invisible boxes. A fast jump off the loop moved Sonic about 170 units sideways in one step, through the cave's wall and out of the stage. The patch keeps a player who was under a wide box under it. In scripted runs on a PC: 4 falls in 663 runs before, 0 in 778 after. It hasn't been compared with a real Dreamcast.

### Ice Cap: a crash after dying in act 1

Fixed in `fdd35f3`, in [`placement.c`](../../src/object/placement.c).

Changing act packs the objects that must stay to the front of the list. If one is already in its right place, the later releases copy it onto itself and then clear it. The next death makes that empty entry active, and the game reads through a null pointer. The Japanese release has an `else` that avoids this.

### E-102 aims at a boss

Fixed in `bce9fb8`, in [`e102_shot.c`](../../src/player/e102_shot.c).

When Gamma shoots something, the later releases check the target's parent. A boss has none, so the fight against E-101 mkII ended in a fault.

### Sky Deck: a full list of targets

Guarded in [`targets.c`](../../modules/stg06/targets.c).

Sky Deck's platforms, cylinders and cannons each take one of 100 entries in a list. When it is full, the function returns null, and all ten callers write through it. A Dreamcast ignores a write to its boot ROM. We have only seen the list fill up when a test run jumped from place to place, so normal play may never reach it. The late ones now share a spare entry that nothing searches.

### Amy's ending: a sound file that isn't there

Fixed in [`sound.c`](../../src/sound/sound.c).

The scene after Amy beats Zero asks for a sound file, `e_0072.mlt`, that isn't on the disc. The original never checks, and sends whatever is in that part of memory to the sound chip. The modern builds stopped at any failed read, so the story ended with "The game couldn't read a file from its disc". Now a missing sound file is skipped, and the sounds already loaded stay. It is the only sound file a scene asks for and the disc lacks.

### Pausing beside an upgrade item

Fixed in [`records.c`](../../engine/sa1/records.c).

The items that give a new move throw off small sparkles, about three a second. A sparkle that is over is only marked as gone, and leaves its list at the next step. A paused game draws its lists without a step. So a pause at the wrong moment drew a sparkle past its last frame, with a picture number from whatever follows its table in memory. The Dreamcast reads some nonsense and goes on. In the released Vita build an address follows the table, and the game crashed ([issue 4](https://github.com/SaNch0sE/sonic-adventure/issues/4)). Now nothing marked as gone is drawn.

### Knuckles stays a ball

Fixed in [`knuckles.c`](../../src/player/knuckles.c).

With the fighting gloves, holding the attack button fills a charge, and letting go sends Knuckles at the nearest target. A jump lets go of it too, but by then the jump has curled him up. The attack takes over from the jump, and only the end of a jump uncurls him. With no target near he dropped back down still marked as a ball, and flickered between a red ball, nothing and himself until the next jump landed. He showed nothing because the ball's short animation was asked for a frame of his longer standing one. Now the attack uncurls him as it starts.

### The buzz of the dolphins

Kept as it is. While Sonic stands in one spot of Emerald Coast, the game starts a four-second dolphin sound every other step, 30 times a second. It buzzes in Flycast too. Our mixer made it far worse at first, and [that part](sound-and-movies.md#which-channel-plays) is fixed.

### The Egg Carrier's wind stops at Tails' attack

Changed on purpose, in [`sound.cpp`](../../engine/pc/sound.cpp), so this departs from the original.

Hold Tails' rapid attack in the Egg Carrier for about two seconds and the wind stops for good ([issue 7](https://github.com/SaNch0sE/sonic-adventure/issues/7)). Each swing takes a new channel and holds it, all 48 fill, and the driver then takes the wind's, which are the first it looks at. The game starts the wind once, so it never comes back. A Dreamcast should do the same: the disc's own driver, run in Flycast's ARM7 and AICA code on the commands the port sent, lost the wind within 0.02 s of the port. Nobody has checked a real one.

Now the mixer leaves a looping sound the game still holds alone while another channel can go. Nothing changes until all 48 are taken.

## Bugs in the modern builds, now fixed here

These came from code written for the PC and Dreamcast ports, or from how those builds are put together.

| What you saw | Cause | Commit |
|---|---|---|
| Crash as Big in Chaos 6 | A faster search for animation keys trusted a count that the game sometimes fills with something else. The original's slow search never needs it. [Reported](https://github.com/reshaped/sonic-adventure/issues/38) | `8e85fd8` |
| Tails' opening scenes ended by themselves | Two functions share an address in the original, and the wrong name was called. That is harmless on a Dreamcast | `1157060` |
| Long colored strips from Sonic's arms and legs after a train ride | A shortcut that lets characters share saved weld points outlived the character | `efb7fb2` |
| The game turned Japanese after saving in 16:9 | The port's "16:9" bit in a save was one of the European release's language bits | `3929a33` |
| A new page of text flashed the last page | The Dreamcast draws a frame later than it uploads text. Our records don't | `a78b405` |
| Sonic's snowboard was white, about every other ride | Two of the disc's 441 texture files have a shorter header, and the loader looked for the picture in the wrong place | `ac263e8` |

## Changes on purpose

| Change | Why | Commit |
|---|---|---|
| **Start** doesn't skip a scene in its first second | A tap meant for a menu skipped scenes nobody had seen | `a2756b1` |
| **Start** twice skips the staff roll | The original makes you sit through it, about four minutes after each story | `b6c87ae` |
| Tails' two afterimages draw only his tails | The original draws all of him twice more, where nobody can see it, and the Vita has to sort each triangle | `e1807ff` |
| The **L + R + D-pad** shortcuts do nothing | The game sees L, R and the D-pad as you hold them, as in the original. 16:9 and [60 fps](drawing.md#60-fps) are in the settings menu | `1cb1e17`, `4f9d8f3` |
| **Select** pauses through the game's own pause | The menu can then never open in the middle of a frame or over a death | `5bfd875` |
| The right stick moves the camera, and the D-pad doesn't | The Dreamcast's D-pad looks around, and here it walks too, which ended the look at once. The camera now has a pad of its own ([`camera_pad.c`](../../engine/sa1/camera_pad.c)): the right stick, or the D-pad if you choose so | `fe18b16` |
| The VMU opens in the game's place, never beside it | Both change the same memory card, and the game keeps its own copy in memory. So the app starts either one ([`vmu_play.c`](../../engine/vita/vmu_play.c)) | `6c6cdb1` |

## Lessons from porting

### Numbers must round the same way

The Dreamcast's processor rounds toward zero, and a small difference can put Sonic on the other side of a wall. So the game's code runs with the Vita's floating-point unit set the same way. That rules out its fast vector unit (NEON) for gameplay, because NEON always rounds to the nearest. Drawing and sound use NEON freely.

The Dreamcast also multiplies and adds with a single rounding, in its matrix and dot product instructions, and the Vita has no such instruction. With two roundings, the last digit differed in 79% of matrix results. That was enough for Amy to fall through the Egg Carrier's floor after E-102 frees her: she is put exactly on the line between two triangles, and each found her just outside. So [`play_math.h`](../../engine/vita/play_math.h) works those instructions in double precision, which gives the Dreamcast's result to the bit. It costs the game's core about 0.2 ms a frame.

One difference remains: sums and products in the game's own C still round twice. To test the rest, the PC can be built to [round there as the Vita does](development.md#comparing-with-the-pc), and the two then agree bit for bit.

### An address one past the end stays behind

Each of the game's programs has its zeroed memory marked by a start and an end address. The last program is Tikal's, and its end was also the end of the whole app's memory. The Vita rarely loads an app where it was linked, so the packed file lists every address to move, by the segment it lies in. An address one past the last segment lies in none, so `vita-elf-create` leaves it as it is, without a word.

So Tikal's memory started in the right place and "ended" far below it. Its size came out as nearly 4 GB, and clearing it crashed the game each time it loaded Tikal's past. Chaos 7 loads the same program. [`gamedata.c`](../../engine/vita/gamedata.c) now keeps 16 spare bytes at the very end, and the build stops if a program ends there again.

### The kernel checks the stack

A Vita thread that calls the system while its stack pointer is outside its own stack is killed. The game has threads of its own that switch stacks. All of those stacks are therefore cut from one big Vita thread's stack.

### A late frame made the next one late

At 30 fps a frame has two beats of the screen, and it is fine to miss the first if the second is met. Our timer started a new beat after each late one. A frame with 19.7 ms of work then took 36.4 ms instead of 33.4, which gave 27.5 fps however fast the drawing was. [`pace.h`](../../engine/vita/pace.h) now keeps the beat, as the Dreamcast's screen does (`9e79e44`).

### "Lag" may be sound

A player reported a stutter in Ice Cap's avalanche. The picture never missed a frame. 438 blocks of *sound* were late (`a0c5f50`). The log gives late frames and late sound blocks on separate lines, so look at both first.

### Measuring changes what you measure

Writing the run's state to the log caused spikes of 45 to 63 ms, which looked like slow frames. Timers around each small piece of drawing added 9 ms. Compare whole runs of the same script, and add fine timers only to learn the proportions.

### Black rims on leaves

The pass that draws [solid pixels first](drawing.md#solid-pixels-first) was set up like other solid draws, which ignore the texture's transparency. So it drew the leaves' transparent black corners as well. One flag fixed it (`3cad705`).

## Known limits

- Only the European disc (MK-5100050 V1.003) works in releases.
- The main story has been finished on a Vita, with the C missions. Not every B and A mission has been tried.
- Crossing see-through surfaces can still blend [in the wrong order](drawing.md#see-through-things).
- Two single hitches of about 70 ms were seen in the snowboard ride's upper part. Their cause isn't known.
