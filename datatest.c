/* datatest: valida o loader. uso: datatest [dir] [sprite frame out.rgba] */
#include "../src/data.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* dump do frame completo (w*h*4 RGBA) reconstruido a partir de pix/pal/trim */
static int dump(const char *spr, int fr, const char *out) {
    int si = res_find_sprite(spr);
    if (si < 0) { printf("sprite %s nao existe\n", spr); return 1; }
    Sprite *s = &G.sprites[si];
    uint8_t *img = (uint8_t *)calloc((size_t)s->w * s->h, 4);
    Frame *f = &s->frames[fr];
    for (int y = 0; y < f->th; y++)
        for (int x = 0; x < f->tw; x++) {
            uint8_t idx = f->pix[y * f->tw + x];
            memcpy(img + (((size_t)(y + f->ty) * s->w) + (x + f->tx)) * 4, f->pal + idx * 4, 4);
        }
    FILE *fo = fopen(out, "wb"); fwrite(img, 1, (size_t)s->w * s->h * 4, fo); fclose(fo);
    printf("dump %s frame %d (%dx%d) -> %s\n", spr, fr, s->w, s->h, out);
    return 0;
}

int main(int argc, char **argv) {
    const char *dir = argc > 1 ? argv[1] : "data";
    if (data_load(dir)) return 1;
    printf("sprites %d objetos %d rooms %d fontes %d scripts %d sons %d start_room %d gui %dx%d speed %d\n",
           G.nsprites, G.nobjects, G.nrooms, G.nfonts, G.nscripts, G.nsounds, G.start_room, G.gui_w, G.gui_h, G.game_speed);
    if (argc >= 5) return dump(argv[2], atoi(argv[3]), argv[4]);

    int si = res_find_sprite("spr_player_die");
    if (si >= 0) {
        Sprite *s = &G.sprites[si];
        printf("spr_player_die: %dx%d org(%d,%d) bbox(%d,%d,%d,%d) frames %d speed %.1f type %d\n",
               s->w, s->h, s->xo, s->yo, s->bl, s->bt, s->br, s->bb, s->nframes, s->speed, s->speed_type);
        for (int k = 0; k < s->nframes; k++)
            printf("   frame %d: trim (%d,%d %dx%d) ncol %d\n", k, s->frames[k].tx, s->frames[k].ty, s->frames[k].tw, s->frames[k].th, s->frames[k].ncol);
    }
    int oi = res_find_object("obj_bullet01");
    if (oi >= 0) {
        Object *o = &G.objects[oi];
        printf("obj_bullet01: sprite %s parent %s depth %d vis %d solid %d pers %d eventos %d\n",
               o->sprite >= 0 ? G.sprites[o->sprite].name : "-", o->parent >= 0 ? G.objects[o->parent].name : "-",
               o->depth, o->visible, o->solid, o->persistent, o->nevents);
        for (int k = 0; k < o->nevents; k++)
            printf("   ev type %d num %d coll %s src %s codelen %zu\n", o->events[k].type, o->events[k].num,
                   o->events[k].coll_obj >= 0 ? G.objects[o->events[k].coll_obj].name : "-", o->events[k].src, strlen(o->events[k].code));
    }
    int ri = res_find_room("rm_stage_01");
    if (ri >= 0) {
        Room *r = &G.rooms[ri];
        printf("rm_stage_01: %dx%d views %d view(%d,%d,%d,%d) port(%d,%d) inst %d assets %d bgs %d layers %d\n",
               r->w, r->h, r->view_enabled, r->view_x, r->view_y, r->view_w, r->view_h, r->port_w, r->port_h, r->ninst, r->nassets, r->nbgs, r->nlayers);
        for (int k = 0; k < r->nlayers; k++) printf("   layer %d %s depth %d kind %d\n", k, r->layers[k].name, r->layers[k].depth, r->layers[k].kind);
        for (int k = 0; k < r->ninst && k < 5; k++)
            printf("   inst %s (%.0f,%.0f) layer %s\n", G.objects[r->inst[k].obj].name, r->inst[k].x, r->inst[k].y, r->layers[r->inst[k].layer].name);
    }
    int li = res_find_sprite("spr_layout");
    if (li >= 0) {
        Sprite *s = &G.sprites[li];
        printf("spr_layout: frames %d grid cell %d %dx%d\n", s->nframes, s->grid_cell, s->grid_w, s->grid_h);
        for (int r = 0; r < s->grid_h; r++) {
            for (int c = 0; c < s->grid_w; c++) {
                const uint8_t *p = s->grid + ((size_t)r * s->grid_w + c) * 4;
                printf(p[3] ? "%02x%02x%02x " : "...... ", p[0], p[1], p[2]);
            }
            printf("\n");
        }
    }
    int fi = res_find_font("fnt_comic");
    if (fi >= 0) printf("fnt_comic: size %d lineh %d asc %d glyphs %d atlas %s\n", G.fonts[fi].size, G.fonts[fi].lineh, G.fonts[fi].ascender, G.fonts[fi].nglyphs, G.sprites[G.fonts[fi].atlas].name);
    int sc = res_find_script("scr_itens");
    printf("script scr_itens idx %d len %zu; sound idx %d; room[start]=%s\n", sc, sc >= 0 ? strlen(G.scripts[sc].code) : 0, res_find_sound("mus_boss"), G.rooms[G.start_room].name);
    return 0;
}
