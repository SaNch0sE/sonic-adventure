/* the port's own words in the player's language. the code holds the English, and translations/ the others */
#ifndef WORDS_H
#define WORDS_H

#include <stddef.h>

/* take the language of the Vita's number (SCE_SYSTEM_PARAM_LANG_*): English until then, and for one without a file */
void words_use(int vita);
/* its file's name, as "fr" */
const char *words_name(void);
/* the Dreamcast's number for it (shinobi.h's SYD_CFG_*), as syCfgGetLanguage gives it: English for one the game lacks */
int words_game(void);

/* the text in that language: itself where it is English or its file doesn't have it */
const char *tr(const char *english) __attribute__((format_arg(1)));
/* the English of a text that tr gave, by its address; null for any other text */
const char *tr_english(const char *given);
/* marks a text that tr gets later, as in a table. tests/test_words.py looks for both */
#define TR(english) english

/* a backup's name as the player reads it: the names the port makes stay English on the memory card, so that every
 * language finds them again. the name itself, or to */
const char *words_backup(const char *name, char *to, size_t size);

#endif
