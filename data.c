/* data.c - carrega game.bin/tex.bin gerados por tools/convert.py */
#include "data.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

GameData G;

static const uint8_t *tex_blob;
static const char *strtab;
static const uint8_t *cur, *cur_end;
static int rd_fail;

#define NULLREF 0xFFFFFFFFu

static void need(size_t n) { if ((size_t)(cur_end - cur) < n) { rd_fail = 1; } }
static uint8_t  r_u8(void)  { uint8_t v = 0; need(1); if (rd_fail) return 0; v = *cur++; return v; }
static uint16_t r_u16(void) { uint16_t v = 0; need(2); if (rd_fail) return 0; memcpy(&v, cur, 2); cur += 2; return v; }
static int16_t  r_i16(void) { return (int16_t)r_u16(); }
static uint32_t r_u32(void) { uint32_t v = 0; need(4); if (rd_fail) return 0; memcpy(&v, cur, 4); cur += 4; return v; }
static int32_t  r_i32(void) { return (int32_t)r_u32(); }
static float    r_f32(void) { float f = 0; uint32_t u = r_u32(); memcpy(&f, &u, 4); return f; }
static const char *r_str(void) { uint32_t o = r_u32(); return o == NULLREF ? NULL : strtab + o; }

static uint8_t *slurp(const char *path, size_t *size) {
    FILE *f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "data: nao abriu %s\n", path); return NULL; }
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *b = (uint8_t *)malloc((size_t)n + 1);
    if (!b) { fclose(f); fprintf(stderr, "data: sem memoria p/ %s (%ld)\n", path, n); return NULL; }
    if (fread(b, 1, (size_t)n, f) != (size_t)n) { fclose(f); free(b); fprintf(stderr, "data: leitura de %s falhou\n", path); return NULL; }
    b[n] = 0;
    fclose(f);
    *size = (size_t)n;
    return b;
}

int data_load_mem(const uint8_t *gb, size_t gsize, const uint8_t *tb, size_t tsize);
int data_load(const char *dir) {
    char path[512];
    size_t gsize = 0, tsize = 0;
    snprintf(path, sizeof path, "%s/game.bin", dir);
    uint8_t *gb = slurp(path, &gsize);
    snprintf(path, sizeof path, "%s/tex.bin", dir);
    uint8_t *tb = slurp(path, &tsize);
    if (!gb || !tb) return 1;
    return data_load_mem(gb, gsize, tb, tsize);
}

