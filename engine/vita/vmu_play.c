/* see vmu_play.h. the game isn't in memory here, so its card has one user at a time */
#include "vmu_play.h"

#include <psp2/appmgr.h>
#include <psp2/audioout.h>
#include <psp2/ctrl.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/power.h>
#include <psp2/rtc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vita2d.h>

#include "../native/card.h"
#include "../native/native.h"
#include "../sa1/settings_ini.h"
#include "../sa1/vmu.h"
#include "../sa1/words.h"
#include "../vmu/page.h"
#include "../vmu/session.h"
#include "../vmu/skin_list.h"
#include "../vmu/vmu_core.h"
#include "notice.h"
#include "pad.h"

#define GRAIN 512
#define RATE 48000
#define LOUD 2600

/* the page's button gives its target as the app's parameter, where any other start gives psgm:play?titleid= */
#define TARGET "psla:vmu"
int vmu_asked(void)
{
    static char words[1025]; /* as long as the system's longest */
    const int result = sceAppMgrGetAppParam(words);

    fprintf(stderr, "start: %#x '%s'\n", (unsigned)result, words);
    return result >= 0 && !strcmp(words, TARGET);
}

/* the beep: a square wave, as the VMU's buzzer gives */
static volatile unsigned wave; /* microseconds, or 0 */
static volatile int silent_now;
static int beep(SceSize size, void *unused)
{
    static int16_t block[2][GRAIN];
    const int port = sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_BGM, GRAIN, RATE, SCE_AUDIO_OUT_MODE_MONO);
    unsigned at = 0, place = 0;

    (void)size, (void)unused;
    if (port < 0) {
        fprintf(stderr, "vmu: no sound: %#x\n", (unsigned)port);
        return 0;
    }
    while (!silent_now) {
        const unsigned length = wave * (RATE / 1000) / 1000; /* in samples */

        for (int i = 0; i < GRAIN; i++) {
            block[at][i] = length < 2 ? 0 : place < length / 2 ? LOUD : -LOUD;
            place = length < 2 || place + 1 >= length ? 0 : place + 1;
        }
        sceAudioOutOutput(port, block[at]);
        at ^= 1;
    }
    sceAudioOutReleasePort(port);
    return 0;
}

static void copy_rows(vita2d_texture *to, const uint32_t *from, int width, int height)
{
    uint8_t *rows = vita2d_texture_get_datap(to);

    for (int y = 0; y < height; y++) {
        memcpy(rows + (size_t)y * vita2d_texture_get_stride(to), from + (size_t)y * (size_t)width, (size_t)width * 4);
    }
}

/* the pad's own words for a button of the VMU, or of the port's own (page.h) */
struct key {
    unsigned vita, does;
};
static unsigned keys_of(const struct key *keys, int count, unsigned held)
{
    unsigned out = 0;

    for (int i = 0; i < count; i++) {
        out |= held & keys[i].vita ? keys[i].does : 0;
    }
    return out;
}

static const struct key sideways[] = {
    {SCE_CTRL_UP, VMU_BTN_UP},       {SCE_CTRL_DOWN, VMU_BTN_DOWN},    {SCE_CTRL_LEFT, VMU_BTN_LEFT},
    {SCE_CTRL_RIGHT, VMU_BTN_RIGHT}, {SCE_CTRL_CROSS, VMU_BTN_A},      {SCE_CTRL_CIRCLE, VMU_BTN_B},
    {SCE_CTRL_START, VMU_BTN_MODE},  {SCE_CTRL_SELECT, VMU_BTN_SLEEP}, {SCE_CTRL_TRIANGLE, PAGE_COLORS},
    {SCE_CTRL_SQUARE, PAGE_TURN},   {SCE_CTRL_LTRIGGER, PAGE_SKIN_BACK}, {SCE_CTRL_RTRIGGER, PAGE_SKIN}};
