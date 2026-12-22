[ -f fix5.py ] || { echo 'ERRO: falta o arquivo fix5.py na raiz do repositorio'; exit 1; }
mkdir -p src data iso tools
[ -f SYSTEM.CNF ] && mv SYSTEM.CNF iso/
[ -f game.bin ] && mv game.bin data/
[ -f tex.bin ] && mv tex.bin data/
[ -f convert.py ] && mv convert.py tools/
[ -f datatest.c ] && mv datatest.c tools/
for f in *.c *.h embed.S Makefile.linux; do [ -f "$f" ] && mv "$f" src/; done
true
sed -i -e 's|^EE_INCS += .*|EE_INCS += -Isrc -I$(PS2DEV)/gsKit/include -I$(PS2SDK)/ports/include|' -e 's|^EE_LDFLAGS += .*|EE_LDFLAGS += -L$(PS2DEV)/gsKit/lib -L$(PS2SDK)/ports/lib|' -e 's|^EE_LIBS += .*|EE_LIBS += -lgskit -ldmakit -lpad -lpatches -lm -lc -lkernel|' Makefile
grep -q 'fno-strict-aliasing' Makefile || sed -i 's|-DPS2_BUILD|-DPS2_BUILD -fno-strict-aliasing|' Makefile
grep -q 'memalign(size_t' src/main_ps2.c || sed -i 's|^extern void \*_gp;|&\nextern void *memalign(size_t alignment, size_t size);|' src/main_ps2.c
sed -i -e 's|if (outline) gsKit_prim_line(gs, pxp, pyp, px, py, 1, co);|if (outline) { gsKit_prim_line(gs, pxp, pyp, px, py, 1, co); }|' -e 's|else gsKit_prim_triangle_gouraud(gs, cx, cy, pxp, pyp, px, py, 1, ci, co, co);|else { gsKit_prim_triangle_gouraud(gs, cx, cy, pxp, pyp, px, py, 1, ci, co, co); }|' src/gfx_ps2.c
cat > fix_boot.py <<'PY'
import re
p='src/main_ps2.c'; s=open(p).read()
if '#include <stdlib.h>' not in s:
    s=s.replace('#include <malloc.h>','#include <malloc.h>\n#include <stdlib.h>',1)
s=s.replace('#define STACK_SIZE (512 * 1024)','#define STACK_SIZE (2 * 1024 * 1024)')
a=s.find('static void stage(')
if a < 0: a=s.index('static void game_thread')
b=s.index('int main(')
new='''static void stage(int n, uint32_t bg) {
    for (int k = 0; k < 2; k++) {
        gfx_frame_begin(bg);
        for (int i = 0; i < n; i++) gfx_rect(60.0f + i * 110.0f, 330.0f, 140.0f + i * 110.0f, 440.0f, 0xFFFFFF, 1.0f, 0);
        gfx_frame_end();
    }
}
static void on_exit_screen(void) { for (;;) stage(1, 0x0000C0); }   /* tela vermelha = erro fatal */
static inline uint32_t cpu_count(void) { uint32_t c; __asm__ volatile("mfc0 %0, $9" : "=r"(c)); return c; }

static void game_thread(void *arg) {
    (void)arg;
    gfx_init();
    stage(1, 0x500000);
    atexit(on_exit_screen);
    engine_init(NULL, game_bin_start, (size_t)(game_bin_end - game_bin_start), tex_bin_start, (size_t)(tex_bin_end - tex_bin_start));
    engine_start();
    pad_setup();
    uint32_t last = cpu_count(); float owed = 1.0f; int first = 1;
    for (;;) {   /* o jogo anda em tempo real: se um quadro demora, roda passos extras sem desenhar */
        poll_pad();
        int n = (int)(owed + 0.5f); if (n < 1) n = 1; if (n > 3) n = 3;
        owed -= (float)n;
        int quit = 0;
        for (int i = 0; i < n - 1; i++) if (!engine_frame(0)) quit = 1;
        if (quit || !engine_frame(1)) break;
        uint32_t now = cpu_count();
        owed += (float)(now - last) / (294912.0f * 16.6667f);
        last = now;
        if (first) { owed = 1.0f; first = 0; }
        if (owed > 4.0f) owed = 4.0f;
    }
    SleepThread();
}

'''
s=s[:a]+new+s[b:]
open(p,'w').write(s)
p='src/gfx_ps2.c'; s=open(p).read()
if 'vram_base' not in s:
    s=s.replace('static uint32_t fog_col;','static uint32_t fog_col;\nstatic u32 vram_base;',1)
    s=s.replace('    gsKit_mode_switch(gs, GS_ONESHOT);\n','    gsKit_mode_switch(gs, GS_ONESHOT);\n    vram_base = gs->CurrentPointer;\n',1)
    s=s.replace('    gsKit_vram_clear(gs);\n    vram_gen++;','    gs->CurrentPointer = vram_base;\n    vram_gen++;',1)
    open(p,'w').write(s)
