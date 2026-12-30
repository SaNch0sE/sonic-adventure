/* see skin.h. a file is anyone's, so each number is checked before anything uses it: a skin that is read can be drawn and
 * played with, whatever was in it */
#include "skin.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "../sa1/hud_page.h"
#include "../sa1/vmu.h"
#include "page.h"
#include "vmu_core.h"

#define FIELDS 48
#define WORD 40
#define FAR_OUT 2000 /* no place on or around the page is further */

struct reader {
    int line, fields;
    char field[FIELDS][WORD];
    const char *rest[FIELDS]; /* the line from each field on */
    char *error;
    size_t room;
    struct skin_file *file;
    size_t words;
    int has_screen, has_pad, has_ink;
    struct skin *skin;
    int upright;
};

static int wrong(const struct reader *r, const char *form, ...) __attribute__((format(printf, 2, 3)));
static int wrong(const struct reader *r, const char *form, ...)
{
    va_list list;
    int used = r->line ? snprintf(r->error, r->room, "line %d: ", r->line) : 0;

    va_start(list, form);
    if (used >= 0 && (size_t)used < r->room) {
        vsnprintf(r->error + used, r->room - (size_t)used, form, list);
    }
    va_end(list);
    return 0;
}

/* a whole number within its bounds */
static int number(const struct reader *r, int field, int least, int most, int16_t *out)
{
    const char *c = field < r->fields ? r->field[field] : "";
    const int minus = *c == '-';
    int value = 0;

    if (field >= r->fields) {
        return wrong(r, "%s needs more numbers", r->field[0]);
    }
    c += minus;
    if (!*c || strlen(c) > 5) {
        return wrong(r, "\"%s\" is no number", r->field[field]);
    }
    for (; *c; c++) {
        if (*c < '0' || *c > '9') {
            return wrong(r, "\"%s\" is no number", r->field[field]);
        }
        value = value * 10 + *c - '0';
    }
    value = minus ? -value : value;
    if (value < least || value > most) {
        return wrong(r, "%d has to be from %d to %d", value, least, most);
    }
    *out = (int16_t)value;
    return 1;
}

static int color(const struct reader *r, int field, uint32_t *out)
{
    const char *c = field < r->fields ? r->field[field] : "";
    uint32_t value = 0;

    if (strlen(c) != 7 || *c != '#') {
        return wrong(r, "a color like #57a0ff is missing after %s", r->field[field > 0 && field <= r->fields ? field - 1 : 0]);
    }
    for (c++; *c; c++) {
        const int digit = *c >= '0' && *c <= '9'   ? *c - '0'
                          : *c >= 'a' && *c <= 'f' ? *c - 'a' + 10
                          : *c >= 'A' && *c <= 'F' ? *c - 'A' + 10
                                                   : -1;

        if (digit < 0) {
            return wrong(r, "\"%s\" is no color", r->field[field]);
        }
        value = value << 4 | (uint32_t)digit;
    }
    *out = RGB(value >> 16 & 255, value >> 8 & 255, value & 255);
    return 1;
}

static int is(const struct reader *r, int field, const char *word)
{
    return field < r->fields && !strcmp(r->field[field], word);
}

static int no_more(const struct reader *r, int fields)
{
    return r->fields <= fields ? 1 : wrong(r, "\"%s\" is too much here", r->field[fields]);
}

/* the rest of the line from a field on, kept with the file */
static const char *words_of(struct reader *r, int field)
{
    const char *from = field < r->fields ? r->rest[field] : "";
    const size_t length = strlen(from);
    char *to = r->file->words + r->words;

    if (r->words + length + 1 > SKIN_WORDS) {
        return NULL;
    }
    memcpy(to, from, length + 1);
    r->words += length + 1;
    return to;
}

static const struct outline *outline_named(const struct reader *r, const char names[SKIN_OUTLINES][WORD], int field)
{
    for (int i = 0; i < r->skin->outlines; i++) {
        if (is(r, field, names[i])) {
            return &r->skin->outline[i];
        }
    }
    wrong(r, "there is no outline \"%s\" above", field < r->fields ? r->field[field] : "");
    return NULL;
}

