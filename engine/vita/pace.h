/* the runner's vsyncs: when each comes, by the host's clock. the Dreamcast's vsync ticks on while the game works,
 * where here one comes only as frame.c's waits call for it */
#ifndef SA_VITA_PACE_H
#define SA_VITA_PACE_H

/* a vsync, in microseconds */
#define PACE_VSYNC 16683ULL

/* when the vsync after one called at at comes, where the one before was due at due, or 0 for none. a beat less than
 * two vsyncs behind is kept: a frame of two vsyncs whose work ran past the first still ends with the second, as on
 * the Dreamcast. one further behind, as after a disc read, starts afresh, so the frames after it don't race */
static inline unsigned long long pace_next(unsigned long long due, unsigned long long at)
{
    return due && at < due + 2 * PACE_VSYNC ? due + PACE_VSYNC : at + PACE_VSYNC;
}

/* whether a vsync called at at came late: after the next one was due too, so a frame lost a vsync */
static inline int pace_late(unsigned long long due, unsigned long long at)
{
    return due && at >= due + PACE_VSYNC;
}

/* the time since the last vsync, where the next is due at due, in syTmrGetCount's counts of 1.28 microseconds. work that
 * runs past the next goes on counting */
static inline unsigned pace_past(unsigned long long due, unsigned long long at)
{
    return due && at + PACE_VSYNC > due ? (unsigned)((at + PACE_VSYNC - due) * 25 / 32) : 0;
}
#endif
