# Drawing

The port draws with **GXM** (`sceGxm`), the Vita's own low-level graphics library. There is no OpenGL layer in between. [vita2d](https://github.com/xerpi/libvita2d) opens GXM, owns the frame buffers and swaps them, and draws the settings menu's text. The game's picture itself is our own code in [`gxm.c`](../../engine/vita/gxm.c).

## The path of a picture

```mermaid
sequenceDiagram
    participant G as Core 0: the game
    participant D as Core 1: drawing
    participant P as GPU
    G->>G: Ninja calls become records
    G->>D: one picture's records (copied)
    Note over G: goes on with the next frame
    D->>P: solid things at once
    D->>D: sort and batch see-through triangles
    D->>P: see-through things, farthest first
    D->>P: screen filter, if one is on
    P-->>D: shown at the swap
```

### 1. Records

The game calls Ninja: draw this model, with this matrix, in this light. On the Dreamcast those calls write to the PowerVR. Here [`engine/sa1/`](../../engine/sa1) turns each into a **record**, a few plain numbers: which mesh, which materials, where, which shading. The first time a model, a texture or a list of materials is used, its contents go in too. After that, only its number does. [`sa_capture.h`](../../engine/sa1/sa_capture.h) describes the format.

The PC build uses the same records. So one picture can be drawn by two renderers and compared, and a bug in the Vita's drawing shows up as a difference.

Making a record means naming everything the draw uses: the model's bytes, its materials, the light. Done afresh for each draw it was two thirds of the game's core in Mystic Ruins, and nearly all of it gave the answer of the picture before. So [`records.c`](../../engine/sa1/records.c) remembers:

- **Models.** One that stayed the same for 60 draws is read whole only at every eighth. Between those, every point is still read, as a character that stood still may bend by one. Only the act's land gets by with a few points.
- **Materials.** A list made from the same materials under the same state is taken as it is.
- **Palettes.** 8 KB were compared at every draw. Now each task's first draw compares them whole, and its later ones look at a few words.
- **What is out of view.** The game's own test drops these models, and the Vita draws none of them, yet each was named in full. Among Mystic Ruins' grass that was 1,300 of 1,640. Now one picture in eight names them, which is enough to keep their meshes in memory for when you turn around.

A change like these is tested on a PC. `play --capture` writes a run's records to a file, and two builds must show the same in every picture.

### 2. The hand-over

`gxm_picture` copies the finished records into one of two buffers, and two semaphores, `given` and `taken`, pass them to a thread on core 1. The game waits only if both buffers are full. The picture you see is therefore a little behind the game, and in return both cores work at once.

### 3. Reading them

[`scene.c`](../../engine/vita/scene.c) looks each number up and calls a function for each draw. Meshes become plain vertices and 16-bit indices the GPU can read, and they stay in video memory until the game drops the model. This file knows nothing about GXM, so it is tested on a PC.

### 4. Memory the GPU is still reading

The GPU works later than the processor that commands it. Anything written for one picture (matrices, palettes, triangles the CPU places) comes from one of four 2 MB blocks used in turn. A mesh or texture the game lets go is kept for four more pictures before its memory is used again.

## Models on the GPU

The vertex shader places *and lights* a model. It turns the point by three rows of a matrix, measures the angle to the light, and uses it to look up two colors in the game's palette: a base and a highlight. Palettes are bound as a uniform buffer, which the shader indexes like an array. The place in it is rounded down first, as on the Dreamcast. The Vita's own conversion to a whole number went up to the last color, which is white in some palettes.

One vertex shader does all models. Its uniforms choose between palette lighting, a fixed color, the linear and ramp lights of simpler models, and environment mapping, where the normal picks the place in the texture. The few models with several real lights at once are lit on the CPU ([`loose.c`](../../engine/vita/loose.c)), as are sprites, strips and 2D pictures. Those share a second, tiny vertex shader.

The fragment shader is short: texture, color, highlight, fog. It is built in variants by `#define`, so no pixel pays for a branch. The fog rebuilds the PowerVR's method, a 128-entry table looked up by distance.

