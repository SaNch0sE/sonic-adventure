/* see notice.h. vita2d draws the frames under the system's dialog, with shaders it brings compiled */
#include "notice.h"

#include <psp2/apputil.h>
#include <psp2/common_dialog.h>
#include <psp2/message_dialog.h>
#include <psp2/system_param.h>
#include <stdio.h>
#include <string.h>
#include <vita2d.h>

static int notice(const char *words, int buttons)
{
    SceMsgDialogResult answer;
    SceMsgDialogUserMessageParam message;
    SceMsgDialogParam param;
    SceCommonDialogConfigParam config;
    SceAppUtilInitParam init;
    SceAppUtilBootParam boot;
    int result, value;

    if ((result = vita2d_init()) < 0) {
        fprintf(stderr, "notice: vita2d: %#x\n", (unsigned)result);
        return 0;
    }
    sceCommonDialogConfigParamInit(&config);
    /* the player's language, and which of Cross and Circle confirms */
    memset(&init, 0, sizeof init);
    memset(&boot, 0, sizeof boot);
    if ((result = sceAppUtilInit(&init, &boot)) < 0) {
        fprintf(stderr, "notice: no system settings: %#x\n", (unsigned)result);
    }
    if (sceAppUtilSystemParamGetInt(SCE_SYSTEM_PARAM_ID_LANG, &value) >= 0) {
        config.language = value;
    }
    if (sceAppUtilSystemParamGetInt(SCE_SYSTEM_PARAM_ID_ENTER_BUTTON, &value) >= 0) {
        config.enterButtonAssign = value;
    }
    if ((result = sceCommonDialogSetConfigParam(&config)) < 0) {
        fprintf(stderr, "notice: the dialog's settings: %#x\n", (unsigned)result);
    }
    memset(&message, 0, sizeof message);
    message.msg = (const SceChar8 *)words;
    message.buttonType = buttons;
    sceMsgDialogParamInit(&param);
    param.mode = SCE_MSG_DIALOG_MODE_USER_MSG;
    param.userMsgParam = &message;
    if ((result = sceMsgDialogInit(&param)) < 0) {
        fprintf(stderr, "notice: no dialog: %#x\n", (unsigned)result);
        return 0;
    }
    vita2d_set_vblank_wait(1);
    vita2d_set_clear_color(RGBA8(0x0a, 0x1a, 0x3a, 0xff)); /* loading.c's deep blue */
    while (sceMsgDialogGetStatus() == SCE_COMMON_DIALOG_STATUS_RUNNING) {
        vita2d_start_drawing();
        vita2d_clear_screen();
        vita2d_end_drawing();
        vita2d_common_dialog_update();
        vita2d_swap_buffers();
    }
    memset(&answer, 0, sizeof answer);
    sceMsgDialogGetResult(&answer);
    sceMsgDialogTerm();
    return answer.buttonId == SCE_MSG_DIALOG_BUTTON_ID_YES ? 2 : 1;
}

int notice_show(const char *words)
{
    return notice(words, SCE_MSG_DIALOG_BUTTON_TYPE_OK) != 0;
}

int notice_ask(const char *words)
{
    return notice(words, SCE_MSG_DIALOG_BUTTON_TYPE_YESNO) == 2;
}
