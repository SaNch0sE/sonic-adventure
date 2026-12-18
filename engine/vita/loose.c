#include "loose.h"

#include <math.h>
#include <string.h>

/* m, a 3 by 4 matrix by rows, times p */
static void placed(const float *m, const float *p, float out[3])
{
    for (int j = 0; j < 3; j++) {
        out[j] = m[j * 4] * p[0] + m[j * 4 + 1] * p[1] + m[j * 4 + 2] * p[2] + m[j * 4 + 3];
    }
}

/* a pixel at depth z */
static void on_screen(float x, float y, float z, float out[3])
{
    out[0] = (x / 320.0F - 1.0F) * z;
    out[1] = (1.0F - y / 240.0F) * z;
    out[2] = z;
}

/* a point of the view's space */
static void in_view(const sa_view *v, const float p[3], float out[3])
{
    out[0] = (v->focal[0] * p[0] + v->center[0] * p[2]) / 320.0F - p[2];
    out[1] = p[2] - (v->focal[1] * p[1] + v->center[1] * p[2]) / 240.0F;
    out[2] = p[2];
}

uint32_t loose_sprite(const sa_sprite *s, const sa_view *v, struct loose_vertex out[6], float *depth)
{
    static const uint8_t order[6] = {0, 1, 2, 2, 1, 3};
    const float *w = s->object_to_world;
    int across = (s->flags & SA_SPRITE_HFLIP) != 0, down = (s->flags & SA_SPRITE_VFLIP) != 0;
    int screen = (s->flags & SA_SPRITE_SCREEN) != 0, facing = !screen && s->flags & SA_SPRITE_SCALE;
    float sine = 0.0F, cosine = 1.0F, world[3], view[3], z;
    struct loose_vertex quad[4];

    if (s->flags & SA_SPRITE_ANGLE) {
        sine = sinf(s->angle);
        cosine = cosf(s->angle);
    }
    placed(w, s->at, world);
    placed(v->world_to_view, world, view);
    z = screen ? (1.0F > -s->bias ? 1.0F : -s->bias) : view[2];
    if (facing) {
        z += s->bias;
        if (!(z >= v->near_z) || (v->far_z > 0.0F && z > v->far_z)) {
            return 0;
        }
    }
    for (int k = 0; k < 4; k++) {
        float cx = s->corner[k >> 1][0] * s->scale[0], cy = s->corner[k & 1][1] * s->scale[1];
        float rx = cx * cosine - cy * sine, ry = cx * sine + cy * cosine;

        if (screen) {
            float x = s->at[0] + rx, y = s->at[1] + ry;

            on_screen(w[0] * x + w[1] * y + w[3], w[4] * x + w[5] * y + w[7], z, quad[k].at);
        } else if (facing) {
            on_screen(v->focal[0] * (view[0] + rx) / view[2] + v->center[0], v->focal[1] * (view[1] + ry) / view[2] + v->center[1],
                      z, quad[k].at);
        } else {
            const float p[3] = {s->at[0] + rx, s->at[1] + ry, s->at[2]};
            float there[3], seen[3];

            placed(w, p, there);
            placed(v->world_to_view, there, seen);
            in_view(v, seen, quad[k].at);
        }
        quad[k].uv[0] = s->uv[(k >> 1) ^ across][0];
        quad[k].uv[1] = s->uv[(k & 1) ^ down][1];
        quad[k].base = s->flags & SA_SPRITE_COLOR ? s->color : 0xffffffffU;
        quad[k].offset = 0;
    }
    for (int i = 0; i < 6; i++) {
        out[i] = quad[order[i]];
    }
    *depth = z;
    return 6;
}

uint32_t loose_room(const sa_triangles *t)
{
    return t->count * (t->form == SA_TRIANGLES_LINES ? 6U : 3U);
}

