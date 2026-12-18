/* engine/native/pads.c reads the pad where the console's peripheral library does: at pdExecPeripheralServer, which
 * frame.c's waits call. a check early in a step, before the step's pad_scan, so sees the press of the wait before it.
 * the scan reads no pad of its own. pads_server, no arguments */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "native.h"

void pdExecPeripheralServer(void);
void __wrap_pad_scan(void);

/* the first pad's record: on, off, press and release as pads.c fills them */
static struct {
    uint32_t id, support, on, off, press, release;
    uint16_t r, l;
    int16_t x1, y1, x2, y2;
} pad;
static uint32_t held, reads, scans;
unsigned long native_vsyncs;

static void read_held(void *record)
{
    reads++;
    memcpy(&pad, record, sizeof pad);
    pad.press = held & ~pad.on;
    pad.release = pad.on & ~held;
    pad.on = held;
    pad.off = ~held;
    memcpy(record, &pad, sizeof pad);
}
void __real_pad_scan(void) { scans++; }
void sa1_chord(void *record) { (void)record; }
int native_hook_pads(void) { return 0; }
void native_hook_pad_scan(void *record) { (void)record; }
void native_hook_pad_scanned(void) {}

static int failed;
static void check(int ok, const char *what)
{
    if (!ok) {
        printf("pads_server: %s\n", what);
        failed = 1;
    }
}

int main(void)
{
    static uint32_t record[16];

    native_pad_record(record);
    native_pad_read = read_held;
    /* Start goes down during the wait: the server reads it */
    held = 8;
    pdExecPeripheralServer();
    check(reads == 1, "the server reads the pad");
    check((record[4] & 8) != 0, "the press is in the record before the next scan");
    /* the step's scan reads no pad of its own, so the press lasts until the next wait */
    __wrap_pad_scan();
    check(scans == 1, "the scan runs the game's");
    check(reads == 1, "the scan reads no pad");
    check((record[4] & 8) != 0, "the press outlasts the scan");
    /* the next wait's read sees Start still held: no new press */
    pdExecPeripheralServer();
    check(reads == 2 && (record[4] & 8) == 0 && (record[2] & 8) != 0, "a held Start is no new press");
    if (!failed) {
        printf("pads_server: ok\n");
    }
    return failed;
}