Shaders are written in Cg and compiled **on the console** by Sony's compiler, `libshacccg.suprx`, through [vitaShaRK](https://github.com/Rinnegatamante/vitaShaRK). A compile takes about 0.1 s, so results are kept in `shaders.bin`. The file starts with a mark made from the shaders' source. When we change a shader, the mark differs and the file is made again.

### Depth is 1/z

The PowerVR compares `1/z`, where larger is nearer. The port keeps that rule, with "greater or equal" as the usual test, so the game's own depth settings mean what they did. The GPU cuts away anything nearer than 1. The title's logo lies at 0.6 and vanished until 2D strips were held at 1.

## Textures

[`texels.c`](../../engine/vita/texels.c) prepares them. The two machines are related, which helps:

| On the disc | On the Vita |
|---|---|
| 16-bit, "twiddled" (square, scrambled for speed) | Copied as it is: the GPU's swizzled order is the same |
| VQ (compressed by a code book) | Unpacked to 16-bit, since the GPU has no such format |
| YUV422 (movies) | Converted to RGB, a row at a time |
| Plain rows | Copied, as a linear texture |

They live in a 48 MB pool of video memory. The processor writes there slowly, one uncached write at a time. A movie picture written texel by texel took 45.6 ms. Making each row in normal memory first and copying it whole took 6.2 ms.

## See-through things

This is the hard part, and where most of core 1's time goes.

The Dreamcast's PowerVR sorts see-through surfaces **for each pixel**, in hardware. The game relies on it and sends glass, water, leaves and smoke in any order. The Vita's GPU blends in the order it is given, so the port has to sort. It works by triangle:

1. **Drop** what is outside the screen: whole groups of triangles by the box around them, then single triangles.
2. **Cut** those that are too deep. The sea in Emerald Coast is two triangles from behind you to the horizon. One depth for all of that is wrong nearly everywhere. [`cut.c`](../../engine/vita/cut.c) first trims such a triangle to the screen's edges, then slices it into slabs by depth. Neighbouring slabs share their corners, and each corner is worked out and stored once. The whirlwind in Windy Valley is cut into 1,400 pieces a picture. When each piece had three corners of its own, that took core 1 about 6 ms longer. A corner's place in the texture needs care too. A model keeps it in 255ths of a texture, and a cut falls between two of those. A leafy wall in the Mystic Ruins jungle stretches one texture over 177 units, so rounding moved it by up to 0.4 of a pixel. The cuts lie at depths from the camera, which creeps long after the player stands still, and the wall wobbled. A cut's corner now has its place up to 128 times finer (`cut_finer`). Its light needs the same care. A see-through triangle's solid pixels are drawn ahead of the list, whole, and its pieces then go over them at the same depth, so either may win a pixel. The pieces were lit by a normal between the corners' own, which came out up to 3% off, and patches of that wall went from one brightness to the other as the camera crept. A cut's corner now carries the colour the whole triangle has at that place (`CUT_LIT`).
3. **Sort** from the farthest. [`order.c`](../../engine/vita/order.c) is a radix sort: four passes over the bytes of the depth, with no comparisons. The merge sort before it guessed branches wrong about half the time and took twice as long. The depth becomes a whole number once, at the start, since comparing floats stalls this processor.
4. **Batch.** A triangle joins an earlier batch that looks the same if nothing drawn between them touches it on the screen. "Looks the same" means the same texture, blending and other GPU settings, whatever model it is from.

Batching across models needs a trick, since each model has its own matrix and light. The see-through vertices are copied into the picture's own memory, each with a number that says where its model's values are. A second vertex shader reads them from there, so one draw call can hold the leaves of many plants. The cave with the island's doors in Mystic Ruins was the heaviest place found, below 30 fps. With this, and with less work done again for every model, its picture went from 33.7 ms on core 1 to 13.8.

### Not everything called see-through is

The title's rippling water is 4,000 triangles, blended at 254 of 255. Sorting them took core 1 to 15.9 ms of the 16.7 it has for a picture there. A material that hides at least 254 of 255 of what lies behind it, under a texture with no transparency, is now drawn as solid. No color differs by more than a step, and the title takes 3.0 ms.

### Solid pixels first

