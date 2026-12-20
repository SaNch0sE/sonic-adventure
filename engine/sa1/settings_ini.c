/* settings.ini: see settings_ini.h */
#include "settings_ini.h"

#include <stdio.h>
#include <stdlib.h>
#include <strings.h>
#include <string.h>

enum { LINE_OTHER, LINE_VIDEO, LINE_SECTION, LINE_ASPECT };

#define HEADER "; Sonic Adventure (Vita) settings. The in-game menu (Select) writes this file.\n"

static int is_blank(char c)
{
    return c == ' ' || c == '\t';
}

/* what a line is: a [video] header, another header, the aspect key (with
 * where its value lies in the line), or something else. comments start at ; or # */
static int classify(const char *p, const char *end, const char **vs, const char **ve)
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
        return q - name == 5 && !strncasecmp(name, "video", 5) ? LINE_VIDEO : LINE_SECTION;
    }
    if (p < end && *p == '#')
        return LINE_OTHER;
    if (end - p < 6 || strncasecmp(p, "aspect", 6))
        return LINE_OTHER;
    p += 6;
    while (p < end && is_blank(*p))
        p++;
    if (p == end || *p != '=')
        return LINE_OTHER;
    p++;
    while (p < end && is_blank(*p))
        p++;
    const char *q = p;
    while (q < end && *q != ';' && *q != '#' && *q != '\n' && *q != '\r')
        q++;
    while (q > p && is_blank(q[-1]))
        q--;
    *vs = p;
    *ve = q;
    return LINE_ASPECT;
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

/* the start of the last aspect line inside [video], or NULL */
static const char *last_aspect(const char *buf, size_t len)
{
    const char *last = NULL;
    int in_video = 0;
    for (const char *p = buf, *end = buf + len; p < end;) {
        const char *next = line_end(p, end), *vs, *ve;
        int kind = classify(p, next, &vs, &ve);
        if (kind == LINE_VIDEO || kind == LINE_SECTION)
            in_video = kind == LINE_VIDEO;
        else if (kind == LINE_ASPECT && in_video)
            last = p;
        p = next;
    }
    return last;
}

int settings_ini_load(const char *path, struct port_settings *out)
{
    out->wide = 0;
    size_t len;
    char *buf = slurp(path, &len);
    if (!buf)
        return 0;
    int in_video = 0;
    for (const char *p = buf + bom_len(buf, len), *end = buf + len; p < end;) {
        const char *next = line_end(p, end), *vs = NULL, *ve = NULL;
        int kind = classify(p, next, &vs, &ve);
        if (kind == LINE_VIDEO || kind == LINE_SECTION)
            in_video = kind == LINE_VIDEO;
        else if (kind == LINE_ASPECT && in_video)
            out->wide = ve - vs == 4 && !memcmp(vs, "16:9", 4);
        p = next;
    }
    free(buf);
    return 1;
}

static void put_aspect(FILE *f, const struct port_settings *s)
{
    fputs(s->wide ? "aspect = 16:9\n" : "aspect = 4:3\n", f);
}

/* a new file's line, with the note on its values */
static void put_new_aspect(FILE *f, const struct port_settings *s)
{
    fputs(s->wide ? "aspect = 16:9" : "aspect = 4:3", f);
    fputs("        ; 4:3 (original) or 16:9\n", f);
}

static int write_file(FILE *f, const char *buf, size_t len, const struct port_settings *s)
{
    int in_video = 0, done = 0;
    size_t bom = bom_len(buf, len);

    fwrite(buf, 1, bom, f);
    buf += bom, len -= bom;
    const char *target = last_aspect(buf, len);
    for (const char *p = buf, *end = buf + len; p < end;) {
        const char *next = line_end(p, end), *vs = NULL, *ve = NULL;
        int kind = classify(p, next, &vs, &ve);
        if (in_video && !target && !done && kind == LINE_SECTION)
            put_aspect(f, s), done = 1;
        if (kind == LINE_VIDEO || kind == LINE_SECTION)
            in_video = kind == LINE_VIDEO;
        if (p == target) {
            fwrite(p, 1, vs - p, f);
            fputs(s->wide ? "16:9" : "4:3", f);
            fwrite(ve, 1, next - ve, f);
            done = 1;
        } else {
            fwrite(p, 1, next - p, f);
            if (next == end && next[-1] != '\n' && (kind == LINE_VIDEO || in_video))
                fputc('\n', f);
        }
        p = next;
    }
    if (!done) {
        if (len && buf[len - 1] != '\n')
            fputc('\n', f);
        if (!in_video)
            fputs("[video]\n", f);
        put_aspect(f, s);
    }
    return !ferror(f);
}

int settings_ini_save(const char *path, const struct port_settings *s)
{
    size_t len = 0;
    char *buf = slurp(path, &len);
    if (!buf)
        buf = malloc(1), len = 0;
    if (!buf)
        return 0;
    char tmp[1024];
    if (snprintf(tmp, sizeof tmp, "%s.tmp", path) >= (int)sizeof tmp) {
        free(buf);
        return 0;
    }
    FILE *f = fopen(tmp, "wb");
    if (!f) {
        free(buf);
        return 0;
    }
    int ok = 1;
    if (!len)
        fputs(HEADER "[video]\n", f), put_new_aspect(f, s);
    else
        ok = write_file(f, buf, len, s);
    free(buf);
    ok = fclose(f) == 0 && ok;
    /* the Vita's rename may refuse to replace a file */
    if (ok && rename(tmp, path) != 0 && (remove(path) != 0 || rename(tmp, path) != 0))
        ok = 0;
    if (!ok)
        remove(tmp);
    return ok;
}
