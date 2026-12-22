#!/usr/bin/env bash
# The settings panel's rules, headless on the PC (engine/sa1/panel.c): Select
# opens it in the menus and freezes the game, a cutscene refuses it, gameplay
# goes through the game's own pause, a held Select doesn't reopen it, and the
# music keeps playing while it is open. with the Vita's Graphics tab (play's
# --panel_graphics 1), R and L switch tabs and never reach the game, and the
# filter and its tuning change; without it, R does nothing.
#
# It plays build/engine/native/play (REGION=eu make pc) from key scripts. The
# inputs come from the environment, since they are a player's own:
#   SA_CARD        a memory card file with a save (copied for each run)
#   SA_MENU_KEYS   keys that reach character select by vsync 1270
#   SA_RIDE_KEYS   keys that ride the train into Mystic Ruins' play
#   SA_RIDE_AT     a vsync in Mystic Ruins' play, where Start would pause
#   SA_NEW_KEYS    keys that start a new save (no card) into the opening event
#   SA_FADE_AT     a vsync of SA_RIDE_KEYS' arrival in Mystic Ruins, where Start
#                  can't pause (the stage fades in)
#   PANEL_TMP      where the runs' files go (default: a new temporary folder)
# Each check prints PASS or FAIL with what the log showed; the exit status is
# the count of failures.
set -u
cd "$(dirname "$0")/.."

PLAY=${PLAY:-build/engine/native/play}
ORIG=${ORIG:-orig}
T=${PANEL_TMP:-$(mktemp -d)}
mkdir -p "$T"
for v in SA_CARD SA_MENU_KEYS SA_RIDE_KEYS SA_RIDE_AT SA_NEW_KEYS SA_FADE_AT; do
    if [ -z "${!v:-}" ]; then
        echo "panel_runs: set $v" >&2
        exit 99
    fi
done

SELECT=100000 # PAD_PORT_SELECT, in the key scripts' hex
RIGHT=80
DOWN=20
CROSS=4
CIRCLE=2
TAB_L=20000 # PDD_DGT_TL
TAB_R=10000 # PDD_DGT_TR
GRAPHICS="--panel_graphics 1" # the Vita's Graphics tab, on the PC for these runs
failures=0

pass() { echo "PASS $1: $2"; }
fail() { echo "FAIL $1: $2"; failures=$((failures + 1)); }

# keys BASE OUT [VSYNC BITS LENGTH]...: BASE with BITS held on top of its
# buttons for LENGTH vsyncs from VSYNC. the base's sticks stay
keys() {
    local base=$1 out=$2
    shift 2
    python3 - "$base" "$out" "$@" <<'EOF'
import sys
base, out, rest = sys.argv[1], sys.argv[2], sys.argv[3:]
lines = []
for line in open(base):
    p = line.split()
    if len(p) < 2:
        break
    lines.append((int(p[0]), int(p[1], 16),
                  int(p[2]) if len(p) > 2 else 0, int(p[3]) if len(p) > 3 else 0))
adds = [(int(rest[i]), int(rest[i + 1], 16), int(rest[i + 2]))
        for i in range(0, len(rest), 3)]
def base_at(v):
    held = (0, 0, 0)
    for at, b, x, y in lines:
        if at <= v:
            held = (b, x, y)
    return held
cuts = sorted({at for at, *_ in lines} | {a for a, _, _ in adds} |
              {a + n for a, _, n in adds})
with open(out, "w") as f:
    for v in cuts:
        b, x, y = base_at(v)
        for a, bits, n in adds:
            if a <= v < a + n:
                b |= bits
        f.write("%d %x %d %d\n" % (v, b, x, y))
EOF
}

# run NAME CARD KEYS VSYNCS [--audio WAV]: a headless run, its log in
# $T/NAME.log. CARD "-" gives a card path that holds no file
run() {
    local name=$1 card=$2 keys=$3 vsyncs=$4
    shift 4
    local path=$T/$name.card
    rm -f "$path"
    if [ "$card" != - ]; then
        cp "$card" "$path"
    fi
    "$PLAY" --headless 1 --pace 0 --card "$path" --keys "$keys" "$@" \
        "$ORIG" "$vsyncs" >"$T/$name.log" 2>&1
}

# frames NAME VSYNCS: the frames the progress line at VSYNCS counts
frames() {
    sed -n "s/^sa1: at ten seconds after $2 vsyncs: \([0-9]*\) frames.*/\1/p" \
        "$T/$1.log" | head -1
}