static float between(const int16_t *a, const int16_t *b)
{
    const float dx = (float)(a[0] - b[0]), dy = (float)(a[1] - b[1]);

    return sqrtf(dx * dx + dy * dy);
}

/* outline NAME x,y,bend ... */
static int read_outline(struct reader *r, char names[SKIN_OUTLINES][WORD])
{
    struct outline *out = &r->skin->outline[r->skin->outlines];

    if (r->skin->outlines == SKIN_OUTLINES) {
        return wrong(r, "there can be %d outlines", SKIN_OUTLINES);
    }
    if (r->fields < 5 || r->fields - 2 > OUTLINE_CORNERS) {
        return wrong(r, "an outline has a name and 3 to %d corners", OUTLINE_CORNERS);
    }
    out->count = (int16_t)(r->fields - 2);
    for (int i = 0; i < out->count; i++) {
        struct reader corner = *r; /* its three numbers as fields of their own */
        char text[WORD], *part = text;

        snprintf(text, sizeof text, "%s", r->field[i + 2]);
        corner.fields = 1;
        for (char *comma; corner.fields < 5; part = comma + 1) {
            comma = strchr(part, ',');
            if (comma) {
                *comma = 0;
            }
            snprintf(corner.field[corner.fields++], WORD, "%s", part);
            if (!comma) {
                break;
            }
        }
        if (corner.fields != 4) {
            return wrong(r, "\"%s\" is no corner like 20,40,8", r->field[i + 2]);
        }
        if (!number(&corner, 1, -FAR_OUT, FAR_OUT, &out->at[i][0]) || !number(&corner, 2, -FAR_OUT, FAR_OUT, &out->at[i][1]) ||
            !number(&corner, 3, 0, FAR_OUT, &out->at[i][2])) {
            return 0;
        }
    }
    for (int i = 0; i < out->count; i++) {
        const int16_t *a = out->at[i], *b = out->at[(i + 1) % out->count];

        if (between(a, b) < 1 || (float)(a[2] + b[2]) > between(a, b)) {
            return wrong(r, "corners %d and %d are too close for their bends", i + 1, (i + 1) % out->count + 1);
        }
    }
    memcpy(names[r->skin->outlines++], r->field[1], WORD);
    return 1;
}

/* the parts that are a color and numbers alone, each with its bounds */
#define PLACE {-FAR_OUT, FAR_OUT}
#define ROUND {1, FAR_OUT}
#define BEND_OF {0, 500}
#define PERCENT {0, 100}
static const struct kind {
    const char *name;
    enum part_kind kind;
    int count;
    struct {
        int16_t least, most;
    } bounds[9];
} kinds[] = {
    {"body", PART_BODY, 8, {PLACE, PLACE, PLACE, PLACE, BEND_OF, BEND_OF, BEND_OF, {0, 200}}},
    {"box", PART_BOX, 5, {PLACE, PLACE, PLACE, PLACE, BEND_OF}},
    {"round", PART_ROUND, 3, {PLACE, PLACE, ROUND}},
    {"line", PART_PILL, 5, {PLACE, PLACE, PLACE, PLACE, {1, 500}}},
    {"four", PART_FOUR, 9, {PLACE, PLACE, PLACE, PLACE, PLACE, PLACE, PLACE, PLACE, BEND_OF}},
    {"window", PART_WINDOW, 9, {PLACE, PLACE, PLACE, PLACE, PLACE, PLACE, PLACE, PLACE, BEND_OF}},
    {"light", PART_LIGHT, 6, {PLACE, PLACE, ROUND, ROUND, PERCENT, {-360, 360}}},
    {"band", PART_BAND, 6, {{0, 500}, {1, 500}, PERCENT, PERCENT, PERCENT, PERCENT}},
    {"rim", PART_RIM, 2, {{1, 200}, PERCENT}},
    {"holes", PART_DOTS, 6, {PLACE, PLACE, {1, 20}, {1, 20}, {2, 100}, {1, 50}}}};

