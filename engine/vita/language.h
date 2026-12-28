/* the Vita's own settings, as its owner set them */
#ifndef VITA_LANGUAGE_H
#define VITA_LANGUAGE_H

/* a setting by its SCE_SYSTEM_PARAM_ID_*, or otherwise where the Vita doesn't tell it */
int system_setting(int id, int otherwise);
/* the port's words and the game's first language follow the Vita's language */
void language_start(void);
/* the system's keyboard for that language: SCE_IME_LANGUAGE_* bits, English among them */
unsigned long long language_keyboards(void);

#endif