count() { grep -c "$2" "$T/$1.log"; }

# loudness NAME FROM TO: the half-second windows of NAME's WAV between two
# vsyncs: their count, and their least and most RMS
loudness() {
    python3 - "$T/$1.wav" "$2" "$3" <<'EOF'
import array, math, sys, wave
w = wave.open(sys.argv[1])
rate = w.getframerate()
data = array.array("h", w.readframes(w.getnframes()))
vsync = 16683350e-9
start = int(int(sys.argv[2]) * vsync * rate)
end = int(int(sys.argv[3]) * vsync * rate)
half = rate // 2
rms = []
for at in range(start, end - half + 1, half):
    window = data[2 * at:2 * (at + half)]
    rms.append(math.sqrt(sum(s * s for s in window) / max(len(window), 1)))
print("%d %.0f %.0f" % (len(rms), min(rms) if rms else 0, max(rms) if rms else 0))
EOF
}


# menu: Select at character select (its song playing from about vsync 1300)
# opens the panel; Right flips the aspect and Circle closes it. the game is
# frozen meanwhile: 60 frames fewer. on the PC the card's save sets the aspect
# the panel starts from, which the re-press run below reports as kept
keys "$SA_MENU_KEYS" "$T/menu.keys" 1500 $SELECT 30 1530 $RIGHT 30 1560 $CIRCLE 6
cp "$SA_MENU_KEYS" "$T/plain.keys"
run menu "$SA_CARD" "$T/menu.keys" 1900
run plain "$SA_CARD" "$T/plain.keys" 1900
closed=$(grep -o 'panel: closed after [0-9]* vsyncs, aspect [^ ]* ([a-z]*)' "$T/menu.log")
after=$(echo "$closed" | sed -n 's/.*after \([0-9]*\) vsyncs.*/\1/p')
if [ "$(count menu 'panel: open (menu)')" = 1 ] &&
    echo "$closed" | grep -q 'aspect [0-9:]* (changed)' &&
    [ -n "$after" ] && [ "$after" -ge 58 ] && [ "$after" -le 60 ]; then
    pass menu "open (menu), $closed"
else
    fail menu "$(grep 'panel:' "$T/menu.log" | tr '\n' ';')"
fi
m=$(($(frames menu 1800) - $(frames menu 1200)))
p=$(($(frames plain 1800) - $(frames plain 1200)))
# the frames the freeze cost are the vsyncs the panel counted
if [ "$((p - m))" = "${after:-x}" ]; then
    pass frozen "frames 1200-1800: $m with the panel, $p without"
else
    fail frozen "frames 1200-1800: $m with the panel, $p without"
fi

# cutscene: Select in the opening event (a new save) is refused
keys "$SA_NEW_KEYS" "$T/event.keys" 2000 $SELECT 10
run event - "$T/event.keys" 2300
mode=$(sed -n 's/^sa1: at ten seconds after 1800 vsyncs: .*game_mode \([0-9]*\).*/\1/p' "$T/event.log")
if [ "$(count event 'panel: refused')" -ge 1 ] && [ "$(count event 'panel: open')" = 0 ]; then
    pass cutscene "refused, no open (game_mode $mode at 1800)"
else
    fail cutscene "$(grep 'panel:' "$T/event.log" | tr '\n' ';') game_mode $mode"
fi

# gameplay: Select in Mystic Ruins asks the game's pause, opens once the
# game has paused, and Circle leaves the pause screen up. play runs two
# vsyncs a frame, with a wait between its steps: Select on each of a frame's
# two vsyncs, so one reaches the panel between frames and one mid-frame
START=8
for at in "$SA_RIDE_AT" $((SA_RIDE_AT + 1)); do
    keys "$SA_RIDE_KEYS" "$T/ride$at.keys" "$at" $SELECT 10 $((at + 60)) $CIRCLE 6
    run ride$at "$SA_CARD" "$T/ride$at.keys" $((at + 200))
    if [ "$(count ride$at 'panel: pause asked')" = 1 ] &&
        [ "$(count ride$at 'panel: open (pause)')" = 1 ] &&
        grep -q 'panel: closed after .*, aspect [0-9:]* (kept)' "$T/ride$at.log" &&
        grep -q 'panel: stage_paused 1' "$T/ride$at.log" &&
        [ "$(count ride$at 'panel: refused')" = 0 ]; then
        pass "gameplay at $at" "$(grep 'panel:' "$T/ride$at.log" | tr '\n' ';')"
    else
        fail "gameplay at $at" "$(grep 'panel:' "$T/ride$at.log" | tr '\n' ';')"
    fi