static int read_part(struct reader *r, const char names[SKIN_OUTLINES][WORD])
{
    struct part *part = &r->skin->part[r->skin->parts];
    const struct kind *kind = NULL;

    memset(part, 0, sizeof *part);
    for (size_t i = 0; i < sizeof kinds / sizeof *kinds; i++) {
        kind = is(r, 0, kinds[i].name) ? &kinds[i] : kind;
    }
    if (!kind && !is(r, 0, "shape") && !is(r, 0, "words")) {
        return wrong(r, "there is no \"%s\"", r->field[0]);
    }
    if (r->skin->parts == SKIN_PARTS) {
        return wrong(r, "there can be %d parts", SKIN_PARTS);
    }
    if (!color(r, 1, &part->color)) {
        return 0;
    }
    if (r->skin->parts == 0 && !(kind && kind->kind == PART_BODY)) {
        return wrong(r, "a body has to come before %s", r->field[0]);
    }
    if (kind) {
        const int outlined = kind->kind == PART_BODY && r->fields == 7;

        part->kind = kind->kind;
        for (int i = 0; i < (outlined ? 4 : kind->count); i++) {
            if (!number(r, i + 2, kind->bounds[i].least, kind->bounds[i].most, &part->of[i])) {
                return 0;
            }
        }
        if (outlined && !(part->outline = outline_named(r, names, 6))) {
            return 0;
        }
        if (!no_more(r, outlined ? 7 : kind->count + 2)) {
            return 0;
        }
        if ((kind->kind == PART_BODY || kind->kind == PART_BOX) && (part->of[2] <= part->of[0] || part->of[3] <= part->of[1])) {
            return wrong(r, "its right has to be past its left, and its end past its top");
        }
        if (kind->kind == PART_BODY && (part->of[2] - part->of[0] < 100 || part->of[3] - part->of[1] < 100)) {
            return wrong(r, "the body is too small");
        }
        if (kind->kind == PART_PILL && part->of[0] == part->of[2] && part->of[1] == part->of[3]) {
            return wrong(r, "the line has no length: a round has none");
        }
        if (kind->kind == PART_BAND) {
            int window = 0;

            for (int i = 0; i < r->skin->parts; i++) {
                window |= r->skin->part[i].kind == PART_WINDOW;
            }
            if (!window) {
                return wrong(r, "a band goes around a window, which has to come before it");
            }
        }
    } else if (is(r, 0, "shape")) {
        part->kind = PART_SHAPE;
        if (!(part->outline = outline_named(r, names, 2)) || !number(r, 3, 0, 200, &part->of[0]) || !no_more(r, 4)) {
            return 0;
        }
    } else { /* words #color x y small|large lean TEXT */
        part->kind = PART_WORDS;
        if (!number(r, 2, -FAR_OUT, FAR_OUT, &part->of[0]) || !number(r, 3, 0, FAR_OUT, &part->of[1]) ||
            !number(r, 5, -60, 60, &part->of[3])) {
            return 0;
        }
        if (!is(r, 4, "small") && !is(r, 4, "large")) {
            return wrong(r, "words are small or large");
        }
        part->of[2] = is(r, 4, "large");
        if (r->fields < 7) {
            return wrong(r, "the words are missing at the end");
        }
        if (!(part->words = words_of(r, 6))) {
            return wrong(r, "there are too many words in this file");
        }
        if (hud_text_width(part->of[2], part->words) > HUD_PAGE_W - 4) {
            return wrong(r, "these words are too long. use two lines of words for them");
        }
    }
    r->skin->parts++;
    return 1;
}

static int read_pad(struct reader *r)
{
    struct skin *s = r->skin;
    const int drawn = is(r, 5, "drawn");

    if (!number(r, 1, 0, PAGE_LONG, &s->pad.x) || !number(r, 2, 0, PAGE_LONG, &s->pad.y) || !number(r, 3, 30, 200, &s->pad.r) ||
        !number(r, 4, 8, 100, &s->pad.arm)) {
        return 0;
    }
    if (s->pad.arm * 2 >= s->pad.r * 2 - 8) {
        return wrong(r, "the pad's arms are wider than they are long");
    }
    s->pad.color = s->pad.edge = s->pad.arrows = 0;
    if (!drawn && (!color(r, 5, &s->pad.color) || !color(r, 6, &s->pad.edge) || (!is(r, 7, "none") && !color(r, 7, &s->pad.arrows)))) {
        return 0;
    }
    r->has_pad = 1;
    return no_more(r, drawn ? 6 : 8);
}

