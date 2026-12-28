/* see language.h */
#include "language.h"

#include <psp2/apputil.h>
#include <psp2/ime_dialog.h>
#include <psp2/system_param.h>
#include <stdio.h>
#include <string.h>

#include "../sa1/words.h"

int system_setting(int id, int otherwise)
{
    static int open;
    int value;

    if (!open) {
        SceAppUtilInitParam init;
        SceAppUtilBootParam boot;
        int result;

        memset(&init, 0, sizeof init);
        memset(&boot, 0, sizeof boot);
        result = sceAppUtilInit(&init, &boot);
        if (result < 0) {
            fprintf(stderr, "language: no system settings: %#x\n", (unsigned)result);
        }
        open = 1;
    }
    return sceAppUtilSystemParamGetInt(id, &value) >= 0 ? value : otherwise;
}

static int vita_language(void)
{
    return system_setting(SCE_SYSTEM_PARAM_ID_LANG, SCE_SYSTEM_PARAM_LANG_ENGLISH_US);
}

void language_start(void)
{
    words_use(vita_language());
}

/* those whose letters the panel's font is known to have */
unsigned long long language_keyboards(void)
{
    static const unsigned long long own[] = {
        [SCE_SYSTEM_PARAM_LANG_FRENCH] = SCE_IME_LANGUAGE_FRENCH,
        [SCE_SYSTEM_PARAM_LANG_SPANISH] = SCE_IME_LANGUAGE_SPANISH,
        [SCE_SYSTEM_PARAM_LANG_GERMAN] = SCE_IME_LANGUAGE_GERMAN,
        [SCE_SYSTEM_PARAM_LANG_ITALIAN] = SCE_IME_LANGUAGE_ITALIAN,
        [SCE_SYSTEM_PARAM_LANG_DUTCH] = SCE_IME_LANGUAGE_DUTCH,
        [SCE_SYSTEM_PARAM_LANG_PORTUGUESE_PT] = SCE_IME_LANGUAGE_PORTUGUESE,
        [SCE_SYSTEM_PARAM_LANG_FINNISH] = SCE_IME_LANGUAGE_FINNISH,
        [SCE_SYSTEM_PARAM_LANG_SWEDISH] = SCE_IME_LANGUAGE_SWEDISH,
        [SCE_SYSTEM_PARAM_LANG_DANISH] = SCE_IME_LANGUAGE_DANISH,
        [SCE_SYSTEM_PARAM_LANG_NORWEGIAN] = SCE_IME_LANGUAGE_NORWEGIAN,
        [SCE_SYSTEM_PARAM_LANG_PORTUGUESE_BR] = SCE_IME_LANGUAGE_PORTUGUESE_BR,
    };
    const unsigned at = (unsigned)vita_language();

    return SCE_IME_LANGUAGE_ENGLISH | SCE_IME_LANGUAGE_ENGLISH_GB | (at < sizeof own / sizeof *own ? own[at] : 0);
}