p='src/gfx_ps2.c'; s=open(p).read()
if 'gs = gsKit_init_global();\n    dmaKit_init' not in s:
    old="    dmaKit_init(D_CTRL_RELE_OFF, D_CTRL_MFD_OFF, D_CTRL_STS_UNSPEC, D_CTRL_STD_OFF, D_CTRL_RCYC_8, 1 << DMA_CHANNEL_GIF);\n    dmaKit_chan_init(DMA_CHANNEL_GIF);\n    gs = gsKit_init_global();\n"
    new="    gs = gsKit_init_global();\n    dmaKit_init(D_CTRL_RELE_OFF, D_CTRL_MFD_OFF, D_CTRL_STS_UNSPEC, D_CTRL_STD_OFF, D_CTRL_RCYC_8, 1 << DMA_CHANNEL_GIF);\n    dmaKit_chan_init(DMA_CHANNEL_GIF);\n"
    s=s.replace(old,new,1)
    s=s.replace('(clear >> 16) & 255, 0, 0)','(clear >> 16) & 255, 0x80, 0)',1)
    open(p,'w').write(s)

p='src/engine.c'; s=open(p).read()
if 'pc_init' not in s:
    a=s.index('static int overlap_inst('); b=s.index('static Inst *scratch_buf')
    new='''typedef struct { const uint8_t *m, *bm; int stride, w, h, bw; real ix, iy, ixs, iys, xo, yo; } PC;
static int pc_init(PC *c, Inst *in, real ix, real iy) {
    int si = inst_mask_sprite(in); Sprite *sp = &G.sprites[si];
    if (in->xscale == 0 || in->yscale == 0 || sp->nframes <= 0) return 0;
    int fr = (int)floorf(in->image_index) % sp->nframes; if (fr < 0) fr += sp->nframes;
    c->m = prec_frame_mask(si, fr); c->stride = (sp->w + 7) / 8; c->w = sp->w; c->h = sp->h;
    c->bm = c->m + (size_t)c->stride * c->h + 1; c->bw = (c->w + 7) >> 3;
    c->ix = ix; c->iy = iy; c->ixs = 1.0f / in->xscale; c->iys = 1.0f / in->yscale; c->xo = (real)sp->xo; c->yo = (real)sp->yo;
    return 1;
}
static inline int pc_solid(const PC *c, real wx, real wy) {
    real fu = (wx - c->ix) * c->ixs + c->xo, fv = (wy - c->iy) * c->iys + c->yo;
    if (fu < 0 || fv < 0) return 0;
    int u = (int)fu, v = (int)fv;
    if (u >= c->w || v >= c->h) return 0;
    return (c->m[v * c->stride + (u >> 3)] >> (u & 7)) & 1;
}
static int pc_any(const PC *c, real l, real t, real r, real b) {   /* ha algum bloco 8x8 nao vazio nesta area? */
    real u0 = (l - c->ix) * c->ixs + c->xo, u1 = (r - c->ix) * c->ixs + c->xo;
    real v0 = (t - c->iy) * c->iys + c->yo, v1 = (b - c->iy) * c->iys + c->yo;
    if (u0 > u1) { real q = u0; u0 = u1; u1 = q; }
    if (v0 > v1) { real q = v0; v0 = v1; v1 = q; }
    int iu0 = (int)floorf(u0), iu1 = (int)floorf(u1), iv0 = (int)floorf(v0), iv1 = (int)floorf(v1);
    if (iu1 < 0 || iv1 < 0 || iu0 >= c->w || iv0 >= c->h) return 0;
    if (iu0 < 0) iu0 = 0;
    if (iv0 < 0) iv0 = 0;
    if (iu1 >= c->w) iu1 = c->w - 1;
    if (iv1 >= c->h) iv1 = c->h - 1;
    for (int by = iv0 >> 3; by <= (iv1 >> 3); by++) for (int bx = iu0 >> 3; bx <= (iu1 >> 3); bx++) if (c->bm[by * c->bw + bx]) return 1;
    return 0;
}
static int overlap_inst(Inst *a, real ax, real ay, Inst *b) {
    real l1, t1, r1, b1, l2, t2, r2, b2;
    if (!inst_bbox_at(a, ax, ay, &l1, &t1, &r1, &b1)) return 0;
    if (!inst_bbox_at(b, b->x, b->y, &l2, &t2, &r2, &b2)) return 0;
    if (!(l1 < r2 && r1 > l2 && t1 < b2 && b1 > t2)) return 0;
    int pa = is_prec(a), pb = is_prec(b);
    if (!pa && !pb) return 1;
    PC ca, cb;
    if (pa && !pc_init(&ca, a, ax, ay)) return 0;
    if (pb && !pc_init(&cb, b, b->x, b->y)) return 0;
    real l = l1 > l2 ? l1 : l2, r = r1 < r2 ? r1 : r2, t = t1 > t2 ? t1 : t2, bt = b1 < b2 ? b1 : b2;
    if (pa && !pc_any(&ca, l, t, r, bt)) return 0;
    if (pb && !pc_any(&cb, l, t, r, bt)) return 0;
    for (real y = floorf(t) + 0.5f; y < bt; y += 1.0f) for (real x = floorf(l) + 0.5f; x < r; x += 1.0f) {
        if (x < l || y < t) continue;
        if (pa && !pc_solid(&ca, x, y)) continue;
        if (pb && !pc_solid(&cb, x, y)) continue;
        return 1;
    }
    return 0;
}
'''
    s=s[:a]+new+s[b:]
    old2="""        int stride = (sp->w + 7) / 8;
        uint8_t *m = (uint8_t *)calloc((size_t)stride * sp->h + 1, 1);
        Frame *f = &sp->frames[fr];
        if (f->tw > 0 && f->pix) for (int y = 0; y < f->th; y++) for (int x = 0; x < f->tw; x++) {
            if (f->pal[f->pix[y * f->tw + x] * 4 + 3] > 0) { int px = x + f->tx, py = y + f->ty; m[py * stride + (px >> 3)] |= (uint8_t)(1 << (px & 7)); }
        }"""
    new2="""        int stride = (sp->w + 7) / 8; int bw = (sp->w + 7) >> 3, bh = (sp->h + 7) >> 3;
        uint8_t *m = (uint8_t *)calloc((size_t)stride * sp->h + 1 + (size_t)bw * bh, 1);
        uint8_t *bm = m + (size_t)stride * sp->h + 1;
        Frame *f = &sp->frames[fr];
        if (f->tw > 0 && f->pix) for (int y = 0; y < f->th; y++) for (int x = 0; x < f->tw; x++) {
            if (f->pal[f->pix[y * f->tw + x] * 4 + 3] > 0) { int px = x + f->tx, py = y + f->ty; m[py * stride + (px >> 3)] |= (uint8_t)(1 << (px & 7)); bm[(py >> 3) * bw + (px >> 3)] = 1; }
        }"""
    assert old2 in s; s=s.replace(old2,new2,1)
    open(p,'w').write(s)
