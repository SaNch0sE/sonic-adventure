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
#include <string.h>
#include <vita2d.h>

#include "../native/card.h"
#include "../native/native.h"
#include "../sa1/hud_page.h"
#include "../sa1/settings_ini.h"
#include "../sa1/vmu.h"
#include "../sa1/words.h"
#include "../vmu/session.h"
#include "../vmu/vmu_core.h"
#include "notice.h"

#define ZOOM 13 /* 624 by 416 */
#define LEFT ((960 - VMU_W * ZOOM) / 2)
#define TOP 36
#define EDGE 14 /* the screen's frame */
#define HINTS 6
#define HINT_Y 484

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

static const struct {
    const char *button, *does;
} hints[HINTS] = {{TR("D-pad"), TR("Move")}, {TR("Cross"), "A"}, {TR("Circle"), "B"},
                  {TR("Start"), TR("Close")}, {TR("Select"), TR("Sleep")}, {TR("Triangle"), TR("Colors")}};

static unsigned buttons_of(unsigned held)
{
    static const struct {
        unsigned vita, vmu;
    } of[] = {{SCE_CTRL_UP, VMU_BTN_UP},     {SCE_CTRL_DOWN, VMU_BTN_DOWN}, {SCE_CTRL_LEFT, VMU_BTN_LEFT},
              {SCE_CTRL_RIGHT, VMU_BTN_RIGHT}, {SCE_CTRL_CROSS, VMU_BTN_A},   {SCE_CTRL_CIRCLE, VMU_BTN_B},
              {SCE_CTRL_START, VMU_BTN_MODE},  {SCE_CTRL_SELECT, VMU_BTN_SLEEP}};
    unsigned out = 0;

    for (unsigned i = 0; i < sizeof of / sizeof *of; i++) {
        out |= held & of[i].vita ? of[i].vmu : 0;
    }
    return out;
}

static void color_save(const char *path, int color)
{
    struct port_settings now;

    if (path) {
        settings_ini_load(path, &now);
        now.hud.color = (int16_t)color;
        fprintf(stderr, "vmu: colors %s, %s\n", vmu_color_key(color), settings_ini_save(path, &now) ? "saved" : "not saved");
    }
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
    static uint32_t page[HUD_PAGE_H][HUD_PAGE_W], pixels[VMU_W * VMU_H];
    struct port_settings loaded;
    enum session_found found;
    const char *words = refusal(card, &found);
    vita2d_texture *screen, *hint[HINTS];
    uint8_t picture[VMU_W * VMU_H / 8], last[sizeof picture];
    SceDateTime now;
    SceCtrlData pad;
    SceUID sound;
    uint64_t before, began, longest = 0;
    unsigned held = 0, frames = 0;
    int color, shown = -1, kept;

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
    color = loaded.hud.color;
    sceRtcGetCurrentClockLocalTime(&now);
    session_clock(now.year, now.month, now.day, now.hour, now.minute, now.second);
    vita2d_init();
    vita2d_set_vblank_wait(1);
    vita2d_set_clear_color(RGBA8(0x24, 0x28, 0x30, 0xff));
    screen = vita2d_create_empty_texture(VMU_W, VMU_H);
    vita2d_texture_set_filters(screen, SCE_GXM_TEXTURE_FILTER_POINT, SCE_GXM_TEXTURE_FILTER_POINT);
    for (int i = 0; i < HINTS; i++) {
        hint[i] = vita2d_create_empty_texture(HUD_PAGE_W, HUD_PAGE_H);
        hud_page_button(tr(hints[i].button), i == 1 || i == 2 ? hints[i].does : tr(hints[i].does), page);
        copy_rows(hint[i], page[0], HUD_PAGE_W, HUD_PAGE_H);
    }
    sound = sceKernelCreateThread("beep", beep, 0x10000100 - 0x20, 0x4000, 0, 0, NULL);
    if (sound >= 0) {
        sceKernelStartThread(sound, 0, NULL);
    }
    fprintf(stderr, "vmu: started, colors %s\n", vmu_color_key(color));
    began = before = sceKernelGetSystemTimeWide();
    for (;;) {
        const uint64_t at = sceKernelGetSystemTimeWide();
        uint64_t took;
        int going;

        memset(&pad, 0, sizeof pad);
        sceCtrlPeekBufferPositive(0, &pad, 1);
        if (pad.buttons & ~held & SCE_CTRL_TRIANGLE) {
            color = (color + 1) % VMU_COLORS;
            color_save(settings, color);
        }
        held = pad.buttons;
        going = session_run(buttons_of(held), (uint32_t)(at - before));
        before = at;
        wave = session_tone();
        session_picture(picture);
        took = sceKernelGetSystemTimeWide() - at;
        longest = took > longest ? took : longest;
        if (shown != color || memcmp(picture, last, sizeof last) != 0) {
            vita2d_wait_rendering_done();
            vmu_paint(picture, color, 100, pixels);
            copy_rows(screen, pixels, VMU_W, VMU_H);
            memcpy(last, picture, sizeof last);
            shown = color;
        }
        vita2d_start_drawing();
        vita2d_clear_screen();
        vita2d_draw_rectangle(LEFT - EDGE, TOP - EDGE, VMU_W * ZOOM + 2 * EDGE, VMU_H * ZOOM + 2 * EDGE,
                              RGBA8(0xe8, 0xea, 0xee, 0xff));
        vita2d_draw_texture_scale(screen, LEFT, TOP, ZOOM, ZOOM);
        for (int i = 0; i < HINTS; i++) {
            vita2d_draw_texture_part(hint[i], 36.0F + (float)i * 155.0F, HINT_Y, 0, 0, HUD_PAGE_W, 52);
        }
        vita2d_end_drawing();
        vita2d_swap_buffers();
        frames++;
        if (!going || (seconds && at - began > (uint64_t)seconds * 1000000)) {
            break;
        }
    }
    silent_now = 1;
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
