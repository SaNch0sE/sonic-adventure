/* settings.ini: see settings_ini.h */
#include "settings_ini.h"

#include "filters.h"

#include <stdio.h>
#include <stdlib.h>
#include <strings.h>
#include <string.h>

enum { LINE_OTHER, LINE_SECTION, LINE_KEY };

#define HEADER "; Sonic Adventure (Vita) settings. The in-game menu (Select) writes this file.\n"

static int is_blank(char c)
{
    return c == ' ' || c == '\t';
}

/* what a line is: a [section] header (its name in ns..ne), a key = value
 * (name in ns..ne, value in vs..ve) or something else. comments start at ; or # */
struct parsed {
    const char *ns, *ne, *vs, *ve;
};

static int classify(const char *p, const char *end, struct parsed *r)
{
    while (p < end && is_blank(*p))
        p++;
    if (p < end && *p == '[') {
        const char *name = ++p;
        while (p < end && *p != ']' && *p != '\n' && *p != '\r')
            p++;
        if (p == end || *p != ']')
            return LINE_OTHER;
        while (name < p && is_blank(*name))
            name++;
        const char *q = p;
        while (q > name && is_blank(q[-1]))
            q--;
        r->ns = name, r->ne = q;
        return LINE_SECTION;
    }
    if (p == end || *p == '#' || *p == ';')
        return LINE_OTHER;
    const char *k = p;
    while (p < end && !is_blank(*p) && *p != '=' && *p != '\n' && *p != '\r')
        p++;
    r->ns = k, r->ne = p;
    while (p < end && is_blank(*p))
        p++;
    if (p == end || *p != '=' || r->ne == k)
        return LINE_OTHER;
    p++;
    while (p < end && is_blank(*p))
        p++;
    const char *q = p;
    while (q < end && *q != ';' && *q != '#' && *q != '\n' && *q != '\r')
        q++;
    while (q > p && is_blank(q[-1]))
        q--;
    r->vs = p, r->ve = q;
    return LINE_KEY;
}

static int name_is(const char *s, const char *e, const char *want)
{
    size_t n = strlen(want);
    return (size_t)(e - s) == n && !strncasecmp(s, want, n);
}

/* the line at p, up to its \n (or the end), and where the next begins */
static const char *line_end(const char *p, const char *end)
{
    const char *nl = memchr(p, '\n', end - p);
    return nl ? nl + 1 : end;
}

/* a UTF-8 byte order mark some editors put first: not part of any line */
static size_t bom_len(const char *buf, size_t len)
{
    return len >= 3 && !memcmp(buf, "\xEF\xBB\xBF", 3) ? 3 : 0;
}

static char *slurp(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return NULL;
    size_t cap = 1024, n = 0;
    char *buf = malloc(cap);
    while (buf) {
        size_t got = fread(buf + n, 1, cap - n, f);
        n += got;
        if (n < cap)
            break;
        char *bigger = realloc(buf, cap *= 2);
        if (!bigger)
            free(buf);
        buf = bigger;
    }
    fclose(f);
    *len = n;
    return buf;
}

/* an integer made only of digits, with an optional minus; 0 if it is not one */
static int parse_int(const char *s, const char *e, int *out)
{
    int neg = s < e && *s == '-', v = 0;
    if (neg)
        s++;
    if (s == e || e - s > 6)
        return 0;
    for (; s < e; s++) {
        if (*s < '0' || *s > '9')
            return 0;
        v = v * 10 + (*s - '0');
    }
    *out = neg ? -v : v;
    return 1;
}

/* one [graphics] key: filter, or <filter>.<row>. bad values are ignored,
 * except an unknown filter name, which means Off */
static void read_graphics(struct filter_choice *g, const struct parsed *k)
{
    if (name_is(k->ns, k->ne, "filter")) {
        g->filter = FILTER_OFF;
        for (int f = FILTER_OFF; f < FILTERS; f++)
            if (name_is(k->vs, k->ve, filter_key(f)))
                g->filter = f;
        return;
    }
    for (int f = FILTER_TRINITRON; f < FILTERS; f++) {
        size_t n = strlen(filter_key(f));
        if ((size_t)(k->ne - k->ns) <= n + 1 || strncasecmp(k->ns, filter_key(f), n) || k->ns[n] != '.')
            continue;
        for (int r = 0; r < TUNES; r++) {
            int v;
            if (!filter_has(f, r) || !name_is(k->ns + n + 1, k->ne, filter_tune_key(r)) ||
                !parse_int(k->vs, k->ve, &v))
                continue;
            if (r == TUNE_LINES ? v == 240 || v == 480 : v >= 0 && v <= 100)
                g->tune[f][r] = r == TUNE_LINES ? v : (v + 5) / 10 * 10;
        }
    }
}

