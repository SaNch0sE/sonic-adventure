# Skins for the VMU

When the VMU runs by itself, a skin draws a handheld around its screen. Each skin is a text file on your Vita:

    ux0:data/sonicadventure/skins/NAME.skin

The app puts its own there: `vmu`, `gray`, `violet` and `dark`. **R** goes to the next skin in the folder and **L** to the one before. Between the last and the first lies the plain grey design, which is no file and always there. The app remembers one skin for each way you hold the Vita.

- **Change one:** edit its file. An update of the app then leaves your version alone. Files you never changed can get better with an update.
- **Add one:** copy a file under a new name. The name takes small letters, numbers, `-` and `_`, up to 23 of them.
- **Get the original back:** delete the file. The app still has its own copy inside, and shows that.
- **See a change at once:** while a skin shows, the app looks at its file once a second.

If something in a file is wrong, you see the plain design and a red bar that tells the file, the line and the reason:

    violet.skin, line 12: there is no "boxx"

## A whole skin

```
; my first skin. everything after a ; is a note
[upright]
screen 80 106 8
buttons soft
ink #303030
body #e0b040 16 12 528 772 30 30 30 0
box #404040 68 94 476 374 8
words #303030 272 420 large 0 MY SKIN
pad 142 566 76 26 #404040 #202020 #808080
button A 324 604 40 #c03030 #801818
button B 440 566 40 #c03030 #801818
button MODE 250 690 14 #808080 #505050
button SLEEP 330 690 14 #808080 #505050
```

A file has an `[upright]` part, a `[sideways]` part, or both. Upright, the page is **544 wide and 960 high**. Sideways it is **960 wide and 544 high**. All numbers are pixels, from the left and from the top. Colors are written `#rrggbb`.

## What each part needs

| Line | Meaning |
|---|---|
| `screen X Y SIZE` | the VMU's screen: its left top corner, and 3 to 13 pixels for each of its 48 by 32 |
| `ink COLOR` | the color of the buttons' names |
| `body COLOR ...` | the body, before any other shape |
| `pad X Y LENGTH ARM COLOR EDGE ARROWS` | the d-pad: its middle, how long its arms are and half their width. `none` for the arrows gives a dent in the middle. `drawn` in place of the three colors leaves the drawing to your shapes |
| `button NAME X Y RADIUS COLOR EDGE` | one for each of `A`, `B`, `MODE` and `SLEEP` |

Two things can follow a button: `slant LENGTH` makes it long and slanted, and `label X Y` moves its name, counted from the button's middle.

`buttons shiny` or `buttons soft` chooses how they catch the light.

The buttons have to lie apart from each other and off the screen. Upright they end above 790, and sideways above 464, where the hints begin. They work by touch both ways, and light up with the Vita's own buttons too.

## Shapes

They are drawn in the order of their lines, and only on the body.

| Line | Shape |
|---|---|
| `body COLOR LEFT TOP RIGHT BOTTOM R1 R2 R3 BOW` | a box with round corners: the upper two, the lower left, the lower right. BOW lets its top and bottom bend outward |
| `body COLOR LEFT TOP RIGHT BOTTOM NAME` | an outline of your own (below), which lies in that box |
| `box COLOR LEFT TOP RIGHT BOTTOM RADIUS` | a box |
| `round COLOR X Y RADIUS` | a circle |
| `line COLOR X1 Y1 X2 Y2 HALF` | a line with round ends, HALF its width |
| `four COLOR X1 Y1 X2 Y2 X3 Y3 X4 Y4 RADIUS` | any four corners, and a rim around them |
| `shape COLOR NAME INSET` | an outline of your own, made smaller by INSET |
| `holes COLOR X Y ACROSS DOWN STEP RADIUS` | rows of small holes, as for a speaker |
| `words COLOR X Y small LEAN TEXT` | text with its middle at X, `small` or `large`. LEAN 14 looks like italics |

An outline is a list of corners, each `X,Y,BEND`. BEND says how far from the corner the edge begins to curve:

```
outline glass 48,82,16 496,82,16 490,420,36 272,450,180 54,420,36
shape #2b2d2f glass 0
```

## Light

Light makes flat colors look like plastic. A dark color makes shadow.

| Line | Light |
|---|---|
| `light COLOR X Y WIDE HIGH STRENGTH TURN` | a soft oval. STRENGTH is in percent, TURN in degrees |
| `rim COLOR WIDTH STRENGTH` | along the inside of the body's edge |
| `window COLOR X1 Y1 X2 Y2 X3 Y3 X4 Y4 RADIUS` | as `four`, and `band` goes around it |
| `band COLOR DISTANCE WIDTH ABOVE BELOW LEFT RIGHT` | a soft line around the window, with its own strength on each side |

`dark.skin` uses all of these.

## Sharing one

A skin is only text, so it is easy to share. Please leave out names and logos of companies: the app's own skins use words like "CHAO GEAR" for that reason.