/* njDrawLine3D's lines: LINE_SIDE pixels to one side and twice that to the other */
#define LINE_SIDE 0.525F
static uint32_t lines(const sa_triangles *t, const sa_point *points, const sa_view *v, struct loose_vertex *out, float *zs)
{
    static const uint8_t order[6] = {0, 1, 2, 1, 2, 3};
    uint32_t made = 0;

    for (uint32_t i = 0; i < t->count; i++) {
        const sa_point *end = &points[2 * i];
        float view[2][3], uv[2][2], x[2], y[2], dx, dy, length;
        struct loose_vertex strip[4];

        for (int k = 0; k < 2; k++) {
            float world[3];

            placed(t->object_to_world, end[k].at, world);
            placed(v->world_to_view, world, view[k]);
            uv[k][0] = end[k].uv[0];
            uv[k][1] = end[k].uv[1];
        }
        if (view[0][2] < v->near_z && view[1][2] < v->near_z) {
            continue;
        }
        for (int k = 0; k < 2; k++) {
            if (view[k][2] < v->near_z) {
                const float *kept = view[1 - k];
                float f = (v->near_z - kept[2]) / (view[k][2] - kept[2]);

                for (int j = 0; j < 3; j++) {
                    view[k][j] = kept[j] + (view[k][j] - kept[j]) * f;
                }
                for (int j = 0; j < 2; j++) {
                    uv[k][j] = uv[1 - k][j] + (uv[k][j] - uv[1 - k][j]) * f;
                }
            }
        }
        for (int k = 0; k < 2; k++) {
            x[k] = v->focal[0] * view[k][0] / view[k][2] + v->center[0];
            y[k] = v->focal[1] * view[k][1] / view[k][2] + v->center[1];
        }
        dx = x[0] - x[1];
        dy = y[0] - y[1];
        length = sqrtf(dx * dx + dy * dy);
        if (!(length > 0.0F)) {
            continue;
        }
        for (int c = 0; c < 4; c++) {
            int k = c & 1;
            float reach = (c < 2 ? -LINE_SIDE : 2.0F * LINE_SIDE) / length;

            on_screen(x[k] + dy * reach, y[k] - dx * reach, view[k][2], strip[c].at);
            strip[c].uv[0] = uv[k][0];
            strip[c].uv[1] = uv[k][1];
            strip[c].base = end[k].color;
            strip[c].offset = 0;
        }
        for (int c = 0; c < 6; c++) {
            out[made * 3 + (uint32_t)c] = strip[order[c]];
        }
        zs[made] = zs[made + 1] = (view[0][2] + view[1][2]) / 2.0F;
        made += 2;
    }
    return made * 3;
}

uint32_t loose_triangles(const sa_triangles *t, const sa_point *points, const sa_view *v, struct loose_vertex *out, float *zs)
{
    if (t->form == SA_TRIANGLES_LINES) {
        return lines(t, points, v, out, zs);
    }
    for (uint32_t i = 0; i < t->count; i++) {
        uint32_t first = t->form == SA_TRIANGLES_LIST ? 3 * i : t->form == SA_TRIANGLES_FAN ? 2 * i : i;

        zs[i] = 0.0F;
        for (uint32_t k = 0; k < 3; k++, out++) {
            const sa_point *p = &points[t->form == SA_TRIANGLES_FAN && k == 0 ? 0 : first + k];

            if (t->flags & SA_TRIANGLES_SCREEN) {
                /* the GPU keeps no depth past 1, which the Dreamcast's 1/z passes where a 2D draw lies nearer than 1, as
                 * the title's logo does at 0.6. so the strip lies at 1 at the nearest, as a sprite of the screen's
                 * own, and the sort still takes its own depth */
                on_screen(p->at[0], p->at[1], p->at[2] > 1.0F ? p->at[2] : 1.0F, out->at);
                zs[i] += p->at[2] / 3.0F;
            } else {
                float world[3], view[3];

                placed(t->object_to_world, p->at, world);
                placed(v->world_to_view, world, view);
                in_view(v, view, out->at);
                zs[i] += out->at[2] / 3.0F;
            }
            out->uv[0] = p->uv[0];
            out->uv[1] = p->uv[1];
            out->base = p->color;
            out->offset = 0;
        }
    }
    return t->count * 3U;
}

/* ---- the full drawer's lights: ninja.cpp's ninja_lit ---- */
static float power(float value, uint32_t step)
{
    static const float powers[17] = {0.0F, 0.5F, 1.0F, 1.5F, 2.0F, 3.0F, 4.0F, 6.0F, 8.0F,
                                     12.0F, 16.0F, 24.0F, 32.0F, 48.0F, 64.0F, 96.0F, 128.0F};

    return powf(value, powers[step < 16 ? step : 16]);
}

static uint32_t packed(float a, float r, float g, float b)
{
    const float in[4] = {a, r, g, b};
    uint32_t out = 0;

    for (int i = 0; i < 4; i++) {
        float held = in[i] > 0.0F ? (in[i] < 1.0F ? in[i] : 1.0F) : 0.0F;

        out = out << 8 | (uint32_t)(held * 255.0F);
    }
    return out;
}