p='src/gfx_ps2.c'; s=open(p).read()
old='float c = cosf(rot * 3.14159265f / 180.0f), s = sinf(rot * 3.14159265f / 180.0f);'
if old in s:
    s=s.replace(old,'float c = 1.0f, s = 0.0f;\n    if (rot != 0.0f) { c = cosf(rot * 3.14159265f / 180.0f); s = sinf(rot * 3.14159265f / 180.0f); }',1)
    open(p,'w').write(s)
PY
python3 fix_boot.py
cat > fix2.py <<'PY2'
p='src/engine.c'; s=open(p).read()
if 'g_prof_logic' not in s:
    s=s.replace('#define DECAL_MAX 400','#define DECAL_MAX 160')
    old="""        if (seg_rect(x1, y1, x2, y2, l, t, r, b)) return o;
    }
    return NULL;
}
Inst *coll_circle"""
    new="""        if (!seg_rect(x1, y1, x2, y2, l, t, r, b)) continue;
        if (!is_prec(o)) return o;
        { real dx = x2 - x1, dy = y2 - y1; real len = sqrtf(dx * dx + dy * dy); int steps = (int)(len / 2) + 1;
          for (int k = 0; k <= steps; k++) { real px = x1 + dx * k / steps, py = y1 + dy * k / steps;
              if (px >= l && px < r && py >= t && py < b && prec_solid(o, o->x, o->y, px, py)) return o; } }
    }
    return NULL;
}
Inst *coll_circle"""
    assert old in s; s=s.replace(old,new,1)
    old="static int cmp_draw(const void *a, const void *b);\ntypedef struct Drawable"
    new="""#ifdef PS2_BUILD
static inline uint32_t pcnt(void) { uint32_t c; __asm__ volatile("mfc0 %0, $9" : "=r"(c)); return c; }
#else
static inline uint32_t pcnt(void) { return 0; }
#endif
uint32_t g_prof_logic, g_prof_draw, g_prof_t1;
static int wall_idx = -2, wallb_idx = -2, floor_idx = -2;
static int is_floorobj(Inst *in) {
    if (floor_idx == -2) floor_idx = res_find_object("obj_floor");
    return in->obj == floor_idx;
}
static int is_wallobj(Inst *in) {
    if (wall_idx == -2) { wall_idx = res_find_object("obj_wall"); wallb_idx = res_find_object("obj_wall_boss"); }
    return in->obj == wall_idx || in->obj == wallb_idx;
}
static int cmp_draw(const void *a, const void *b);
typedef struct Drawable"""
    assert old in s; s=s.replace(old,new,1)
    old="if (!in->dead && in->visible) dr_add(in->depth, 0, in); }\n    qsort"
    new="if (!in->dead && in->visible && is_floorobj(in)) { if (in->x == 0 && in->y == 0) { in->image_index = 0; dr_add(in->depth, 0, in); } } else if (!in->dead && in->visible) { dr_add(in->depth, 0, in); if (is_wallobj(in)) dr[ndr - 1].seq -= 1000000; } }\n    qsort"
    assert old in s; s=s.replace(old,new,1)
    assert s.count("    gfx_frame_end();\n")==1
    s=s.replace("    gfx_frame_end();\n","    g_prof_draw = pcnt() - g_prof_t1;\n    gfx_frame_end();\n",1)
    old="    g_frame++; g_time_ms += 1000 / 60"
    new="    uint32_t prof_t0 = pcnt();\n    g_frame++; g_time_ms += 1000 / 60"
    assert old in s; s=s.replace(old,new,1)
    old="    if (draw) draw_all();\n"
    new="    g_prof_logic = pcnt() - prof_t0; g_prof_t1 = pcnt();\n    if (draw) draw_all();\n"
    assert old in s; s=s.replace(old,new,1)
    open(p,'w').write(s)

