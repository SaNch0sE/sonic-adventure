/* the screen filter table: see filters.h */
#include "filters.h"

static const char *const keys[FILTERS] = {"off", "trinitron", "slot-mask", "shadow-mask", "sharp"};
static const char *const labels[FILTERS] = {"Off", "Trinitron", "Slot mask", "Shadow mask", "Sharp"};
static const char *const tune_keys[TUNES] = {"scanlines", "mask", "curve", "brightness", "lines"};
static const char *const tune_labels[TUNES] = {"Scanlines", "Mask", "Curve", "Brightness", "Line count"};
/* provisional, retuned once the shaders are judged on the Vita */
static const int tune_defaults[TUNES] = {50, 40, 20, 50, 240};

struct filter_choice port_filter;
void (*sa1_filter_changed)(const struct filter_choice *c);

const char *filter_key(int filter)
{
    return filter >= 0 && filter < FILTERS ? keys[filter] : keys[FILTER_OFF];
}

const char *filter_label(int filter)
{
    return filter >= 0 && filter < FILTERS ? labels[filter] : labels[FILTER_OFF];
}

const char *filter_tune_key(int row)
{
    return row >= 0 && row < TUNES ? tune_keys[row] : "";
}

const char *filter_tune_label(int row)
{
    return row >= 0 && row < TUNES ? tune_labels[row] : "";
}

int filter_has(int filter, int row)
{
    if (filter <= FILTER_OFF || filter >= FILTERS || row < 0 || row >= TUNES)
        return 0;
    return !(filter == FILTER_SHARP && row == TUNE_CURVE);
}

void filter_reset(struct filter_choice *c, int filter)
{
    if (filter < 0 || filter >= FILTERS)
        return;
    for (int r = 0; r < TUNES; r++)
        c->tune[filter][r] = tune_defaults[r];
}

void filter_defaults(struct filter_choice *c)
{
    c->filter = FILTER_OFF;
    for (int f = 0; f < FILTERS; f++)
        filter_reset(c, f);
}