Sorting by triangle still fails where two surfaces almost touch, such as Sonic's pupils on the whites of his eyes. A material like that is mostly solid with a soft rim. So its fully solid pixels are drawn first, with depth, by a shader variant that discards the rest. Then the whole is drawn again in the sorted list. For a solid pixel, that gives what the PowerVR gives.

### What lies behind what

The middle of a triangle says little about a large one. A shop window in Speed Highway hangs just in front of a long tinted wall whose middle is nearer to you, so the wall was drawn over it. The ground off a beach lies a few units under water that is cut into thick slabs, and showed as dark wedges along the shore ([issue 2](https://github.com/SaNch0sE/sonic-adventure/issues/2)).

So the sorted list gets a second look ([`behind.c`](../../engine/vita/behind.c)). It is walked from the farthest triangle, and before one is drawn, any later one that lies behind it where both show is drawn first. Two flat triangles settle that exactly: on the screen, 1 over the depth of a flat surface is a plane, so it's enough to clip one triangle by the other and compare the two planes at the corners of what is left.

Testing every pair would take far too long, so most never get that far:

- Only the largest 450 or so triangles of a picture are looked at. Small ones hide little when they are wrong.
- Their boxes on the screen are compared eight at a time.
- At most 3,000 pairs of triangles are clipped. Past that, the rest keep their place in the sort.
- Two triangles that only add light come to the same in either order. Two with [solid pixels](#solid-pixels-first) are right already, but for their rims.

Over 1,486 pictures from the game's stages, fields and bosses, the pixels that clearly differ from a sort of each pixel fell from 40 a picture to 17 (of 130,560). An earlier rule, for flat water alone, is gone, as this covers it. What stays wrong are surfaces that really pass through each other, and the soft rims of leaves in one tree.

### Foam on the shore

At Station Square's beach a strip of see-through foam slopes down into the see-through sea. Each of its triangles starts above the water and ends under it, so none of them can be drawn wholly before the sea or wholly after it. They took turns, and green teeth stuck out into the water.

Such a triangle is cut in two where it meets the water ([`cut.c`](../../engine/vita/cut.c)), and then each half has a right place. The water is any flat see-through group of triangles at least 100 units wide. The game draws it after the foam, so the renderer goes by where it lay in the last picture. What stands in the water is cut as well: Tails' see-through tail, left whole, crossed both the sea and the foam, each of the three waited for another, and one tooth stayed. Only glows are left whole.

### Shadows on glass

The game's round shadows are two small triangles, 0.3 units over the floor. On a solid floor nothing can go wrong. On a see-through one, such as the Egg Carrier's green glass, both go through the sort, and the middle of a large glass triangle says nothing about the place where the shadow lies. As the camera moved, the glass went over the shadow in one picture and under it in the next, and the shadow blinked.

Here too the plane settles it. The game draws every such shadow with one model, so its draws carry a mark (`SA_DRAW_SHADOW`). A see-through triangle whose plane lies just under a whole shadow, by up to 15% of the eye's height over it, goes before that shadow (`cut_under`). The floor moves back, and not the shadow forward, since the shadow would then pass the feet that stand on it.

This is close to the Dreamcast's result, not equal to it. Two see-through triangles that pass through each other can still blend in the wrong order, unless one of them is [water](#foam-on-the-shore).

### Signs on walls

The game hangs its signs 0.01 units in front of their walls. The PowerVR tells such a gap apart at any distance. The Vita's GPU rounds a triangle's corners to a part of a pixel, and on a wall seen at a flat angle that shifts the depth by more than the gap. So the wall showed through its signs, in other places as the camera moved.

Such a piece is now drawn nearer by what its own slope makes of one pixel. The rest is finding the pieces, since one that lies *behind* a wall has to stay hidden:

- As an act's ground loads, [`lying.c`](../../engine/sa1/lying.c) looks for pieces that lie close before another one that faces the same way. On the Vita this adds up to 0.6 seconds to the loading.
- A whole material is moved where at least half of it lies so. Where less does, it goes by the strip. The ripples on the walls of the pond before Ice Cap are one material: the lower strip lies exactly on the rock, and the upper one slopes to 0.6 units behind it. Only the lower one is moved, under a copy of the material.
- A small flat see-through object counts too, as Sky Deck's arrows and the shadows of things that move. So do two posters in Speed Highway that lie exactly in their wall.
- Only the side that a piece shows is moved. From behind, the piece lies past its wall, and moving it would bring it through. Big's ledge in Ice Cap looked like ice at one end until this was so.

## 60 fps

Off unless you ask for it: **Frame rate** in the settings menu's Display tab, or `fps = 60` in `settings.ini`. It is the decompilation's own mode ([`present.c`](../../src/system/present.c)), and it works in stages and fields. Menus, scenes and mini-games keep their own rate.

A frame of play still takes two steps in 33.3 ms, so the game runs at its own speed. What changes is the pictures. The first step's picture is shown at the frame's middle. A second is then drawn from what the second step left, without running any more of the game.

**It moves between 30 and 60 by itself.** Before each second picture the game works out whether it will fit: the time of the first step, of the second, of the extra drawing, and of core 1's last picture. Three frames in a row with room to spare turn 60 on. Two misses within a second turn it off.

Those rules need a clock. The port's game clock used to move only at the screen's beats, so every frame looked free. While 60 is on it now counts real time between them. The game also asks core 1 how long its last picture took, where it used to ask the PowerVR.

One difference mattered. On a Dreamcast the second step starts at once. Here it first waits for the screen, and those 7 ms of waiting were counted as work. That kept Emerald Coast at 30 for nine frames in ten. Without them, 82 in 100 frames of the same run showed both pictures.

The other was loading. The game expects the second step to cost the same share of the first as it last did. A step that loads something can take five times its usual share, once, and that kept 60 off for up to two seconds. Now one such step is passed over, and only a second in a row counts. In Windy Valley 78 in 100 frames showed both pictures, up from 70.

The third was the margin. A picture had to leave a tenth of a beat free, so 15.0 of its 16.7 ms, in case the next takes longer. The cave by the ice door in Mystic Ruins takes 15.1, and stayed at 30 with half of the console idle. Core 1's time is steadier than that: at a standing view it strays by some 0.6 ms. The Vita now leaves a twentieth, and that cave holds 60.

One idea for the same cave was tried and dropped: finding the big walls first, and skipping what stands wholly behind them. It hid some 40% of the see-through triangles, but looking for the walls took about 5 ms, and what they hid would have taken 1.5 to 3.

To draw its second picture, a frame keeps part of what it drew for the first in stores of a fixed size. They were sized for the Dreamcast's 16 MB, and when one runs out, the game goes back to 30 fps. Casinopolis's act 4 did that all the time, with both cores mostly idle. The Vita's stores are four times as large (`STORES_BY`, 0.6 MB more), and that act went from 46% of its frames at 60 fps to 99%.

## 16:9

The game shows more of the world to the sides, and nothing is stretched. The world is drawn into the screen's full 960 pixels instead of the 725 that 4:3 takes. Menus, movies and attract demos stay 4:3. The rules come from the decompilation ([16:9](../../ENGINE.md#169)). One was added here: when a cutscene's painted backdrop grows to fill the wide screen, its 3D scene grows by the same 4/3. Without it, Sonic stood on the city lights instead of the roof.

## Screen filters

With a filter on ([`filter.c`](../../engine/vita/filter.c)), the picture goes to an offscreen surface first, then to the screen through one more shader.

The first version worked out the scanlines and the mask in the shader and cost about 12.5 ms of GPU time. Now the CPU bakes them into tiny textures whenever a setting changes, and the curve into a grid of 32 × 18 cells. The shader is left with three texture reads and a few multiplications for each pixel, about 2 ms in all. With the filter off, none of this is even allocated.

## The settings menu

Select freezes the game inside its own wait for the screen. No records come, so the drawing thread rests, and the game's thread draws the last picture with the menu over it. In the Graphics tab that picture goes through the filter being edited, so changes show live. [`panel.c`](../../engine/sa1/panel.c) holds the menu's rules and knows nothing about drawing.

## The loading screen

It comes before any of this exists: the game's data isn't in memory yet, and GXM isn't open. [`loading.c`](../../engine/vita/loading.c) draws letters and a bar with the CPU, straight into a frame buffer.