/* button NAME x y r #color #edge [slant LENGTH] [label x y] */
static int read_button(struct reader *r)
{
    static const struct {
        const char *name;
        unsigned button;
    } names[SKIN_BUTTONS] = {{"A", VMU_BTN_A}, {"B", VMU_BTN_B}, {"MODE", VMU_BTN_MODE}, {"SLEEP", VMU_BTN_SLEEP}};
    int at = 7;

    for (int i = 0; i < SKIN_BUTTONS; i++) {
        struct skin_button *b = &r->skin->button[i];

        if (!is(r, 1, names[i].name)) {
            continue;
        }
        if (b->button) {
            return wrong(r, "there is a button %s already", names[i].name);
        }
        memset(b, 0, sizeof *b);
        b->print = names[i].name;
        if (!number(r, 2, 0, PAGE_LONG, &b->x) || !number(r, 3, 0, PAGE_LONG, &b->y) || !number(r, 4, 5, 120, &b->r) ||
            !color(r, 5, &b->color) || !color(r, 6, &b->edge)) {
            return 0;
        }
        if (is(r, at, "slant")) {
            if (!number(r, at + 1, 1, 120, &b->pill)) {
                return 0;
            }
            at += 2;
        }
        if (is(r, at, "label")) {
            if (!number(r, at + 1, -200, 200, &b->print_x) || !number(r, at + 2, -200, 200, &b->print_y)) {
                return 0;
            }
            at += 3;
        }
        b->button = names[i].button;
        return no_more(r, at);
    }
    return wrong(r, "a button is A, B, MODE or SLEEP");
}

/* a way's lines are all read: is it whole, and can it be played with */
static int finish(struct reader *r)
{
    const struct skin *s = r->skin;
    const int w = r->upright ? PAGE_SHORT : PAGE_LONG, foot = r->upright ? PAGE_FOOT_UPRIGHT : PAGE_FOOT_SIDEWAYS;
    const char *way = r->upright ? "upright" : "sideways";
    const struct page_kind kind = {r->upright, s, NULL};
    struct page_spot spot, other;

    if (!s) {
        return 1;
    }
    r->line = 0;
    if (!r->has_screen || !r->has_ink || !r->has_pad || !s->parts) {
        return wrong(r, "[%s] has no %s line", way, !r->has_screen ? "screen" : !r->has_ink ? "ink" : !s->parts ? "body" : "pad");
    }
    for (int i = 0; i < SKIN_BUTTONS; i++) {
        if (!s->button[i].button) {
            return wrong(r, "[%s] has no button %s", way, (const char *const[]){"A", "B", "MODE", "SLEEP"}[i]);
        }
    }
    for (int i = 0; page_spot(kind, i, &spot); i++) {
        const char *name = i < 4 ? "the pad" : s->button[i - 4].print;

        if (spot.x < spot.r || spot.x + spot.r > w || spot.y < spot.r || spot.y + spot.r >= foot) {
            return wrong(r, "[%s] %s is outside: x goes to %d and y to %d", way, name, w, foot);
        }
        if (spot.x + spot.r > s->screen_x && spot.x - spot.r < s->screen_x + VMU_W * s->zoom && spot.y + spot.r > s->screen_y &&
            spot.y - spot.r < s->screen_y + VMU_H * s->zoom) {
            return wrong(r, "[%s] %s lies on the screen", way, name);
        }
        for (int k = i < 4 ? i : 0; k < i; k++) {
            page_spot(kind, k, &other);
            if (between((const int16_t[]){(int16_t)spot.x, (int16_t)spot.y}, (const int16_t[]){(int16_t)other.x, (int16_t)other.y}) <
                (float)(spot.r + other.r)) {
                return wrong(r, "[%s] %s and %s are on each other", way, k < 4 ? "the pad" : s->button[k - 4].print, name);
            }
        }
    }
    r->file->has[r->upright] = 1;
    return 1;
}

