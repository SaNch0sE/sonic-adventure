/* the game's side of the port's features: its toggles and their chord, the
 * skip's curtain and port_view_x. port_view_x reads port_view_aspect, which
 * pace.c's frame_end sets. a machine draws the features, as
 * engine/dc/overlay.c and wide.c do for the Dreamcast. make dc links this
 * into 1ST_READ.BIN after the image's last code and data.
 * config/1st_read/kernel.txt's first cold row places it there */
#ifdef NONMATCHING
#include <ninja.h>
#include <sg_xpt.h>
#include <shinobi.h>

#include "system/chord.h"
#include "system/pad.h"
#include "system/timer.h"

#define CHORD (PDD_DGT_TL | PDD_DGT_TR)

/* the chord sets the toggles on the Dreamcast alone. the Vita and PC builds
 * give the game L, R and the d-pad as the player holds them, as the original
 * does: 16:9 comes from their settings, and neither shows the readout or
 * asks 60 fps. engine/tests/save.c defines PORT_CHORD to run the
 * Dreamcast's chord on a host */
#if defined(DREAMCAST) && !defined(PORT_CHORD)
#define PORT_CHORD
#endif

int port_toggles[TOGGLES] = {FALSE, FALSE, FALSE};
#ifdef PORT_CHORD
int port_chosen[TOGGLES] = {FALSE, FALSE, FALSE};
#else
/* a card may hold a save with 60 fps on, from a build whose chord set it.
 * the Vita and PC builds start with it set as the player's, and off, so no
 * save's load turns it on and each store keeps it off. the PC's fps 60
 * setting still turns it on */
int port_chosen[TOGGLES] = {FALSE, FALSE, TRUE};
#endif

/* whether the curtain falls, and the drawn frames it has faded in */
static int curtain_on;
static int curtain_level;
/* whether a frame has rendered the curtain faded all the way in, and
 * whether an overlay has drawn it so over a picture since
 * port_curtain_advance last ran */
static int curtain_shown;
static int curtain_drawn;
#ifdef PORT_CHORD
/* the chord's latch, and the pad's buttons as port_chord last read them */
static int chord_latched;
static Uint32 chord_old;
#endif

Float port_view_x(Float x)
{
    /* cx + (x - cx) can round away from x */
    if (port_view_aspect == 1.0F) {
        return x;
    }
    return _nj_screen_.cx + ((x - _nj_screen_.cx) * port_view_aspect);
}

void port_curtain(int on)
{
    curtain_on = on;
    /* the overlay draws nothing under draw_off, so the curtain can't fall
     * there frame by frame */
    if (on && draw_off == TRUE) {
        curtain_level = CURTAIN_FADE;
    }
}

int port_curtain_shown(void)
{
    return curtain_shown;
}

int port_curtain_level(void)
{
    if (curtain_level == CURTAIN_FADE) {
        curtain_drawn = TRUE;
    }
    return curtain_level;
}

void port_curtain_advance(void)
{
    if (draw_off == TRUE) {
        return;
    }
    /* the Dreamcast's overlay draws over this frame's picture after this,
     * and the PC's over the next frame's, unless draw_off drops that
     * picture. so the curtain counts as shown only once a picture has
     * drawn it whole */
    curtain_shown = curtain_drawn;
    curtain_drawn = FALSE;
    if (curtain_on && curtain_level < CURTAIN_FADE) {
        curtain_level++;
    } else if (!curtain_on && curtain_level > 0) {
        curtain_level--;
    }
}

void port_chord(PDS_PERIPHERAL *pad)
{
#ifdef PORT_CHORD
    static const Uint32 buttons[TOGGLES] = {PDD_DGT_KU, PDD_DGT_KR, PDD_DGT_KD};
    Uint32 fresh;
    int i;

    fresh = pad->on & ~chord_old;
    chord_old = pad->on;
    if ((pad->on & CHORD) == CHORD && (fresh & PAD_DIRECTIONS)) {
        chord_latched = TRUE;
        for (i = 0; i < TOGGLES; i++) {
            if (!(fresh & buttons[i])) {
                continue;
            }
            /* the port's timing readout steps through its machine's pages
             * rather than flip. its toggle is on while a page shows */
            port_toggles[i] =
                i == TOGGLE_READOUT ? overlay_page() : !port_toggles[i];
            port_chosen[i] = TRUE;
            overlay_note(i);
        }
    } else if (!(pad->on & (CHORD | PAD_DIRECTIONS))) {
        chord_latched = FALSE;
    }
    if (chord_latched) {
        pad->on &= ~(CHORD | PAD_DIRECTIONS);
        pad->press &= ~(CHORD | PAD_DIRECTIONS);
        pad->l = pad->r = 0;
    }
#else
    (void)pad;
#endif
}
#endif
