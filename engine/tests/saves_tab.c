/* the Saves tab's rules (engine/sa1/saves.c), over a list of backups the test holds */
#include "../sa1/saves.c"

static int bad;
#define CHECK(test) ((test) ? (void)0 : (void)(bad++, fprintf(stderr, "saves_tab: line %d: %s\n", __LINE__, #test)))

static struct native_backup have[NATIVE_BACKUPS];
static int held, damaged_at = -1, full, used = -1, asked, typed;
static char given[64];

const char saves_file_name[] = "SAVES";
int saves_read(const uint8_t *file, struct saves_slot slot[SAVES_SLOTS])
{
    memset(slot, 0, SAVES_SLOTS * sizeof *slot);
    slot[0] = (struct saves_slot){1, file[0], 296};
    return 1;
}
static void test_clock(const time_t *at, struct tm *local)
{
    (void)at;
    *local = (struct tm){.tm_year = 126, .tm_mon = 11, .tm_mday = 25, .tm_hour = 9, .tm_min = 5};
}
void (*native_clock)(const time_t *at, struct tm *local) = test_clock;
static int at_of(const struct native_backup *b)
{
    for (int i = 0; i < held; i++) {
        if (!strcmp(have[i].name, b->name)) {
            return i;
        }
    }
    return -1;
}
int native_backups(struct native_backup *to, int most)
{
    memcpy(to, have, (size_t)(held < most ? held : most) * sizeof *have);
    return held < most ? held : most;
}
int native_backup_file(const struct native_backup *b, const char *name, uint8_t *to, uint32_t size)
{
    CHECK(!strcmp(name, "SAVES") && size == SAVES_FILE);
    to[0] = 46;
    return at_of(b) == damaged_at ? -1 : (int)size;
}
int native_backup_make(const char *name, const struct tm *now)
{
    CHECK(!name);
    if (full) {
        return 0;
    }
    memmove(have + 2, have + 1, (size_t)(held - 1) * sizeof *have);
    have[1] = (struct native_backup){.file = "new", .name = "Backup 9", .when = *now};
    held++;
    return 1;
}
int native_backup_rename(const struct native_backup *b, const char *name)
{
    int at = at_of(b);

    if (!*name) {
        return 0;
    }
    snprintf(have[at].name, sizeof have[at].name, "%s", name);
    return 1;
}
int native_backup_delete(const struct native_backup *b)
{
    int at = at_of(b);

    memmove(have + at, have + at + 1, (size_t)(held - at - 1) * sizeof *have);
    held--;
    return 1;
}
int native_backup_use(const struct native_backup *b, const struct tm *now)
{
    (void)now;
    used = full ? -1 : at_of(b);
    return !full;
}
static int name_ask(const char *title, const char *now)
{
    CHECK(*title);
    snprintf(given, sizeof given, "%s", now);
    typed = 0;
    return ++asked;
}
static int name_poll(char *name, size_t size)
{
    snprintf(name, size, "%s", given);
    return typed;
}

/* an automatic one, and n of the player's */
static void with(int n)
{
    held = n + 1;
    damaged_at = used = -1;
    full = 0;
    memset(have, 0, sizeof have);
    for (int i = 0; i <= n; i++) {
        snprintf(have[i].name, sizeof have[i].name, i ? "Save %d" : "Automatic", i);
        have[i].automatic = !i;
        have[i].when = (struct tm){.tm_year = 126, .tm_mon = 11, .tm_mday = 24, .tm_hour = 20, .tm_min = 5};
    }
    saves_open();
}
static void go(int steps)
{
    while (steps--) {
        CHECK(saves_step(SAVES_DOWN) == SAVES_IDLE);
    }
}
static const struct saves_row *here(void)
{
    const struct saves_view *v = saves_view();

    return &v->row[v->cursor];
}