/* one [controls] key: an input and the button it gives, or none. another
 * value leaves the input's default */
static void read_controls(struct controls *c, const struct parsed *k)
{
    if (name_is(k->ns, k->ne, "camera")) {
        for (int i = 0; i < CAMERAS; i++)
            if (name_is(k->vs, k->ve, control_camera_key(i)))
                c->camera = (signed char)i;
    }
    for (int i = 0; i < INPUTS; i++) {
        if (!name_is(k->ns, k->ne, control_input_key(i)))
            continue;
        for (int b = CONTROL_NONE; b < CONTROLS; b++)
            if (name_is(k->vs, k->ve, control_button_key(b)))
                c->to[i] = (signed char)b;
    }
}

/* a value's whole number, or -1 */
static int whole(const char *from, const char *to)
{
    int value = 0;

    if (from == to || to - from > 4)
        return -1;
    for (; from < to; from++) {
        if (*from < '0' || *from > '9')
            return -1;
        value = value * 10 + *from - '0';
    }
    return value;
}

/* one [hud] key. another value leaves the default */
static void read_hud(struct hud_choice *h, const struct parsed *k)
{
    const int on = name_is(k->vs, k->ve, "on"), off = name_is(k->vs, k->ve, "off");

    if (name_is(k->ns, k->ne, "vmu") && (on || off))
        h->vmu = (int16_t)on;
    else if (name_is(k->ns, k->ne, "chao_stats") && (on || off))
        h->stats = (int16_t)on;
    else if (name_is(k->ns, k->ne, "vmu_upright") && (on || off))
        h->upright = (int16_t)on;
    else if (name_is(k->ns, k->ne, "vmu_colors"))
        for (int i = 0; i < VMU_COLORS; i++)
            if (name_is(k->vs, k->ve, vmu_color_key(i)))
                h->color = (int16_t)i;
    char *skin = name_is(k->ns, k->ne, "vmu_skin") ? h->skin : name_is(k->ns, k->ne, "vmu_side_skin") ? h->side_skin : NULL;
    if (skin && k->ve > k->vs && k->ve - k->vs < VMU_SKIN_NAME) {
        memset(skin, 0, VMU_SKIN_NAME);
        memcpy(skin, k->vs, (size_t)(k->ve - k->vs));
    }
    const int number = whole(k->vs, k->ve);
    if (name_is(k->ns, k->ne, "vmu_visible") && number >= VMU_VISIBLE_LEAST && number <= 100)
        h->visible = (int16_t)number;
    else if (name_is(k->ns, k->ne, "vmu_size") && number >= VMU_ZOOM_LEAST && number <= VMU_ZOOM_MOST)
        h->zoom = (int16_t)number;
    else if (name_is(k->ns, k->ne, "vmu_x") && number >= 0 && number <= 960)
        h->x = (int16_t)number;
    else if (name_is(k->ns, k->ne, "vmu_y") && number >= 0 && number <= 544)
        h->y = (int16_t)number;
}

/* one [downloads] key: the event's file, and the voices that are on, with spaces or commas between them */
static void read_downloads(struct downloads_choice *d, const struct parsed *k)
{
    if (name_is(k->ns, k->ne, "event") && k->ve > k->vs && k->ve - k->vs < DOWNLOAD_NAME) {
        memset(d->event, 0, sizeof d->event);
        memcpy(d->event, k->vs, (size_t)(k->ve - k->vs));
    } else if (name_is(k->ns, k->ne, "voices")) {
        d->voices = 0;
        for (const char *p = k->vs; p < k->ve;) {
            const char *from = p;
            while (p < k->ve && !is_blank(*p) && *p != ',')
                p++;
            for (int i = 0; i < DOWNLOAD_VOICES; i++)
                if (name_is(from, p, download_voice_key(i)))
                    d->voices |= 1U << i;
            p += p < k->ve;
        }
    }
}