static const struct key upright[] = {{SCE_CTRL_CIRCLE, VMU_BTN_A},      {SCE_CTRL_TRIANGLE, VMU_BTN_B},
                                     {SCE_CTRL_START, VMU_BTN_MODE},    {SCE_CTRL_SELECT, VMU_BTN_SLEEP},
                                     {SCE_CTRL_CROSS, PAGE_COLORS},     {SCE_CTRL_SQUARE, PAGE_TURN},
                                     {SCE_CTRL_LTRIGGER, PAGE_SKIN_BACK}, {SCE_CTRL_RTRIGGER, PAGE_SKIN}};
#define COUNT(a) (int)(sizeof(a) / sizeof *(a))

/* the page that is shown, and a copy of its skin: where its screen and its buttons are */
static struct page_kind kind;
static struct skin shown_skin;
/* and the one a thread draws meanwhile, from the file as skin_list.c holds it. nothing else may ask that until it is done */
static struct {
    struct page_kind kind;
    vita2d_texture *sheet;
    SceUID thread, go, done;
    int busy, leave;
} next;

static char *skin_name(struct hud_choice *hud)
{
    return hud->upright ? hud->skin : hud->side_skin;
}

/* the line that fills while a page is drawn, in the loading screen's colors */
#define LOAD_HIGH 6
#define LOAD_EMPTY 0xff5a2e14U
#define LOAD_BLUE 0xffe08a1aU

/* what the fingers on the screen press */
static unsigned touched(void)
{
    int at[6][2];
    unsigned out = 0;

    for (int i = vita_fingers(at, COUNT(at)); i-- > 0;) {
        if (kind.upright) {
            page_turn_touch(&at[i][0], &at[i][1]);
        }
        out |= page_touched(kind, at[i][0], at[i][1]);
    }
    return out;
}

/* the right stick, one way at a time */
#define STICK 60
static unsigned stick(const SceCtrlData *pad)
{
    int x = pad->rx - 128, y = pad->ry - 128;

    page_turn_stick(&x, &y);
    if (x * x + y * y < STICK * STICK) {
        return 0;
    }
    return x * x > y * y ? (x < 0 ? VMU_BTN_LEFT : VMU_BTN_RIGHT) : (y < 0 ? VMU_BTN_UP : VMU_BTN_DOWN);
}

static void keep_choice(const char *path, const struct hud_choice *hud)
{
    struct port_settings now;

    if (path) {
        settings_ini_load(path, &now);
        now.hud.color = hud->color;
        now.hud.upright = hud->upright;
        memcpy(now.hud.skin, hud->skin, sizeof now.hud.skin);
        memcpy(now.hud.side_skin, hud->side_skin, sizeof now.hud.side_skin);
        fprintf(stderr, "vmu: colors %s, %s, skin %s: %s\n", vmu_color_key(hud->color), hud->upright ? "upright" : "sideways",
                hud->upright ? hud->skin : hud->side_skin, settings_ini_save(path, &now) ? "saved" : "not saved");
    }
}

/* the page, laid on its side for an upright Vita, whose screen lies */
static void page_make(vita2d_texture *to, struct page_kind of)
{
    uint32_t *page = malloc(PAGE_LONG * PAGE_SHORT * sizeof *page);
    const uint32_t pitch = vita2d_texture_get_stride(to) / 4;
    uint32_t *out = vita2d_texture_get_datap(to);
    const uint64_t before = sceKernelGetSystemTimeWide();

    if (!page) {
        return;
    }
    page_draw(of, page);
    if (!of.upright) {
        copy_rows(to, page, PAGE_LONG, PAGE_SHORT);
    }
    /* in strips, as each step down the page is another place in memory */
    for (int top = 0; of.upright && top < PAGE_LONG; top += 16) {
        for (int x = 0; x < PAGE_SHORT; x++) {
            uint32_t *line = out + (size_t)(PAGE_SHORT - 1 - x) * pitch + top;

            for (int y = 0; y < 16; y++) {
                line[y] = page[(top + y) * PAGE_SHORT + x];
            }
        }
    }
    free(page);
    fprintf(stderr, "vmu: the page made in %u ms\n", (unsigned)((sceKernelGetSystemTimeWide() - before) / 1000));
}

