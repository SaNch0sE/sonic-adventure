/* the Chao whose numbers the port shows (engine/sa1/chao_stats.c), in a garden
 * of the test's own. it returns 0, or 1 with each failed line */
#include <stdio.h>
#include <string.h>

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Weverything"
#include "../sa1/chao_stats.c"
#pragma clang diagnostic pop

static struct task_work sonic;
struct task_work *player_work[8] = {&sonic};
unsigned long native_vsyncs = 1000;
static int failures;
#define CHECK(c) ((c) ? (void)0 : (void)(failures++, printf("chao_stats: line %d: %s\n", __LINE__, #c)))

static void seen(const struct chao *chao, float x, int held)
{
    const NJS_POINT3 at = {x, 0, 0};

    port_chao_seen(chao, &at, held);
}

static int shown(const struct chao *chao)
{
    struct chao_stats s;

    return chao_stats_now(&s) && s.skill[0] == chao->skills.swim;
}

int main(void)
{
    static struct chao a = {.type = CHAO_CHILD, .name = "CHACHA", .skills = {120, 45, 300, 80}, .hp = 500},
                       b = {.type = CHAO_RUN, .skills = {7, 0, 0, 9999}}, egg = {.type = CHAO_EGG};
    struct chao_stats s;

    a.likes[0].like = 60;
    a.likes[5].like = -100;
    CHECK(!chao_stats_now(&s));
    /* one too far off, and an egg, show nothing */
    seen(&a, 41, 0);
    seen(&egg, 1, 0);
    CHECK(!chao_stats_now(&s));
    seen(&a, 30, 0);
    CHECK(chao_stats_now(&s) && !strcmp(s.name, "CHACHA"));
    CHECK(s.skill[0] == 120 && s.skill[1] == 45 && s.skill[2] == 300 && s.skill[3] == 80 && s.skill[4] == 500);
    CHECK(s.like[0] == 60 && s.like[5] == -100);
    /* a little nearer isn't enough, or two that walk side by side would take turns */
    seen(&b, 28, 0);
    CHECK(shown(&a));
    seen(&b, 20, 0);
    CHECK(shown(&b) && chao_stats_now(&s) && !s.name[0] && s.skill[3] == 9999);
    /* the one in the player's hands is it, wherever the other stands */
    seen(&a, 35, 1);
    CHECK(shown(&a));
    seen(&b, 1, 0);
    CHECK(shown(&a));
    /* let go, the near one takes over */
    seen(&a, 35, 0);
    seen(&b, 1, 0);
    CHECK(shown(&b));
    /* it stays a moment, then goes with its Chao */
    native_vsyncs += KEPT;
    CHECK(shown(&b));
    native_vsyncs++;
    CHECK(!chao_stats_now(&s));
    seen(&a, 39, 0);
    CHECK(shown(&a));
    chao_stats_clear();
    CHECK(!chao_stats_now(&s));
    if (!failures) {
        printf("chao_stats: ok\n");
    }
    return failures != 0;
}