done

# unpaused: Start 3 vsyncs after Select ends the game's pause while the panel
# waits for it. the panel doesn't open, and the sound after it is as loud as
# a run with neither button's
at=$SA_RIDE_AT
keys "$SA_RIDE_KEYS" "$T/unpause.keys" "$at" $SELECT 3 $((at + 3)) $START 4
cp "$SA_RIDE_KEYS" "$T/ride.keys"
run unpause "$SA_CARD" "$T/unpause.keys" $((at + 400)) --audio "$T/unpause.wav"
run ride "$SA_CARD" "$T/ride.keys" $((at + 400)) --audio "$T/ride.wav"
set -- $(loudness unpause $((at + 60)) $((at + 390)))
quiet=${2%.*}
set -- $(loudness ride $((at + 60)) $((at + 390)))
plain=${2%.*}
if [ "$(count unpause 'panel: refused')" = 1 ] && [ "$(count unpause 'panel: open')" = 0 ] &&
    [ "$(count unpause 'panel: pause asked')" = 1 ] && [ "$quiet" -gt $((plain / 2)) ]; then
    pass unpaused "$(grep 'panel:' "$T/unpause.log" | tr '\n' ';') least RMS $quiet (without the buttons $plain)"
else
    fail unpaused "$(grep 'panel:' "$T/unpause.log" | tr '\n' ';') least RMS $quiet (without the buttons $plain)"
fi

# fade-in: Select where Start can't pause is refused, and the game's pause
# never comes
keys "$SA_RIDE_KEYS" "$T/fade.keys" "$SA_FADE_AT" $SELECT 10
run fade "$SA_CARD" "$T/fade.keys" $((SA_FADE_AT + 60))
if [ "$(count fade 'panel: refused')" -ge 1 ] && [ "$(count fade 'panel: pause asked')" = 0 ] &&
    [ "$(count fade 'panel: open')" = 0 ]; then
    pass fade-in "$(grep 'panel:' "$T/fade.log" | tr '\n' ';')"
else
    fail fade-in "$(grep 'panel:' "$T/fade.log" | tr '\n' ';')"
fi

# re-press: a Select that closes the panel and stays held 30 vsyncs opens it
# no more
keys "$SA_MENU_KEYS" "$T/again.keys" 1500 $SELECT 10 1550 $SELECT 30
run again "$SA_CARD" "$T/again.keys" 1700
kept=$(sed -n 's/.*closed after .*, aspect \([0-9:]*\) (kept).*/\1/p' "$T/again.log")
changed=$(echo "$closed" | sed -n 's/.*aspect \([0-9:]*\) (changed).*/\1/p')
if [ "$(count again 'panel: open')" = 1 ] && [ "$(count again 'panel: closed')" = 1 ] &&
    [ -n "$kept" ] && [ "$kept" != "$changed" ]; then
    pass re-press "$(grep 'panel:' "$T/again.log" | tr '\n' ';') (the menu run changed $kept to $changed)"
else
    fail re-press "$(grep 'panel:' "$T/again.log" | tr '\n' ';')"
fi

# audio: the panel open 1200 vsyncs (20 s) at character select. the music's
# loudness (RMS) in each half second it is open stays above 1000
keys "$SA_MENU_KEYS" "$T/audio.keys" 1500 $SELECT 10 2700 $CIRCLE 6
run audio "$SA_CARD" "$T/audio.keys" 2900 --audio "$T/audio.wav"
loud=$(loudness audio 1510 2690)
set -- $loud
if [ "$(count audio 'panel: open (menu)')" = 1 ] && [ "${1:-0}" -ge 38 ] &&
    [ "${2%.*}" -gt 1000 ]; then
    pass audio "$1 windows, RMS min $2 max $3"
else
    fail audio "$1 windows, RMS min ${2:-} max ${3:-}; $(grep 'panel:' "$T/audio.log" | tr '\n' ';')"
fi