static int page_thread(SceSize size, void *unused)
{
    (void)size, (void)unused;
    for (;;) {
        sceKernelWaitSema(next.go, 1, NULL);
        if (next.leave) {
            return 0;
        }
        page_make(next.sheet, next.kind);
        sceKernelSignalSema(next.done, 1);
    }
}

/* have the chosen page drawn */
static void page_begin(struct hud_choice *hud)
{
    next.kind.upright = hud->upright;
    next.kind.skin = skins_get(skin_name(hud), hud->upright, &next.kind.trouble);
    next.busy = 1;
    page_percent = 0;
    if (next.thread >= 0) {
        sceKernelSignalSema(next.go, 1);
    } else {
        page_make(next.sheet, next.kind);
    }
}

/* the drawn page is shown from now on, once it is there. wait: until it is */
static int page_take(vita2d_texture **sheet, int wait)
{
    vita2d_texture *old = *sheet;

    if (!next.busy || (next.thread >= 0 && (wait ? sceKernelWaitSema(next.done, 1, NULL) : sceKernelPollSema(next.done, 1)) < 0)) {
        return 0;
    }
    next.busy = 0;
    *sheet = next.sheet;
    kind = next.kind;
    if (kind.skin) {
        shown_skin = *kind.skin;
        kind.skin = &shown_skin;
    }
    vita2d_wait_rendering_done(); /* the old one is drawn on next */
    next.sheet = old;
    return 1;
}

static const char *refusal(const char *card, enum session_found *found)
{
    const uint8_t *image;

    native_card_open(card);
    if (native_card_check() == NATIVE_CARD_RESTORED) { /* the game says it too, but it would find a whole card now */
        return tr("Your save was damaged or missing, so the game put back its backup copy.\n\nOnly what was saved last may "
                  "be lost.\n\nStart the game again to play.");
    }
    if (native_card_check() != NATIVE_CARD_FINE || !(image = native_card_image())) {
        return tr("The VMU can't read your save.\n\nStart the game first.");
    }
    *found = session_open(image, native_card_keep);
    switch (*found) {
    case SESSION_READY:
        return NULL;
    case SESSION_NO_MEMORY:
        return tr("The game couldn't get its memory.\n\nRestart the Vita and turn off plugins you don't need.");
    default:
        return tr("There is no Chao on the VMU yet.\n\nIn a Chao Garden, carry a Chao to the machine that sends it to "
                  "the VMU. Then open the VMU again.");
    }
}