p='src/gfx_ps2.c'; s=open(p).read()
if 'g_prof_on' not in s:
    old='#include "engine.h"\n'
    new='''#include "engine.h"
extern uint32_t g_prof_logic, g_prof_draw;
int g_prof_on = 1;
static int pr_dr, pr_up, pr_fl, pr_n, pr_fps, pr_fpsn;
static uint32_t pr_lmax, pr_dmax, pr_fsum, pr_t0, pr_show[7];
static inline uint32_t cpu_cnt(void) { uint32_t c; __asm__ volatile("mfc0 %0, $9" : "=r"(c)); return c; }
'''
    s=s.replace(old,new,1)
    old="static int upload(const Frame *f, GTex *t, int fog, uint32_t fogc) {\n"
    assert old in s; s=s.replace(old,old+"    pr_up++;\n",1)
    old="static void vram_flush(void) {\n"
    assert old in s; s=s.replace(old,old+"    pr_fl++;\n",1)
    old="                 float x, float y, float xs, float ys, float rot, uint32_t blend, float alpha) {\n"
    assert old in s; s=s.replace(old,old+"    pr_dr++;\n",1)
    a=s.index("void gfx_frame_end(void) {"); b=s.index("void gfx_set_blend")
    new='''static void pr_num(float x, float y, int v) {
    static const uint16_t F[10] = {0x7B6F, 0x2C97, 0x73E7, 0x73CF, 0x5BC9, 0x79CF, 0x79EF, 0x7249, 0x7BEF, 0x7BCF};
    u64 c = GS_SETREG_RGBAQ(255, 255, 255, 0x80, 0);
    if (v > 9999) v = 9999;
    char d[5]; int n = 0; do { d[n++] = (char)(v % 10); v /= 10; } while (v);
    for (int k = 0; k < n; k++) {
        int dg = d[n - 1 - k]; float ox = x + k * 10.0f;
        for (int r = 0; r < 5; r++) for (int q = 0; q < 3; q++)
            if (F[dg] & (1 << (14 - (r * 3 + q)))) gsKit_prim_sprite(gs, ox + q * 2, y + r * 2, ox + q * 2 + 2, y + r * 2 + 2, 1, c);
    }
}
void gfx_frame_end(void) {
    int sv = blend_add; blend_add = 0; apply_blend();
    {   /* barras pretas fora da area do jogo (nada de grama vazando) */
        u64 k = GS_SETREG_RGBAQ(0, 0, 0, 0x80, 0); float W = (float)gs->Width, H = (float)gs->Height;
        if (scr_ox > 0.5f) { gsKit_prim_sprite(gs, 0, 0, scr_ox, H, 1, k); gsKit_prim_sprite(gs, W - scr_ox, 0, W, H, 1, k); }
        if (scr_oy > 0.5f) { gsKit_prim_sprite(gs, 0, 0, W, scr_oy, 1, k); gsKit_prim_sprite(gs, 0, H - scr_oy, W, H, 1, k); }
    }
    if (g_prof_on) {
        static const uint32_t cols[7] = {0xFFFFFF, 0x4040FF, 0x40FF40, 0xFF4040, 0xFFFF40, 0xFF40FF, 0x40FFFF};
        for (int i = 0; i < 7; i++) {
            u64 c = GS_SETREG_RGBAQ(cols[i] & 255, (cols[i] >> 8) & 255, (cols[i] >> 16) & 255, 0x80, 0);
            gsKit_prim_sprite(gs, 24, 10 + i * 14, 34, 20 + i * 14, 1, c);
            pr_num(40, 10 + i * 14, (int)pr_show[i]);
        }
    }
    blend_add = sv;
    uint32_t t = cpu_cnt();
    gsKit_queue_exec(gs);
    gsKit_sync_flip(gs);
    uint32_t now = cpu_cnt();
    pr_fsum += (now - t) / 29491;   /* centesimos de ms */
    { uint32_t l = g_prof_logic / 29491, d = g_prof_draw / 29491; if (l > pr_lmax) pr_lmax = l; if (d > pr_dmax) pr_dmax = d; }
    pr_n++; pr_fpsn++;
    if (now - pr_t0 >= 294912000u) {   /* a cada 1 segundo */
        pr_show[0] = (uint32_t)pr_fpsn; pr_show[1] = pr_lmax / 10; pr_show[2] = pr_dmax / 10;
        pr_show[3] = pr_n ? pr_fsum / pr_n / 10 : 0; pr_show[4] = (uint32_t)pr_dr / (pr_n ? pr_n : 1);
        pr_show[5] = (uint32_t)pr_up; pr_show[6] = (uint32_t)pr_fl;
        pr_t0 = now; pr_n = 0; pr_fpsn = 0; pr_lmax = pr_dmax = pr_fsum = 0; pr_dr = pr_up = pr_fl = 0;
    }
}
'''
    s=s[:a]+new+s[b:]
    open(p,'w').write(s)