int settings_ini_load(const char *path, struct port_settings *out)
{
    out->wide = out->fast = 0;
    filter_defaults(&out->graphics);
    controls_defaults(&out->controls);
    hud_defaults(&out->hud);
    downloads_defaults(&out->downloads);
    size_t len;
    char *buf = slurp(path, &len);
    if (!buf)
        return 0;
    int sect = 0; /* 1 is [video], 2 is [graphics], 3 is [controls], 4 is [hud], 5 is [downloads] */
    for (const char *p = buf + bom_len(buf, len), *end = buf + len; p < end;) {
        const char *next = line_end(p, end);
        struct parsed r;
        int kind = classify(p, next, &r);
        if (kind == LINE_SECTION)
            sect = name_is(r.ns, r.ne, "video") ? 1 : name_is(r.ns, r.ne, "graphics") ? 2
                   : name_is(r.ns, r.ne, "controls") ? 3
                   : name_is(r.ns, r.ne, "hud") ? 4
                   : name_is(r.ns, r.ne, "downloads") ? 5 : 0;
        else if (kind == LINE_KEY && sect == 1 && name_is(r.ns, r.ne, "aspect"))
            out->wide = r.ve - r.vs == 4 && !memcmp(r.vs, "16:9", 4);
        else if (kind == LINE_KEY && sect == 1 && name_is(r.ns, r.ne, "fps"))
            out->fast = name_is(r.vs, r.ve, "60");
        else if (kind == LINE_KEY && sect == 2)
            read_graphics(&out->graphics, &r);
        else if (kind == LINE_KEY && sect == 3)
            read_controls(&out->controls, &r);
        else if (kind == LINE_KEY && sect == 4)
            read_hud(&out->hud, &r);
        else if (kind == LINE_KEY && sect == 5)
            read_downloads(&out->downloads, &r);
        p = next;
    }
    free(buf);
    if (!controls_whole(&out->controls)) /* a file edited by hand left a button with no input */
        controls_defaults(&out->controls);
    return 1;
}

/* a growing text */
struct text {
    char *p;
    size_t n, cap;
    int bad;
};

static void put(struct text *t, const char *s, size_t n)
{
    if (t->bad)
        return;
    if (t->n + n + 1 > t->cap) {
        size_t cap = t->cap ? t->cap : 256;
        while (t->n + n + 1 > cap)
            cap *= 2;
        char *bigger = realloc(t->p, cap);
        if (!bigger) {
            t->bad = 1;
            return;
        }
        t->p = bigger, t->cap = cap;
    }
    memcpy(t->p + t->n, s, n);
    t->n += n;
    t->p[t->n] = 0;
}

static void put_str(struct text *t, const char *s)
{
    put(t, s, strlen(s));
}

/* sets key to val in [sect] of the text (after its BOM): the key's last line
 * gets the new value in place; else a line ends the first such section; else
 * the section is added at the end */
static void set_key(struct text *t, const char *sect, const char *key, const char *val)
{
    struct text out = {0};
    const char *buf = t->p, *end = t->p + t->n, *target = NULL;
    int in = 0, seen = 0, done = 0;

    for (const char *p = buf; p < end;) {
        const char *next = line_end(p, end);
        struct parsed r;
        int kind = classify(p, next, &r);
        if (kind == LINE_SECTION)
            in = name_is(r.ns, r.ne, sect);
        else if (kind == LINE_KEY && in && name_is(r.ns, r.ne, key))
            target = p;
        p = next;
    }
    in = 0;
    for (const char *p = buf; p < end;) {
        const char *next = line_end(p, end);
        struct parsed r;
        int kind = classify(p, next, &r);
        if (in && !target && !done && kind == LINE_SECTION)
            put_str(&out, key), put_str(&out, " = "), put_str(&out, val), put_str(&out, "\n"), done = 1;
        if (kind == LINE_SECTION)
            in = name_is(r.ns, r.ne, sect), seen |= in;
        if (p == target) {
            put(&out, p, r.vs - p);
            put_str(&out, val);
            put(&out, r.ve, next - r.ve);
            done = 1;
        } else {
            put(&out, p, next - p);
        }
        p = next;
    }
    if (!done) {
        if (t->n && t->p[t->n - 1] != '\n')
            put(&out, "\n", 1);
        if (!in || !seen) {
            put_str(&out, "[");
            put_str(&out, sect);
            put_str(&out, "]\n");
        }
        put_str(&out, key), put_str(&out, " = "), put_str(&out, val), put_str(&out, "\n");
    }
    free(t->p);
    *t = out;
}