int vmu_play(const char *card, const char *settings, int seconds)
{
    static uint32_t pixels[VMU_W * VMU_H], turned[VMU_W * VMU_H];
    struct port_settings loaded;
    enum session_found found;
    const char *words = refusal(card, &found);
    vita2d_texture *screen, *standing, *sheet;
    uint8_t picture[VMU_W * VMU_H / 8], last[sizeof picture];
    SceDateTime now;
    SceCtrlData pad;
    SceUID sound;
    uint64_t before, began, longest = 0;
    struct hud_choice hud;
    unsigned held = 0, frames = 0;
    int finger[2], lifted = 0, shown = -1, wanted = 0, kept;

    if (words) {
        fprintf(stderr, "vmu: not started: %s\n", words);
        if (!seconds) {
            notice_show(words);
        }
        return 0;
    }
    memset(&loaded, 0, sizeof loaded);
    hud_defaults(&loaded.hud);
    if (settings) {
        settings_ini_load(settings, &loaded);
    }
    hud = loaded.hud;
    skins_open("app0:skins", "ux0:data/sonicadventure/skins");
    sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG);
    vita_touch(1, &(int){0}, &(int){0});
    sceRtcGetCurrentClockLocalTime(&now);
    session_clock(now.year, now.month, now.day, now.hour, now.minute, now.second);
    vita2d_init();
    vita2d_set_vblank_wait(1);
    vita2d_set_clear_color(RGBA8(0, 0, 0, 0xff));
    screen = vita2d_create_empty_texture(VMU_W, VMU_H);
    vita2d_texture_set_filters(screen, SCE_GXM_TEXTURE_FILTER_POINT, SCE_GXM_TEXTURE_FILTER_POINT);
    standing = vita2d_create_empty_texture(VMU_H, VMU_W); /* the same picture, for an upright Vita */
    vita2d_texture_set_filters(standing, SCE_GXM_TEXTURE_FILTER_POINT, SCE_GXM_TEXTURE_FILTER_POINT);
    sheet = vita2d_create_empty_texture(PAGE_LONG, PAGE_SHORT);
    next.sheet = vita2d_create_empty_texture(PAGE_LONG, PAGE_SHORT);
    next.go = sceKernelCreateSema("page go", 0, 0, 1, NULL);
    next.done = sceKernelCreateSema("page done", 0, 0, 1, NULL);
    next.leave = 0;
    next.thread = sceKernelCreateThread("page", page_thread, 0x10000100 + 0x10, 0x10000, 0, SCE_KERNEL_CPU_MASK_USER_1, NULL);
    if (next.thread >= 0) {
        sceKernelStartThread(next.thread, 0, NULL);
    }
    page_begin(&hud);
    page_take(&sheet, 1); /* the first is there from the start */
    sound = sceKernelCreateThread("beep", beep, 0x10000100 - 0x20, 0x4000, 0, 0, NULL);
    if (sound >= 0) {
        sceKernelStartThread(sound, 0, NULL);
    }
    fprintf(stderr, "vmu: started, colors %s, %s\n", vmu_color_key(hud.color), hud.upright ? "upright" : "sideways");
    began = before = sceKernelGetSystemTimeWide();
    for (;;) {
        const uint64_t at = sceKernelGetSystemTimeWide();
        uint64_t took;
        unsigned now_held, fresh;
        int going;

        memset(&pad, 0, sizeof pad);
        sceCtrlPeekBufferPositive(0, &pad, 1);
        now_held = kind.upright ? keys_of(upright, COUNT(upright), pad.buttons) | stick(&pad)
                               : keys_of(sideways, COUNT(sideways), pad.buttons);
        lifted = lifted || !vita_fingers(&finger, 1);
        now_held |= lifted ? touched() : 0;
        fresh = now_held & ~held;
        held = now_held;
        if (fresh & (PAGE_COLORS | PAGE_TURN | PAGE_SKIN | PAGE_SKIN_BACK)) {
            hud.color = (int16_t)(fresh & PAGE_COLORS ? (hud.color + 1) % VMU_COLORS : hud.color);
            hud.upright ^= (fresh & PAGE_TURN) != 0;
            if (fresh & (PAGE_SKIN | PAGE_SKIN_BACK)) {
                if (next.busy) { /* its file is still drawn from: it is on its way, and this press asks for the one after */
                    page_take(&sheet, 1);
                }
                skins_step(skin_name(&hud), hud.upright, fresh & PAGE_SKIN ? 1 : -1, skin_name(&hud));
            }
            wanted = wanted || fresh & (PAGE_TURN | PAGE_SKIN | PAGE_SKIN_BACK);
            lifted = 0; /* what lies under the finger is another thing now */
            keep_choice(settings, &hud);
        }
        going = session_run(held & 0xff, (uint32_t)(at - before));
        before = at;
        wave = session_tone();
        session_picture(picture);
        took = sceKernelGetSystemTimeWide() - at;
        longest = took > longest ? took : longest;
        if (page_take(&sheet, 0)) {
            lifted = 0;
        }
        /* a skin's file is looked at once a second, so that a change to it shows at once */
        if (!next.busy && (wanted || (frames % 60 == 59 && skins_changed()))) {
            page_begin(&hud);
            wanted = 0;
        }
        if (shown != hud.color || memcmp(picture, last, sizeof last) != 0) {
            vita2d_wait_rendering_done();
            vmu_paint(picture, hud.color, 100, pixels);
            copy_rows(screen, pixels, VMU_W, VMU_H);
            for (int x = 0; x < VMU_W; x++) {
                for (int y = 0; y < VMU_H; y++) {
                    turned[(VMU_W - 1 - x) * VMU_H + y] = pixels[y * VMU_W + x];
                }
            }
            copy_rows(standing, turned, VMU_H, VMU_W);
            memcpy(last, picture, sizeof last);
            shown = hud.color;
        }
        vita2d_start_drawing();
        vita2d_clear_screen();
        vita2d_draw_texture(sheet, 0, 0);
        {
            const struct page_screen lies = page_screen(kind);
            struct page_spot spot;

            if (kind.upright) {
                vita2d_draw_texture_scale(standing, (float)lies.y, (float)(PAGE_SHORT - lies.x - VMU_W * lies.zoom),
                                          (float)lies.zoom, (float)lies.zoom);
            } else {
                vita2d_draw_texture_scale(screen, (float)lies.x, (float)lies.y, (float)lies.zoom, (float)lies.zoom);
            }
            for (int i = 0; page_spot(kind, i, &spot); i++) {
                if (held & spot.button) {
                    vita2d_draw_fill_circle((float)(kind.upright ? spot.y : spot.x),
                                            (float)(kind.upright ? PAGE_SHORT - 1 - spot.x : spot.y), (float)spot.r,
                                            RGBA8(0x1a, 0x8a, 0xe0, 0x90));
                }
            }
        }
        if (next.busy || wanted) { /* a press was heard: the next page is on its way, along the top as the Vita is held */
            const int long_side = kind.upright ? PAGE_SHORT : PAGE_LONG, done = long_side * (4 + page_percent * 96 / 100) / 100;

            if (kind.upright) {
                vita2d_draw_rectangle(0, 0, LOAD_HIGH, PAGE_SHORT, LOAD_EMPTY);
                vita2d_draw_rectangle(0, (float)(PAGE_SHORT - done), LOAD_HIGH, (float)done, LOAD_BLUE);
            } else {
                vita2d_draw_rectangle(0, 0, PAGE_LONG, LOAD_HIGH, LOAD_EMPTY);
                vita2d_draw_rectangle(0, 0, (float)done, LOAD_HIGH, LOAD_BLUE);
            }
        }
        vita2d_end_drawing();
        vita2d_swap_buffers();
        frames++;
        if (!going || (seconds && at - began > (uint64_t)seconds * 1000000)) {
            break;
        }
    }
    silent_now = 1;
    vita_touch(0, NULL, NULL);
    if (next.busy) {
        page_take(&sheet, 1);
    }
    if (next.thread >= 0) {
        next.leave = 1;
        sceKernelSignalSema(next.go, 1);
        sceKernelWaitThreadEnd(next.thread, NULL, NULL);
        sceKernelDeleteThread(next.thread);
    }
    if (sound >= 0) {
        sceKernelWaitThreadEnd(sound, NULL, NULL);
    }
    vita2d_wait_rendering_done();
    /* the picture's memory stays for the question, which draws under the system's dialog */
    while (!(kept = session_save()) && !seconds &&
           notice_ask(tr("The VMU couldn't save your Chao.\n\nCheck the free space on your memory card.\n\nTry again?"))) {
    }
    session_close();
    fprintf(stderr, "vmu: ended after %u pictures, a step %u us at most, card %s\n", frames, (unsigned)longest,
            kept ? "kept" : "NOT kept");
    vita2d_fini();
    return kept ? 0 : 2;
}
