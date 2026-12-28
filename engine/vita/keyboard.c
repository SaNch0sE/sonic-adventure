/* see keyboard.h. the system takes and gives UTF-16, and the panel has UTF-8 */
#include "keyboard.h"

#include <psp2/common_dialog.h>
#include <psp2/system_param.h>
#include <psp2/ime_dialog.h>
#include <stdio.h>
#include <string.h>
#include <vita2d.h>

#include "native.h"

static int open;
static SceWChar16 title_text[64], first[NATIVE_BACKUP_LETTERS + 1], typed[NATIVE_BACKUP_LETTERS + 1];

/* up to room - 1 letters of text. a letter past UTF-16's first 65536 becomes a question mark */
static void widen(const char *text, SceWChar16 *wide, int room)
{
    const unsigned char *c = (const unsigned char *)text;
    int n = 0;

    while (*c && n < room - 1) {
        unsigned letter = *c++;
        int more = letter >= 0xf0 ? 3 : letter >= 0xe0 ? 2 : letter >= 0xc0 ? 1 : 0;

        letter &= more == 3 ? 0x07U : more == 2 ? 0x0fU : more == 1 ? 0x1fU : 0x7fU;
        while (more-- && (*c & 0xc0) == 0x80) {
            letter = letter << 6 | (*c++ & 0x3fU);
        }
        wide[n++] = (SceWChar16)(letter > 0xffff ? '?' : letter);
    }
    wide[n] = 0;
}

static void narrow(const SceWChar16 *wide, char *text, size_t size)
{
    size_t n = 0;

    for (; *wide && n + 4 < size; wide++) {
        const unsigned letter = *wide;

        if (letter < 0x80) {
            text[n++] = (char)letter;
        } else if (letter < 0x800) {
            text[n++] = (char)(0xc0 | letter >> 6);
            text[n++] = (char)(0x80 | (letter & 0x3f));
        } else {
            text[n++] = (char)(0xe0 | letter >> 12);
            text[n++] = (char)(0x80 | (letter >> 6 & 0x3f));
            text[n++] = (char)(0x80 | (letter & 0x3f));
        }
    }
    text[n] = 0;
}

int keyboard_ask(const char *title, const char *now)
{
    SceCommonDialogConfigParam config;
    SceImeDialogParam param;
    int result;

    if (open) {
        return 0;
    }
    /* once a run is enough, and a second time says so */
    sceCommonDialogConfigParamInit(&config);
    config.language = SCE_SYSTEM_PARAM_LANG_FRENCH;
    sceCommonDialogSetConfigParam(&config);
    widen(title, title_text, (int)(sizeof title_text / sizeof *title_text));
    widen(now, first, NATIVE_BACKUP_LETTERS + 1);
    memset(typed, 0, sizeof typed);
    sceImeDialogParamInit(&param);
    param.supportedLanguages = SCE_IME_LANGUAGE_FRENCH;
    param.languagesForced = SCE_TRUE;
    param.type = SCE_IME_TYPE_DEFAULT;
    param.title = title_text;
    param.maxTextLength = NATIVE_BACKUP_LETTERS;
    param.initialText = first;
    param.inputTextBuffer = typed;
    result = sceImeDialogInit(&param);
    if (result < 0) {
        fprintf(stderr, "keyboard: %#x\n", (unsigned)result);
        return 0;
    }
    open = 1;
    return 1;
}

int keyboard_poll(char *name, size_t size)
{
    SceImeDialogResult result;

    if (!open) {
        return -1;
    }
    if (sceImeDialogGetStatus() == SCE_COMMON_DIALOG_STATUS_RUNNING) {
        return 0;
    }
    memset(&result, 0, sizeof result);
    sceImeDialogGetResult(&result);
    sceImeDialogTerm();
    open = 0;
    if (result.button != SCE_IME_DIALOG_BUTTON_ENTER) {
        return -1;
    }
    narrow(typed, name, size);
    return 1;
}

void keyboard_draw(void)
{
    if (open) {
        vita2d_common_dialog_update();
    }
}
