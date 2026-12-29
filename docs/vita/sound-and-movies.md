# Sound and movies

## The Dreamcast's sound chip

The Dreamcast has a separate sound processor, the **AICA**: 64 channels, a small effects processor (DSP), 2 MB of memory and its own ARM7 running Sega's driver, `MASARU.DRV`. The game never touches a sample. It sends commands such as "play note 60 of program 8".

The port runs neither that ARM7 nor its driver. [`sound.cpp`](../../engine/pc/sound.cpp) does what they would do: it reads the game's instrument banks, chooses a channel, and mixes. The PC build uses the same file. [`audio.cpp`](../../engine/vita/audio.cpp) runs it on core 2.

Sound is made in blocks of 512 frames at 44.1 kHz, so each must be ready within **11.61 ms**. A late block is a click or a stutter you can hear.

### What a note needs

A voice reads its sample (16-bit, 8-bit or ADPCM) at its pitch, and passes it through:

- an envelope: attack, decay, second decay, release;
- an LFO that wobbles pitch or volume, read from a table of 256 steps as on the chip;
- a low-pass filter with an envelope of its own;
- its volume and pan, and what it sends to the DSP for echo.

### Which channel plays

The driver uses 48 channels for notes, and how it picks one can be heard. In Emerald Coast, the game asks for a long dolphin cry every other step while Sonic stands in one place. Our first mixer let all the copies pile up into a buzz. The driver's own rule, taken from its code, leaves about 11 copies sounding. With it, the port matched a recording from Flycast to within 0.2 dB. We depart from it in one case, to keep [a stage's looping sounds](quirks.md#the-egg-carriers-wind-stops-at-tails-attack).

### Making it fast enough

A straightforward mixer works out every envelope and curve for each sample. In busy scenes that took more than the 11.61 ms. These things fixed it:

- **Runs.** `voice_run` handles a stretch in which nothing about a voice changes, or its level or its filter moves at a steady rate. It stops just before the next event, and `voice_frame`, the slow and exact form, takes that one frame.
- **One kind of work at a time.** A run first works out where all its frames read the sample, then reads them, then filters them, then sets their volume. Done frame by frame, each asked several questions of the numbers it had just made, and the Vita's processor waits for every such answer. Four frames at once also suit its vector unit.
- **One decoding for all.** Knuckles' charge plays one ADPCM sample at up to 48 places at once, at almost four times its speed, and unpacking it for each took about half of their time. A sample always unpacks to the same numbers, so the last eight samples (of up to 32,768 numbers each, 512 KB in all) are kept unpacked, and every voice reads from there.
- **The DSP as code.** All 122 of the disc's banks with a DSP program hold the same one. [`dsp_program.py`](../../engine/tools/dsp_program.py) turns it into plain C++ at build time. In Sky Deck, the echo went from 11.0 to 2.8 ms a block. What one step leaves for another stays in a variable, and only what a later sample reads goes to memory. Any other program would still run in an interpreter.
- **The echo rests.** That program ran for every sample even in silence. Now it stops once nothing has been sent to it, and nothing heard from it, for as long as its longest echo. The next sound wakes it.
- **The compiler** gets to use the Vita's vector unit here. The game's own code can't, as [below](quirks.md#numbers-must-round-the-same-way).

When something sounds wrong, first ask whether each voice took the fast path. Ice Cap's avalanche stuttered for five seconds because its rumbles use a filter that "moves" at a rate of zero. The mixer saw a moving filter and took the slow path for all 48 voices. Knuckles' charge strikes a note with a filter that really moves, up to 48 at once, so now a moving filter runs too.

## Music and voices

Music is **ADX**, a simple compressed format of CRI's. The port decodes it on the sound thread.

Songs run up to 15 MB. Loading one whole needs a single free block of that size, which can be missing after hours of play. Then the music would silently not start. So files over 512 KB stream from the disc through a 1 MB ring, two 16 KB pieces a frame at most ([`sound.c`](../../engine/sa1/sound.c)). A looping song sends its loop again and again, so the sound thread just plays what is next. The mixer says how much room its ring has. The game once worked that out from the time instead, and where the mixer fell some five seconds behind, the ring turned a piece away and the song ended.

## Movies

Movies are Sega's **SFD** files: MPEG-1 video and ADX sound, mixed together. They play from the player's own disc, with no conversion. [pl_mpeg](https://github.com/phoboslab/pl_mpeg) decodes the pictures.

- [`sfd.c`](../../engine/sa1/sfd.c) reads a file 64 KB at a time. Read whole, the 47 MB opening didn't fit in the Vita's memory.
- A thread on core 2, below the mixer, decodes ahead into a ring of four pictures. Decoding the heaviest movies took about 23 ms a picture, too slow beside the mixer: the start of Amy's story dropped 88 of its 601 pictures. [`mpeg.h`](../../engine/sa1/mpeg.h) does pl_mpeg's three busiest jobs in forms that the Vita's vector unit can run, with the same pictures to the byte. Now it drops 1.
- Another thread reads the sound, so a movie starts at once: the opening took 5.6 s to start before that, and 0.08 s after.
- The sound's clock chooses the picture. If decoding falls behind, a picture is skipped or held, and the two stay together.