int main(void)
{
    const struct saves_view *v;

    sa1_name_ask = name_ask;
    sa1_name_poll = name_poll;

    /* the rows, and what the line under them tells */
    with(2);
    v = saves_view();
    CHECK(v->rows == 4 && v->cursor == 0 && !v->above && !v->below && !v->ask);
    CHECK(!strcmp(v->row[0].name, "Back up now") && !v->row[0].date[0] && !strcmp(v->detail, NOTE));
    CHECK(!strcmp(v->row[2].date, "24 Dec 2026") && !strcmp(v->row[2].time, "20:05"));
    go(2);
    CHECK(!strcmp(saves_view()->detail, "1: 46 emblems, 4:56     2: empty     3: empty"));
    /* round the ends */
    go(2);
    CHECK(saves_view()->cursor == 0 && saves_step(SAVES_UP) == SAVES_IDLE && saves_view()->cursor == 3);

    /* back up, and the card full */
    with(1);
    CHECK(saves_step(SAVES_USE) == SAVES_IDLE && held == 3 && !strcmp(saves_view()->row[2].name, "Backup 9"));
    CHECK(strstr(saves_view()->detail, "backed up"));
    full = 1;
    saves_step(SAVES_USE);
    CHECK(held == 3 && strstr(saves_view()->detail, "couldn't"));
    go(1);
    CHECK(!strstr(saves_view()->detail, "couldn't"));

    /* use: only after a yes, with the words drawn before the restart */
    with(2), go(2);
    CHECK(saves_step(SAVES_USE) == SAVES_BUSY && strstr(saves_view()->ask, "Save 1") && used == -1);
    CHECK(saves_step(SAVES_BACK) == SAVES_BUSY && used == -1 && saves_step(0) == SAVES_IDLE && !saves_view()->ask);
    saves_step(SAVES_USE);
    CHECK(saves_step(0) == SAVES_BUSY && saves_step(SAVES_DOWN | SAVES_DELETE | SAVES_NAME) == SAVES_BUSY && used == -1);
    CHECK(saves_step(SAVES_USE) == SAVES_BUSY && used == 1 && strstr(saves_view()->ask, "restarts"));
    CHECK(saves_step(0) == SAVES_RESTART);
    /* a switch that failed says so and goes on */
    with(2), go(2), full = 1;
    saves_step(SAVES_USE);
    CHECK(saves_step(SAVES_USE) == SAVES_BUSY && saves_step(0) == SAVES_IDLE && strstr(saves_view()->detail, "Nothing"));

    /* a damaged one can only be deleted. every row is read, not the cursor's alone */
    with(3), damaged_at = 3, saves_open();
    for (int i = 0; i < 5; i++) {
        saves_step(0);
    }
    CHECK(saves_view()->row[4].damaged && !saves_view()->row[3].damaged);
    go(4);
    CHECK(saves_step(SAVES_USE) == SAVES_IDLE && !saves_view()->ask && strstr(saves_view()->detail, "damaged"));
    CHECK(saves_step(SAVES_DELETE) == SAVES_BUSY && held == 4);
    damaged_at = -1;
    CHECK(saves_step(SAVES_USE) == SAVES_BUSY && held == 3 && saves_step(0) == SAVES_IDLE);
    CHECK(!strcmp(here()->name, "Save 2")); /* the last row went, and the cursor with it */

    /* the automatic one is used, not named or deleted */
    with(1), go(1), asked = 0;
    CHECK(saves_step(SAVES_DELETE) == SAVES_IDLE && saves_step(SAVES_NAME) == SAVES_IDLE && !asked && held == 2);
    CHECK(saves_step(SAVES_USE) == SAVES_BUSY && saves_view()->ask);

    /* a name: the keyboard has every button while it is open */
    with(2), go(2);
    CHECK(saves_step(SAVES_NAME) == SAVES_BUSY && asked == 1 && !strcmp(given, "Save 1"));
    CHECK(saves_step(SAVES_BACK | SAVES_USE) == SAVES_BUSY && !saves_view()->ask);
    strcpy(given, "Before Chaos 4"), typed = 1;
    CHECK(saves_step(0) == SAVES_BUSY && saves_step(0) == SAVES_IDLE && !strcmp(here()->name, "Before Chaos 4"));
    saves_step(SAVES_NAME), typed = -1, strcpy(given, "Not this"), saves_step(0);
    CHECK(!strcmp(here()->name, "Before Chaos 4"));
    saves_step(SAVES_NAME), typed = 1, given[0] = 0, saves_step(0);
    CHECK(!strcmp(here()->name, "Before Chaos 4") && strstr(saves_view()->detail, "stays"));
    sa1_name_ask = NULL;
    CHECK(saves_step(SAVES_NAME) == SAVES_IDLE && !strstr(saves_view()->hint, "rename"));

    /* a list longer than the screen follows the cursor both ways */
    with(20);
    CHECK(saves_view()->rows == SAVES_ROWS && saves_view()->below && !saves_view()->above);
    go(10);
    v = saves_view();
    CHECK(v->above && v->below && v->cursor == SAVES_ROWS - 1 && !strcmp(here()->name, "Save 9"));
    saves_step(SAVES_UP);
    CHECK(!strcmp(here()->name, "Save 8") && saves_view()->cursor == SAVES_ROWS - 2);
    go(12);
    CHECK(!saves_view()->below && !strcmp(here()->name, "Save 20"));
    go(1);
    CHECK(saves_view()->cursor == 0 && !saves_view()->above);

    /* in French, over the same list. the port's own names stay English in the files, and are read in French */
    words_use(2);
    sa1_name_ask = name_ask;
    with(3);
    strcpy(have[0].name, "Automatic: previous save"), strcpy(have[1].name, "Before switching");
    strcpy(have[2].name, "Backup 12"), strcpy(have[3].name, "Backup 12b"), saves_open();
    v = saves_view();
    CHECK(!strcmp(v->row[0].name, "Copier") && !strcmp(v->row[1].name, "Auto : partie précédente"));
    CHECK(!strcmp(v->row[2].name, "Avant chargement") && !strcmp(v->row[3].name, "Copie 12"));
    CHECK(!strcmp(v->row[4].name, "Backup 12b") && !strcmp(v->row[2].date, "24 déc 2026"));
    CHECK(tr_english(v->hint) && !strcmp(tr_english(v->row[0].name), "Back up now") && !tr_english(v->row[4].name));
    go(3);
    CHECK(!strcmp(saves_view()->detail, "1: 46 embl., 4:56     2: vide     3: vide"));
    CHECK(saves_step(SAVES_USE) == SAVES_BUSY && strstr(saves_view()->ask, "Charger cette copie ?\nCopie 12\n24 déc 2026"));
    CHECK(!strcmp(have[2].name, "Backup 12"));
    saves_step(SAVES_BACK), saves_step(0), full = 1, go(2), saves_step(SAVES_USE);
    CHECK(strstr(saves_view()->detail, "Échec de la copie"));
    /* a language with no words of its own is English, and one with no file */
    words_use(0), full = 0, saves_open();
    CHECK(!strcmp(saves_view()->row[0].name, "Back up now") && !strcmp(saves_view()->row[3].name, "Backup 12"));
    CHECK(!strcmp(words_name(), "ja") && words_game() == 0);
    words_use(8);
    CHECK(!strcmp(words_name(), "en") && words_game() == 1 && !strcmp(tr("Saves"), "Saves"));

    printf("saves_tab: %d bad\n", bad);
    return bad != 0;
}