static void lit(const sa_lights *lights, const sa_cap_material *m, const float p[3], const float n[3],
                struct loose_vertex *out)
{
    float mat[4], spc[3], diffuse[4] = {0}, specular[3] = {0};

    for (int k = 0; k < 4; k++) {
        mat[k] = (float)(m->diffuse >> (24 - 8 * k) & 0xff) / 255.0F;
    }
    for (int k = 0; k < 3; k++) {
        spc[k] = (float)(m->specular >> (16 - 8 * k) & 0xff) / 255.0F;
    }
    for (uint32_t i = 0; i < lights->count && i < SA_LIGHTS; i++) {
        const sa_light *l = &lights->light[i];
        float dot = n[0] * l->direction[0] + n[1] * l->direction[1] + n[2] * l->direction[2];
        float square = dot * dot, share = 1.0F;

        if (l->type & SA_LIGHT_AMBIENT) {
            for (int k = 0; k < 3; k++) {
                diffuse[k + 1] += mat[k + 1] * l->ambient[k];
            }
        }
        if (l->type & SA_LIGHT_POINT) {
            float d[3] = {l->point[0] - p[0], l->point[1] - p[1], l->point[2] - p[2]};
            float toward = n[0] * d[0] + n[1] * d[1] + n[2] * d[2];

            square = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
            if (l->far > square && toward > 0.0F) {
                share = toward / sqrtf(square);
                if (square > l->near) {
                    share *= l->near / square;
                }
                for (int k = 0; k < 3; k++) {
                    diffuse[k + 1] += share * mat[k + 1] * l->diffuse[k];
                }
            }
            continue;
        }
        if (!(l->type & (SA_LIGHT_DIRECTION | SA_LIGHT_DIRECTION_SPECULAR)) || !(dot < 0.0F)) {
            continue;
        }
        for (int k = 0; k < 3; k++) {
            diffuse[k + 1] += -dot * mat[k + 1] * l->diffuse[k];
        }
        if (!(l->type & SA_LIGHT_DIRECTION_SPECULAR) || !(square > l->outer)) {
            continue;
        }
        if (l->inner > square) {
            float edge = power(l->inner, m->exponent);

            share = isnormal(edge) ? power(square, m->exponent) / edge : power(square / l->inner, m->exponent);
        }
        for (int k = 0; k < 3; k++) {
            specular[k] += share * spc[k] * l->specular[k + 1];
        }
        diffuse[0] += share * l->specular[0];
    }
    diffuse[0] += mat[0];
    if (m->flags & SA_MAT_TEXTURE) {
        out->base = packed(diffuse[0], diffuse[1], diffuse[2], diffuse[3]);
        out->offset = packed(0.0F, specular[0], specular[1], specular[2]);
        return;
    }
    out->base = packed(diffuse[0], diffuse[1] + specular[0], diffuse[2] + specular[1], diffuse[3] + specular[2]);
    out->offset = 0;
}

void loose_lit(const sa_draw *d, const struct scene_vertex *vertices, const uint16_t *indices, uint32_t count,
               const sa_cap_material *m, const sa_lights *lights, const sa_view *v, struct loose_vertex *out)
{
    const float *w = d->object_to_world, *look = v->world_to_view;

    for (uint32_t i = 0; i < count; i++, out++) {
        const struct scene_vertex *from = &vertices[indices[i]];
        float world[3], view[3], n[3];

        placed(w, from->at, world);
        placed(look, world, view);
        in_view(v, view, out->at);
        for (int j = 0; j < 3; j++) {
            n[j] = w[j * 4] * from->normal[0] + w[j * 4 + 1] * from->normal[1] + w[j * 4 + 2] * from->normal[2];
        }
        if (!lights || m->flags & SA_MAT_UNLIT) {
            out->base = m->diffuse;
            out->offset = 0;
        } else {
            lit(lights, m, world, n, out);
        }
        if (m->flags & SA_MAT_ENV) {
            out->uv[0] = (look[0] * n[0] + look[1] * n[1] + look[2] * n[2]) * 0.5F + 0.5F;
            out->uv[1] = (look[4] * n[0] + look[5] * n[1] + look[6] * n[2]) * 0.5F + 0.5F;
        } else {
            out->uv[0] = (float)from->uv[0] / 255.0F;
            out->uv[1] = (float)from->uv[1] / 255.0F;
        }
    }
}