int data_load_mem(const uint8_t *gb, size_t gsize, const uint8_t *tb, size_t tsize) {
    (void)tsize;
    tex_blob = tb;
    memset(&G, 0, sizeof G);

    cur = gb; cur_end = gb + gsize; rd_fail = 0;
    if (gsize < 12 || memcmp(gb, "GMP2", 4) != 0) { fprintf(stderr, "data: magic invalido\n"); return 2; }
    cur += 4;
    uint32_t ver = r_u32();
    uint32_t strsz = r_u32();
    if (ver != 1) { fprintf(stderr, "data: versao %u\n", ver); return 2; }
    strtab = (const char *)cur;
    cur += strsz;           /* strtab fica dentro de gb (mantido vivo) */

    G.nsprites = r_i32(); G.nobjects = r_i32(); G.nrooms = r_i32();
    G.nfonts = r_i32(); G.nscripts = r_i32(); G.nsounds = r_i32();
    G.start_room = r_i32(); G.gui_w = r_i32(); G.gui_h = r_i32(); G.game_speed = r_i32();
    G.sprites = (Sprite *)calloc((size_t)G.nsprites, sizeof(Sprite));
    G.objects = (Object *)calloc((size_t)G.nobjects, sizeof(Object));
    G.rooms = (Room *)calloc((size_t)G.nrooms, sizeof(Room));
    G.fonts = (Font *)calloc((size_t)G.nfonts, sizeof(Font));
    G.scripts = (Script *)calloc((size_t)G.nscripts, sizeof(Script));
    G.sounds = (const char **)calloc((size_t)G.nsounds + 1, sizeof(char *));

    for (int i = 0; i < G.nsprites && !rd_fail; i++) {
        Sprite *s = &G.sprites[i];
        s->name = r_str();
        s->w = r_i32(); s->h = r_i32(); s->xo = r_i32(); s->yo = r_i32();
        s->bl = r_i32(); s->bt = r_i32(); s->br = r_i32(); s->bb = r_i32();
        s->nframes = r_i32();
        s->speed = r_f32(); s->speed_type = r_i32();
        s->grid_cell = r_i32(); s->grid_w = r_i32(); s->grid_h = r_i32();
        uint32_t goff = r_u32();
        s->grid = (goff == NULLREF) ? NULL : tex_blob + goff;
        s->frames = (Frame *)calloc((size_t)(s->nframes > 0 ? s->nframes : 1), sizeof(Frame));
        for (int k = 0; k < s->nframes; k++) {
            Frame *f = &s->frames[k];
            f->tx = r_i16(); f->ty = r_i16(); f->tw = r_i16(); f->th = r_i16();
            uint32_t po = r_u32(), pl = r_u32();
            f->ncol = r_u16();
            f->pix = (f->tw > 0 && po != NULLREF) ? tex_blob + po : NULL;
            f->pal = (f->tw > 0 && pl != NULLREF) ? tex_blob + pl : NULL;
            f->gfx = NULL;
        }
    }
    for (int i = 0; i < G.nobjects && !rd_fail; i++) {
        Object *o = &G.objects[i];
        o->name = r_str();
        o->sprite = r_i32(); o->mask = r_i32(); o->parent = r_i32(); o->depth = r_i32();
        o->visible = r_u8(); o->solid = r_u8(); o->persistent = r_u8();
        o->nevents = r_i32();
        o->events = (EventDef *)calloc((size_t)(o->nevents > 0 ? o->nevents : 1), sizeof(EventDef));
        for (int k = 0; k < o->nevents; k++) {
            EventDef *e = &o->events[k];
            e->type = r_i32(); e->num = r_i32(); e->coll_obj = r_i32();
            e->code = r_str(); e->src = r_str();
        }
    }
    for (int i = 0; i < G.nrooms && !rd_fail; i++) {
        Room *r = &G.rooms[i];
        r->name = r_str();
        r->w = r_i32(); r->h = r_i32(); r->speed = r_i32(); r->persistent = r_i32(); r->view_enabled = r_i32();
        r->view_x = r_i32(); r->view_y = r_i32(); r->view_w = r_i32(); r->view_h = r_i32();
        r->port_w = r_i32(); r->port_h = r_i32();
        r->ccode = r_str();
        r->nlayers = r_i32();
        r->layers = (RoomLayer *)calloc((size_t)(r->nlayers > 0 ? r->nlayers : 1), sizeof(RoomLayer));
        for (int k = 0; k < r->nlayers; k++) {
            RoomLayer *l = &r->layers[k];
            l->name = r_str(); l->depth = r_i32(); l->kind = r_i32(); l->visible = r_i32();
        }
        r->ninst = r_i32();
        r->inst = (RoomInst *)calloc((size_t)(r->ninst > 0 ? r->ninst : 1), sizeof(RoomInst));
        for (int k = 0; k < r->ninst; k++) {
            RoomInst *n = &r->inst[k];
            n->obj = r_i32();
            n->x = r_f32(); n->y = r_f32(); n->sx = r_f32(); n->sy = r_f32(); n->rot = r_f32();
            n->img_index = r_i32(); n->img_speed = r_f32(); n->blend = r_u32(); n->alpha = r_f32();
            n->layer = r_i32(); n->ccode = r_str();
        }
        r->nassets = r_i32();
        r->assets = (RoomAsset *)calloc((size_t)(r->nassets > 0 ? r->nassets : 1), sizeof(RoomAsset));
        for (int k = 0; k < r->nassets; k++) {
            RoomAsset *a = &r->assets[k];
            a->sprite = r_i32();
            a->x = r_f32(); a->y = r_f32(); a->sx = r_f32(); a->sy = r_f32(); a->rot = r_f32();
            a->img_index = r_i32(); a->img_speed = r_f32(); a->blend = r_u32(); a->alpha = r_f32(); a->layer = r_i32();
        }
        r->nbgs = r_i32();
        r->bgs = (RoomBG *)calloc((size_t)(r->nbgs > 0 ? r->nbgs : 1), sizeof(RoomBG));
        for (int k = 0; k < r->nbgs; k++) {
            RoomBG *b = &r->bgs[k];
            b->layer = r_i32(); b->sprite = r_i32(); b->colour = r_u32(); b->show_colour = r_i32();
            b->htiled = r_i32(); b->vtiled = r_i32(); b->stretch = r_i32();
            b->x = r_f32(); b->y = r_f32(); b->hspeed = r_f32(); b->vspeed = r_f32(); b->alpha = r_f32();
        }
    }
    for (int i = 0; i < G.nfonts && !rd_fail; i++) {
        Font *f = &G.fonts[i];
        f->name = r_str();
        f->size = r_i32(); f->lineh = r_i32(); f->ascender = r_i32(); f->atlas = r_i32();
        f->nglyphs = r_i32();
        f->glyphs = (Glyph *)calloc((size_t)(f->nglyphs > 0 ? f->nglyphs : 1), sizeof(Glyph));
        for (int k = 0; k < f->nglyphs; k++) {
            Glyph *g = &f->glyphs[k];
            g->ch = r_u16(); g->x = r_i16(); g->y = r_i16(); g->w = r_i16(); g->h = r_i16();
            g->shift = r_i16(); g->offset = r_i16();
        }
    }
    for (int i = 0; i < G.nscripts && !rd_fail; i++) {
        G.scripts[i].name = r_str();
        G.scripts[i].code = r_str();
    }
    for (int i = 0; i < G.nsounds && !rd_fail; i++) G.sounds[i] = r_str();
    if (rd_fail) { fprintf(stderr, "data: game.bin truncado/corrompido\n"); return 3; }
    return 0;
}

#define FIND(fn, arr, cnt) \
    int fn(const char *n) { \
        if (!n) return -1; \
        for (int i = 0; i < G.cnt; i++) if (G.arr[i].name && strcmp(G.arr[i].name, n) == 0) return i; \
        return -1; }
FIND(res_find_sprite, sprites, nsprites)
FIND(res_find_object, objects, nobjects)
FIND(res_find_room, rooms, nrooms)
FIND(res_find_font, fonts, nfonts)
FIND(res_find_script, scripts, nscripts)
int res_find_sound(const char *n) {
    if (!n) return -1;
    for (int i = 0; i < G.nsounds; i++) if (G.sounds[i] && strcmp(G.sounds[i], n) == 0) return i;
    return -1;
}