# graphics: with the Graphics tab (the Vita's; here --panel_graphics 1),
# R at character select goes to Graphics, Right picks Trinitron after Off,
# and Circle keeps it
keys "$SA_MENU_KEYS" "$T/graphics.keys" 1500 $SELECT 10 1515 $TAB_R 5 1525 $RIGHT 5 1535 $CIRCLE 5
run graphics "$SA_CARD" "$T/graphics.keys" 1700 $GRAPHICS
if [ "$(count graphics 'panel: tab graphics')" = 1 ] &&
    grep -q 'panel: closed after .*, filter trinitron (changed' "$T/graphics.log"; then
    pass graphics "$(grep 'panel:' "$T/graphics.log" | tr '\n' ';')"
else
    fail graphics "$(grep 'panel:' "$T/graphics.log" | tr '\n' ';')"
fi

# tuning: Down to Trinitron's Scanlines and Right twice: 10 points each from
# its default, the other rows at theirs
keys "$SA_MENU_KEYS" "$T/tuning.keys" 1500 $SELECT 10 1515 $TAB_R 5 1525 $RIGHT 5 \
    1535 $DOWN 5 1545 $RIGHT 5 1555 $RIGHT 5 1565 $CIRCLE 5
run tuning "$SA_CARD" "$T/tuning.keys" 1700 $GRAPHICS
want='filter trinitron (changed: scanlines 70 mask 40 curve 20 brightness 50 lines 240)'
if grep -qF "$want" "$T/tuning.log"; then
    pass tuning "$(grep 'panel:' "$T/tuning.log" | tr '\n' ';')"
else
    fail tuning "$(grep 'panel:' "$T/tuning.log" | tr '\n' ';')"
fi

# tabs in pause: in Mystic Ruins' pause, R and L only switch the panel's
# tabs. the game, frozen meanwhile, never sees them: 10 vsyncs after the
# panel closes it is still on its pause screen, its cursor on Continue, and
# its pad has had no L or R pressed
at=$SA_RIDE_AT
keys "$SA_RIDE_KEYS" "$T/tabs.keys" "$at" $SELECT 10 $((at + 40)) $TAB_R 5 \
    $((at + 50)) $TAB_L 5 $((at + 60)) $CIRCLE 6
run tabs "$SA_CARD" "$T/tabs.keys" $((at + 200)) $GRAPHICS
if [ "$(count tabs 'panel: open (pause)')" = 1 ] &&
    [ "$(count tabs 'panel: tab graphics')" = 1 ] &&
    [ "$(count tabs 'panel: tab display')" = 1 ] &&
    grep -q 'panel: closed after .*, filter off (kept)' "$T/tabs.log" &&
    grep -q 'panel: 10 vsyncs after close: stage_paused 1, pause_choice 0, L/R pressed 0' "$T/tabs.log"; then
    pass "tabs in pause" "$(grep 'panel:' "$T/tabs.log" | tr '\n' ';')"
else
    fail "tabs in pause" "$(grep 'panel:' "$T/tabs.log" | tr '\n' ';')"
fi

# controls: on the tab after Graphics, Right and Cross in A's row give A
# Circle, whose B goes to Cross. the panel's own Cross and Circle stay
keys "$SA_MENU_KEYS" "$T/controls.keys" 1500 $SELECT 10 1515 $TAB_R 5 1525 $TAB_R 5 \
    1535 $RIGHT 5 1545 $CROSS 5 1555 $CIRCLE 5
run controls "$SA_CARD" "$T/controls.keys" 1700 $GRAPHICS
if [ "$(count controls 'panel: tab controls')" = 1 ] && [ "$(count controls 'panel: closed')" = 1 ] &&
    grep -q 'panel: controls changed: cross B circle A square X' "$T/controls.log"; then
    pass controls "$(grep 'panel:' "$T/controls.log" | tr '\n' ';')"
else
    fail controls "$(grep 'panel:' "$T/controls.log" | tr '\n' ';')"
fi

# no tabs: without the Graphics tab (the PC's own play) R does nothing
keys "$SA_MENU_KEYS" "$T/notabs.keys" 1500 $SELECT 10 1515 $TAB_R 5 1525 $CIRCLE 5
run notabs "$SA_CARD" "$T/notabs.keys" 1700
if [ "$(count notabs 'panel: tab')" = 0 ] &&
    grep -q 'panel: closed after .*, filter off (kept)' "$T/notabs.log"; then
    pass "no tabs" "$(grep 'panel:' "$T/notabs.log" | tr '\n' ';')"
else
    fail "no tabs" "$(grep 'panel:' "$T/notabs.log" | tr '\n' ';')"
fi

echo "panel_runs: $failures failed (logs in $T)"
exit "$failures"