static void set_int(struct text *t, const char *sect, const char *key, int v)
{
    char num[16];
    snprintf(num, sizeof num, "%d", v);
    set_key(t, sect, key, num);
}

static void set_auto(struct text *t, const char *key, int given, int v)
{
    if (given)
        set_int(t, "hud", key, v);
    else
        set_key(t, "hud", key, "auto");
}

static void write_settings(struct text *t, const struct port_settings *s)
{
    char key[64];

    set_key(t, "video", "aspect", s->wide ? "16:9" : "4:3");
    set_key(t, "video", "fps", s->fast ? "60" : "30");
    set_key(t, "graphics", "filter", filter_key(s->graphics.filter));
    for (int f = FILTER_TRINITRON; f < FILTERS; f++)
        for (int r = 0; r < TUNES; r++)
            if (filter_has(f, r)) {
                snprintf(key, sizeof key, "%s.%s", filter_key(f), filter_tune_key(r));
                set_int(t, "graphics", key, s->graphics.tune[f][r]);
            }
    for (int i = 0; i < INPUTS; i++)
        set_key(t, "controls", control_input_key(i), control_button_key(s->controls.to[i]));
    set_key(t, "controls", "camera", control_camera_key(s->controls.camera));
    set_key(t, "hud", "vmu", s->hud.vmu ? "on" : "off");
    set_key(t, "hud", "vmu_colors", vmu_color_key(s->hud.color));
    set_key(t, "hud", "chao_stats", s->hud.stats ? "on" : "off");
    set_key(t, "hud", "vmu_upright", s->hud.upright ? "on" : "off");
    set_key(t, "hud", "vmu_skin", s->hud.skin);
    set_key(t, "hud", "vmu_side_skin", s->hud.side_skin);
    /* auto: as the port has them, which a later version may better */
    set_auto(t, "vmu_visible", s->hud.visible, s->hud.visible);
    set_auto(t, "vmu_size", s->hud.zoom, s->hud.zoom);
    set_auto(t, "vmu_x", s->hud.zoom, s->hud.x);
    set_auto(t, "vmu_y", s->hud.zoom, s->hud.y);
    /* a file whose player never had a download needs no lines for them */
    struct downloads_choice none;
    char on[128] = "";
    downloads_defaults(&none);
    for (int i = 0; i < DOWNLOAD_VOICES; i++)
        if (s->downloads.voices >> i & 1)
            snprintf(on + strlen(on), sizeof on - strlen(on), "%s%s", *on ? " " : "", download_voice_key(i));
    if (memcmp(&s->downloads, &none, sizeof none) || (t->p && strstr(t->p, "[downloads]"))) {
        set_key(t, "downloads", "event", s->downloads.event);
        set_key(t, "downloads", "voices", *on ? on : "off");
    }
}

int settings_ini_save(const char *path, const struct port_settings *s)
{
    size_t len = 0;
    char *buf = slurp(path, &len);
    if (!buf)
        len = 0;
    size_t bom = buf ? bom_len(buf, len) : 0;
    struct text t = {0};
    char tmp[1024];
    int ok = snprintf(tmp, sizeof tmp, "%s.tmp", path) < (int)sizeof tmp;

    if (len > bom)
        put(&t, buf + bom, len - bom);
    else
        put_str(&t, HEADER "[video]\naspect = 4:3        ; 4:3 (original) or 16:9\n");
    if (ok && !t.bad)
        write_settings(&t, s);
    ok = ok && !t.bad;
    FILE *f = ok ? fopen(tmp, "wb") : NULL;
    if (f) {
        fwrite(buf, 1, bom, f);
        fwrite(t.p, 1, t.n, f);
        ok = !ferror(f);
        ok = fclose(f) == 0 && ok;
    } else {
        ok = 0;
    }
    free(buf);
    free(t.p);
    /* the Vita's rename may refuse to replace a file */
    if (ok && rename(tmp, path) != 0 && (remove(path) != 0 || rename(tmp, path) != 0))
        ok = 0;
    if (!ok)
        remove(tmp);
    return ok;
}
