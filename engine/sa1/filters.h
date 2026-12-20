/* the screen filters: their names, which tuning rows each has and the
 * defaults. shared by settings.ini, the Select panel and the Vita drawing */
#ifndef FILTERS_H
#define FILTERS_H

enum screen_filter { FILTER_OFF, FILTER_TRINITRON, FILTER_SLOT_MASK, FILTER_SHADOW_MASK, FILTER_SHARP, FILTERS };

enum filter_row { TUNE_SCANLINES, TUNE_MASK, TUNE_CURVE, TUNE_BRIGHTNESS, TUNE_LINES, TUNES };

struct filter_choice {
    int filter;
    int tune[FILTERS][TUNES]; /* percent, or 240/480 for TUNE_LINES */
};

const char *filter_key(int filter);      /* "slot-mask" */
const char *filter_label(int filter);    /* "Slot mask" */
const char *filter_tune_key(int row);    /* "scanlines", ..., "lines" */
const char *filter_tune_label(int row);  /* "Scanlines", "Mask", "Curve", "Brightness", "Line count" */
int filter_has(int filter, int row);     /* 0 for every row of FILTER_OFF, and TUNE_CURVE of FILTER_SHARP */
void filter_defaults(struct filter_choice *c);          /* filter Off, every tune at its default */
void filter_reset(struct filter_choice *c, int filter); /* that filter's tune back to default */

extern struct filter_choice port_filter; /* what the game draws with now */

/* the Vita sets it: the panel calls it when the filter or its tuning changed (NULL on PC and Dreamcast) */
extern void (*sa1_filter_changed)(const struct filter_choice *c);

#endif
