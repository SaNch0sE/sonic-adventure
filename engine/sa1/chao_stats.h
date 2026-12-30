/* the numbers of the Chao the player holds or stands by, which the game keeps
 * and never shows. a Dreamcast shows some on the VMU, in Chao Adventure */
#ifndef SA1_CHAO_STATS_H
#define SA1_CHAO_STATS_H

#define CHAO_STATS_SKILLS 5 /* swim, fly, run, power, and its health */
#define CHAO_STATS_LIKES 6 /* Sonic, Tails, Knuckles, Amy, E-102 and Big */

struct chao_stats {
    char name[8]; /* empty where it has none */
    int skill[CHAO_STATS_SKILLS]; /* 0 to 9999 */
    int like[CHAO_STATS_LIKES]; /* -100 to 100 */
};

/* the Chao to show now, or 0 where none is near */
int chao_stats_now(struct chao_stats *out);
const char *chao_stats_skill(int skill); /* its label, in English */
const char *chao_stats_player(int like); /* a name, the same in each language */
/* forget the Chao: its garden is gone */
void chao_stats_clear(void);

#endif
