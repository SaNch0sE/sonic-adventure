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
    {SCE_CTRL_SQUARE, PAGE_TURN},   {SCE_CTRL_RTRIGGER, PAGE_SKIN}};
static const struct key upright[] = {{SCE_CTRL_CIRCLE, VMU_BTN_A},      {SCE_CTRL_TRIANGLE, VMU_BTN_B},
                                     {SCE_CTRL_START, VMU_BTN_MODE},    {SCE_CTRL_SELECT, VMU_BTN_SLEEP},
                                     {SCE_CTRL_CROSS, PAGE_COLORS},     {SCE_CTRL_SQUARE, PAGE_TURN},
                                     {SCE_CTRL_RTRIGGER, PAGE_SKIN}};
#define COUNT(a) (int)(sizeof(a) / sizeof *(a))

/* the page as it is chosen, its skin read from its file. the name is the choice's own for this way */
static struct page_kind kind;
static char *skin_name(struct hud_choice *hud)
{
    return hud->upright ? hud->skin : hud->side_skin;
}

static void kind_read(struct hud_choice *hud)
{
    kind.upright = hud->upright;
    kind.skin = skins_get(skin_name(hud), hud->upright, &kind.trouble);
}

/* what the fingers on the screen press */
static unsigned touched(const struct hud_choice *hud)
{
    int at[6][2];
    unsigned out = 0;

    for (int i = vita_fingers(at, COUNT(at)); i-- > 0;) {
        if (hud->upright) {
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

/* the page, drawn once for a way and a skin, and laid on its side for an upright Vita, whose screen lies */
static void page_make(vita2d_texture *to)
{
    uint32_t *page = malloc(PAGE_LONG * PAGE_SHORT * sizeof *page);
    const uint32_t pitch = vita2d_texture_get_stride(to) / 4;
    uint32_t *out = vita2d_texture_get_datap(to);
    const uint64_t before = sceKernelGetSystemTimeWide();

    if (!page) {
        return;
    }
    page_draw(kind, page);
    if (!kind.upright) {
        copy_rows(to, page, PAGE_LONG, PAGE_SHORT);
    }
    for (int x = 0; kind.upright && x < PAGE_SHORT; x++) {
        uint32_t *line = out + (size_t)(PAGE_SHORT - 1 - x) * pitch;

        for (int y = 0; y < PAGE_LONG; y++) {
            line[y] = page[y * PAGE_SHORT + x];
        }
    }
    free(page);
    fprintf(stderr, "vmu: the page made in %u ms\n", (unsigned)((sceKernelGetSystemTimeWide() - before) / 1000));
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
    int finger[2], lifted = 0, shown = -1, made = 0, kept;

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
    kind_read(&hud); /* before a finger asks what is where */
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
        now_held = hud.upright ? keys_of(upright, COUNT(upright), pad.buttons) | stick(&pad)
                               : keys_of(sideways, COUNT(sideways), pad.buttons);
        lifted = lifted || !vita_fingers(&finger, 1);
        now_held |= lifted ? touched(&hud) : 0;
        fresh = now_held & ~held;
        held = now_held;
        if (fresh & (PAGE_COLORS | PAGE_TURN | PAGE_SKIN)) {
            hud.color = (int16_t)(fresh & PAGE_COLORS ? (hud.color + 1) % VMU_COLORS : hud.color);
            hud.upright ^= (fresh & PAGE_TURN) != 0;
            if (fresh & PAGE_SKIN) {
                skins_next(skin_name(&hud), hud.upright, skin_name(&hud));
            }
            made = made && !(fresh & (PAGE_TURN | PAGE_SKIN));
            lifted = 0; /* what lies under the finger is another thing now */
            keep_choice(settings, &hud);
        }
        going = session_run(held & 0xff, (uint32_t)(at - before));
        before = at;
        wave = session_tone();
        session_picture(picture);
        took = sceKernelGetSystemTimeWide() - at;
        longest = took > longest ? took : longest;
        /* a skin's file is looked at once a second, so that a change to it shows at once */
        if (!made || (frames % 60 == 59 && skins_changed())) {
            kind_read(&hud);
            vita2d_wait_rendering_done();
            page_make(sheet);
            made = 1;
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

            if (hud.upright) {
                vita2d_draw_texture_scale(standing, (float)lies.y, (float)(PAGE_SHORT - lies.x - VMU_W * lies.zoom),
                                          (float)lies.zoom, (float)lies.zoom);
            } else {
                vita2d_draw_texture_scale(screen, (float)lies.x, (float)lies.y, (float)lies.zoom, (float)lies.zoom);
            }
            for (int i = 0; page_spot(kind, i, &spot); i++) {
                if (held & spot.button) {
                    vita2d_draw_fill_circle((float)(hud.upright ? spot.y : spot.x),
                                            (float)(hud.upright ? PAGE_SHORT - 1 - spot.x : spot.y), (float)spot.r,
                                            RGBA8(0x1a, 0x8a, 0xe0, 0x90));
                }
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
