/* the port's skip, src/event/skip.c, with stand-ins for the game. while an
 * event holds control, a fresh press of Start lowers the curtain. a press in
 * the event's first second, and Start held on from it, do not: a tap that
 * meant a menu or the scene before skips nothing. engine-test runs this. it
 * returns 0, or prints the line of the first check that fails and returns 1 */
#include <stdio.h>

#include <ninja.h>
#include <sg_xpt.h>

#include "event/play.h"
#include "player/player.h"
#include "progress/demo.h"
#include "sound/sound.h"
#include "sound/stream.h"
#include "system/frame.h"
#include "system/pad.h"
#include "system/port.h"
#include "system/timer.h"

/* what skip_frame reads of the game: one pad, an event in control or not,
 * and frames two vsyncs long */
static PDS_PERIPHERAL pad;
PDS_PERIPHERAL *per_info[PAD_PORTS] = {&pad};
static Bool in_control;
Bool demo_playing;
Bool draw_off;
int frame_interval = 2;
Bool event_in_control(void)
{
    return in_control;
}

/* what it calls: the curtain, kept as asked and never yet shown whole */
static int curtain;
void port_curtain(int on)
{
    curtain = on;
}
int port_curtain_shown(void)
{
    return 0;
}
void frame_set_interval(int interval)
{
    frame_interval = interval;
}
void frame_pacing_init(int interval, int steps)
{
    (void)steps;
    frame_interval = interval;
}
void stream_stop_music(void)
{
}
void stream_stop_voice(void)
{
}
int sound_unmute(void)
{
    return 0;
}
struct task *player_get_task(Uint8 player)
{
    (void)player;
    return NULL;
}
void event_set_pos(struct task *task, Float x, Float y, Float z)
{
    (void)task, (void)x, (void)y, (void)z;
}

/* one frame with Start held or not. press is Start's bit only where it was
 * up the frame before */
static Bool held;
static void frame(Bool start)
{
    pad.press = start && !held ? PDD_DGT_ST : 0;
    pad.on = start ? PDD_DGT_ST : 0;
    held = start;
    skip_frame();
}

/* the event gives control back, and the skip, if any, ends */
static void control_back(void)
{
    in_control = FALSE;
    frame(FALSE);
}

#define CHECK(x)                                                               \
    do {                                                                       \
        if (!(x)) {                                                            \
            printf("skip_guard.c:%d: %s\n", __LINE__, #x);                     \
            return 1;                                                          \
        }                                                                      \
    } while (0)

int main(void)
{
    int i;

    /* a tap on the event's first frame skips nothing */
    frame(FALSE);
    in_control = TRUE;
    frame(TRUE);
    frame(FALSE);
    CHECK(!curtain);
    /* nor one half a second in */
    for (i = 0; i < 12; i++) {
        frame(FALSE);
    }
    frame(TRUE);
    frame(FALSE);
    CHECK(!curtain);
    /* a fresh press a second in lowers the curtain */
    for (i = 0; i < 16; i++) {
        frame(FALSE);
    }
    frame(TRUE);
    CHECK(curtain);
    frame(FALSE);
    control_back();
    CHECK(!curtain);

    /* Start held down from before the event, on past its first second,
     * skips nothing: it is no fresh press */
    frame(TRUE);
    in_control = TRUE;
    for (i = 0; i < 40; i++) {
        frame(TRUE);
    }
    CHECK(!curtain);
    /* released, then pressed again, it skips */
    frame(FALSE);
    frame(TRUE);
    CHECK(curtain);
    control_back();

    /* the next event's first second counts from its own start: a press
     * the frame after it takes control skips nothing */
    for (i = 0; i < 40; i++) {
        frame(FALSE);
    }
    in_control = TRUE;
    frame(FALSE);
    frame(TRUE);
    CHECK(!curtain);
    control_back();
    return 0;
}