/* the line's fields, from its text without its end */
static int split(struct reader *r, const char *line)
{
    r->fields = 0;
    while (*line) {
        size_t length;

        line += strspn(line, " \t");
        if (!*line || *line == ';') {
            break;
        }
        length = strcspn(line, " \t");
        if (r->fields == FIELDS || length >= WORD) {
            return wrong(r, "this line is too long");
        }
        memcpy(r->field[r->fields], line, length);
        r->field[r->fields][length] = 0;
        r->rest[r->fields++] = line;
        line += length;
    }
    return 1;
}

static int begin(struct reader *r, int upright)
{
    if (!finish(r)) {
        return 0;
    }
    if (r->file->has[upright]) {
        return wrong(r, "[%s] is there twice", upright ? "upright" : "sideways");
    }
    r->upright = upright;
    r->skin = &r->file->way[upright];
    r->has_screen = r->has_pad = r->has_ink = 0;
    return 1;
}

static int read_line(struct reader *r, char names[SKIN_OUTLINES][WORD])
{
    struct skin *s = r->skin;

    if (is(r, 0, "[upright]") || is(r, 0, "[sideways]")) {
        const int line = r->line;
        const int fine = no_more(r, 1) && begin(r, is(r, 0, "[upright]"));

        r->line = line;
        return fine;
    }
    if (!s) {
        return wrong(r, "[upright] or [sideways] has to come first");
    }
    if (is(r, 0, "screen")) {
        const int w = r->upright ? PAGE_SHORT : PAGE_LONG, foot = r->upright ? PAGE_FOOT_UPRIGHT : PAGE_FOOT_SIDEWAYS;

        if (!number(r, 1, 0, PAGE_LONG, &s->screen_x) || !number(r, 2, 0, PAGE_LONG, &s->screen_y) || !number(r, 3, 3, 13, &s->zoom)) {
            return 0;
        }
        if (s->screen_x + VMU_W * s->zoom > w || s->screen_y + VMU_H * s->zoom > foot) {
            return wrong(r, "the screen is %d by %d so large, and ends outside", VMU_W * s->zoom, VMU_H * s->zoom);
        }
        r->has_screen = 1;
        return no_more(r, 4);
    }
    if (is(r, 0, "ink")) {
        r->has_ink = 1;
        return color(r, 1, &s->print) && no_more(r, 2);
    }
    if (is(r, 0, "buttons")) {
        s->glossy = is(r, 1, "shiny");
        return s->glossy || is(r, 1, "soft") ? no_more(r, 2) : wrong(r, "buttons are shiny or soft");
    }
    return is(r, 0, "outline")  ? read_outline(r, names)
           : is(r, 0, "pad")    ? read_pad(r)
           : is(r, 0, "button") ? read_button(r)
                                : read_part(r, names);
}

int skin_read(const char *text, size_t length, struct skin_file *out, char *error, size_t room)
{
    static struct reader r;
    static char names[SKIN_OUTLINES][WORD], line[512];
    size_t at = 0;

    memset(out, 0, sizeof *out);
    memset(&r, 0, sizeof r);
    r.error = error;
    r.room = room;
    r.file = out;
    *error = 0;
    if (length > SKIN_BYTES) {
        return wrong(&r, "the file is longer than %d KB", SKIN_BYTES / 1024);
    }
    if (length >= 3 && !memcmp(text, "\xef\xbb\xbf", 3)) {
        at = 3; /* an editor's mark of UTF-8 */
    }
    for (int count = 1; at < length; count++) {
        size_t n = 0;

        r.line = count;
        while (at < length && text[at] != '\n') {
            if (text[at] == 0 || n + 1 == sizeof line) {
                return wrong(&r, text[at] ? "this line is too long" : "this is no text");
            }
            line[n++] = text[at++];
        }
        at++;
        while (n && (line[n - 1] == '\r' || line[n - 1] == ' ' || line[n - 1] == '\t')) {
            n--;
        }
        line[n] = 0;
        if (!split(&r, line) || (r.fields && !read_line(&r, names))) {
            return 0;
        }
    }
    if (!finish(&r)) {
        return 0;
    }
    r.line = 0;
    return out->has[0] || out->has[1] ? 1 : wrong(&r, "the file is empty");
}
