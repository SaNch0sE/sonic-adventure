/* the front touch panel, watched only while something asks for it */
#include <psp2/touch.h>
#include <string.h>

#include "pad.h"

int vita_touch(int on, int *x, int *y)
{
    static int watching;
    SceTouchData data;

    if (on != watching) {
        watching = on;
        sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT, on ? SCE_TOUCH_SAMPLING_STATE_START : SCE_TOUCH_SAMPLING_STATE_STOP);
    }
    memset(&data, 0, sizeof data);
    if (!on || sceTouchPeek(SCE_TOUCH_PORT_FRONT, &data, 1) < 0 || data.reportNum == 0) {
        return 0;
    }
    /* the panel tells twice the screen's pixels */
    *x = data.report[0].x / 2;
    *y = data.report[0].y / 2;
    return 1;
}