p='src/main_ps2.c'; s=open(p).read()
if 'g_prof_on' not in s:
    s=s.replace('static void poll_pad(void) {','extern int g_prof_on;\nstatic void poll_pad(void) {',1)
    old="    g_in.key[KEY_F] = 0; g_in.key[KEY_P] = 0;\n"
    new=old+"    { static int tri_prev; int tri = (btn & PAD_TRIANGLE) ? 1 : 0; if (tri && !tri_prev) g_prof_on ^= 1; tri_prev = tri; }\n"
    assert old in s; s=s.replace(old,new,1)
    open(p,'w').write(s)

p='src/engine.c'; s=open(p).read()
if 'script_cache' not in s:
    old="""    for (int i = 0; i < G.nscripts; i++) {
        FuncDef *d = gml_compile(G.scripts[i].code, G.scripts[i].name, 1);
        gml_run_event_code(d, g_global, NULL, -1, -1, 0, -1);
    }
    g_room = G.start_room;"""
    new="""    { extern void builtins_reset(void); builtins_reset(); }
    static FuncDef **script_cache;
    if (!script_cache) script_cache = (FuncDef **)calloc(G.nscripts + 1, sizeof(FuncDef *));
    for (int i = 0; i < G.nscripts; i++) {
        if (!script_cache[i]) script_cache[i] = gml_compile(G.scripts[i].code, G.scripts[i].name, 1);
        gml_run_event_code(script_cache[i], g_global, NULL, -1, -1, 0, -1);
    }
    g_room = G.start_room;"""
    assert old in s; s=s.replace(old,new,1)
    old="""        if (l <= x2 && r > x1 && t <= y2 && b > y1) return o;
    }
    return NULL;
}
Inst *coll_point"""
    new="""        if (!(l <= x2 && r > x1 && t <= y2 && b > y1)) continue;
        if (!is_prec(o)) return o;
        { real il = l > x1 ? l : x1, it = t > y1 ? t : y1, ir = r < x2 ? r : x2, ib = b < y2 ? b : y2;
          if (ir <= il) ir = il + 1; if (ib <= it) ib = it + 1;
          if (rect_hits_prec(o, il, it, ir, ib)) return o; }
    }
    return NULL;
}
Inst *coll_point"""
    assert old in s; s=s.replace(old,new,1)
    old="Inst *coll_rect(real x1, real y1, real x2, real y2, int spec, Inst *notme) {"
    new="""static int rect_hits_prec(Inst *o, real l, real t, real r, real b) {   /* area [l,r)x[t,b) toca pixel solido da mascara de o? */
    PC c; if (!pc_init(&c, o, o->x, o->y)) return 0;
    if (!pc_any(&c, l, t, r, b)) return 0;
    for (real y = floorf(t) + 0.5f; y < b; y += 1.0f) for (real x = floorf(l) + 0.5f; x < r; x += 1.0f) {
        if (x < l || y < t) continue;
        if (pc_solid(&c, x, y)) return 1;
    }
    return 0;
}
Inst *coll_rect(real x1, real y1, real x2, real y2, int spec, Inst *notme) {"""
    assert old in s; s=s.replace(old,new,1)
    old="""        if ((cx - x) * (cx - x) + (cy - y) * (cy - y) <= rad * rad) return o;
    }
    return NULL;
}"""
    new="""        if ((cx - x) * (cx - x) + (cy - y) * (cy - y) > rad * rad) continue;
        if (!is_prec(o)) return o;
        { PC c; if (!pc_init(&c, o, o->x, o->y)) continue;
          real il = l > x - rad ? l : x - rad, it = t > y - rad ? t : y - rad, ir = r < x + rad ? r : x + rad, ib = b < y + rad ? b : y + rad;
          if (!pc_any(&c, il, it, ir, ib)) continue;
          for (real py = floorf(it) + 0.5f; py < ib; py += 1.0f) for (real px = floorf(il) + 0.5f; px < ir; px += 1.0f) {
              if ((px - x) * (px - x) + (py - y) * (py - y) > rad * rad) continue;
              if (pc_solid(&c, px, py)) return o;
          } }
    }
    return NULL;
}"""
    assert s.count(old)==1; s=s.replace(old,new,1)
    open(p,'w').write(s)
p='src/builtins.c'; b=open(p).read()
if 'builtins_reset' not in b:
    old="void builtins_gc_roots(void) {"
    new="void builtins_reset(void) { for (int i = 0; i < ndsl; i++) dsl[i] = NULL; ndsl = 0; }\nvoid builtins_gc_roots(void) {"
    assert old in b; open(p,'w').write(b.replace(old,new,1))
PY2
python3 fix2.py
python3 fix5.py || { echo 'ERRO: fix5.py falhou'; exit 1; }
ls -A; ls src data iso
