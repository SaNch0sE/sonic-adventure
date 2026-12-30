/* the Chao to show, and its numbers (chao_stats.h) */
#include "chao_stats.h"

#include <ninja.h>
#include <string.h>

#include "chao/chao.h"
#include "native.h"
#include "player/player.h"
#include "system/port.h"
#include "system/task.h"
#include "words.h"

#define NEAR 40.0F /* how close the player stands to it. Sonic is 10 tall */
/* how much closer another has to be to take its place, of the distance squared */
#define NEARER 0.7F
#define KEPT 30 /* the vsyncs it stays after it was last seen */

static struct {
    const struct chao *chao;
    int held;
    float away; /* squared */
    unsigned long seen;
} best;

void chao_stats_clear(void)
{
    best.chao = NULL;
}

/* each Chao of a garden calls this as it is drawn (al_main/chao_name.c) */
void port_chao_seen(const struct chao *chao, const NJS_POINT3 *at, int held)
{
    const int gone = !best.chao || native_vsyncs - best.seen > KEPT;
    float x, y, z, away;

    if (!player_work[0] || chao->type >= CHAO_EGG) {
        return;
    }
    x = at->x - player_work[0]->pos.x;
    y = at->y - player_work[0]->pos.y;
    z = at->z - player_work[0]->pos.z;
    away = x * x + y * y + z * z;
    if (!held && away > NEAR * NEAR) {
        return;
    }
    if (gone || chao == best.chao || held > best.held ||
        (held == best.held && away < best.away * NEARER)) {
        best.chao = chao;
        best.held = held;
        best.away = away;
        best.seen = native_vsyncs;
    }
}

int chao_stats_now(struct chao_stats *out)
{
    const struct chao *c = best.chao;

    if (!c || native_vsyncs - best.seen > KEPT || c->type >= CHAO_EGG) {
        return 0;
    }
    memset(out, 0, sizeof *out);
    for (int i = 0; i < CHAO_NAME_SIZE - 1 && c->name[i]; i++) {
        out->name[i] = c->name[i] >= ' ' && c->name[i] <= '~' ? (char)c->name[i] : '?';
    }
    out->skill[0] = c->skills.swim;
    out->skill[1] = c->skills.fly;
    out->skill[2] = c->skills.run;
    out->skill[3] = c->skills.power;
    out->skill[4] = c->hp;
    for (int i = 0; i < CHAO_STATS_LIKES; i++) {
        out->like[i] = c->likes[i].like;
    }
    return 1;
}

const char *chao_stats_skill(int skill)
{
    static const char *const labels[CHAO_STATS_SKILLS] = {TR("Swim"), TR("Fly"), TR("Run"), TR("Power"), TR("Health")};

    return labels[skill];
}

const char *chao_stats_player(int like)
{
    static const char *const names[CHAO_STATS_LIKES] = {"Sonic", "Tails", "Knuckles", "Amy", "E-102", "Big"};

    return names[like];
}
