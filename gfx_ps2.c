/* gfx_ps2.c - backend grafico do PS2 usando gsKit (NAO TESTADO em hardware/emulador) */
#include <gsKit.h>
#include <gsToolkit.h>
#include <dmaKit.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "engine.h"

static GSGLOBAL *gs;
static float scr_s = 0.58f, scr_ox = 0, scr_oy = 0;     /* GUI 1024x768 -> tela */
static int blend_add, fog_on, cur_blend = -1;
static uint32_t fog_col;

typedef struct GTex { GSTEXTURE tex; unsigned gen; int step; } GTex;
static unsigned vram_gen = 1;
#define MAXFOG 12
typedef struct FogEnt { const Frame *f; uint32_t col; GTex t; } FogEnt;
static FogEnt fogcache[MAXFOG];
static int nfog;
static uint8_t tmp_pix[1024 * 1024] __attribute__((aligned(64)));
static uint32_t tmp_clut[256] __attribute__((aligned(64)));

GSGLOBAL *gfx_ps2_global(void) { return gs; }

void gfx_init(void) {
    dmaKit_init(D_CTRL_RELE_OFF, D_CTRL_MFD_OFF, D_CTRL_STS_UNSPEC, D_CTRL_STD_OFF, D_CTRL_RCYC_8, 1 << DMA_CHANNEL_GIF);
    dmaKit_chan_init(DMA_CHANNEL_GIF);
    gs = gsKit_init_global();
    gs->PSM = GS_PSM_CT32;
    gs->PSMZ = GS_PSMZ_16S;
    gs->ZBuffering = GS_SETTING_OFF;
    gs->DoubleBuffering = GS_SETTING_ON;
    gs->PrimAAEnable = GS_SETTING_OFF;
    gs->PrimAlphaEnable = GS_SETTING_ON;
    gsKit_init_screen(gs);
    gsKit_mode_switch(gs, GS_ONESHOT);
    gsKit_set_primalpha(gs, GS_SETREG_ALPHA(0, 1, 0, 1, 0), 0);
    cur_blend = 0;
    /* GUI 1024x768 centralizada na tela */
    float sx = (float)gs->Width / 1024.0f, sy = (float)gs->Height / 768.0f;
    scr_s = sx < sy ? sx : sy;
    scr_ox = ((float)gs->Width - 1024.0f * scr_s) * 0.5f;
    scr_oy = ((float)gs->Height - 768.0f * scr_s) * 0.5f;
}

static void vram_flush(void) {
    gsKit_queue_exec(gs);
    gsKit_vram_clear(gs);
    vram_gen++;
    nfog = 0;
    cur_blend = -1;
}

static inline int pow2_ge(int v) { int p = 16; while (p < v) p <<= 1; return p; }

static int upload(const Frame *f, GTex *t, int fog, uint32_t fogc) {
    int step = 1;
    while ((f->tw + step - 1) / step > 1024 || (f->th + step - 1) / step > 1024) step++;
    int tw = (f->tw + step - 1) / step, th = (f->th + step - 1) / step;
    int pw = pow2_ge(tw), ph = pow2_ge(th);
    for (int y = 0; y < th; y++) {
        const uint8_t *src = f->pix + (size_t)(y * step) * f->tw;
        uint8_t *dst = tmp_pix + (size_t)y * pw;
        if (step == 1) memcpy(dst, src, tw);
        else for (int x = 0; x < tw; x++) dst[x] = src[x * step];
    }
    for (int i = 0; i < 256; i++) {
        uint32_t w = 0;
        if (i < f->ncol) {
            const uint8_t *p = f->pal + i * 4;
            uint32_t a = (p[3] + 1u) >> 1;
            uint32_t r = p[0], g = p[1], b = p[2];
            if (fog) { r = fogc & 255; g = (fogc >> 8) & 255; b = (fogc >> 16) & 255; }
            w = r | (g << 8) | (b << 16) | (a << 24);
        }
        int dst = (i & 0xE7) | ((i & 0x08) << 1) | ((i & 0x10) >> 1);   /* troca dos bits 3 e 4 (CSM1) */
        tmp_clut[dst] = w;
    }
    memset(&t->tex, 0, sizeof t->tex);
    t->tex.Width = pw; t->tex.Height = ph; t->tex.PSM = GS_PSM_T8;
    t->tex.Mem = (u32 *)tmp_pix; t->tex.Clut = (u32 *)tmp_clut; t->tex.ClutPSM = GS_PSM_CT32;
    t->tex.Filter = GS_FILTER_NEAREST;
    t->tex.Vram = gsKit_vram_alloc(gs, gsKit_texture_size(pw, ph, GS_PSM_T8), GSKIT_ALLOC_USERBUFFER);
    t->tex.VramClut = gsKit_vram_alloc(gs, gsKit_texture_size(16, 16, GS_PSM_CT32), GSKIT_ALLOC_USERBUFFER);
    if (t->tex.Vram == GSKIT_ALLOC_ERROR || t->tex.VramClut == GSKIT_ALLOC_ERROR) return 0;
    gsKit_texture_upload(gs, &t->tex);
    t->tex.Mem = NULL; t->tex.Clut = NULL;
    t->step = step;
    return 1;
}

static GTex *get_tex(Frame *f) {
    GTex *t = (GTex *)f->gfx;
    if (!t) { t = (GTex *)calloc(1, sizeof(GTex)); f->gfx = t; }
    if (t->gen != vram_gen) {
        if (!upload(f, t, 0, 0)) { vram_flush(); if (!upload(f, t, 0, 0)) return NULL; }
        t->gen = vram_gen;
    }
    return t;
}
static GTex *get_fog_tex(Frame *f, uint32_t col) {
    for (int i = 0; i < nfog; i++) if (fogcache[i].f == f && fogcache[i].col == col) return &fogcache[i].t;
    if (nfog >= MAXFOG) return get_tex(f);   /* sem espaco: desenha normal */
    FogEnt *e = &fogcache[nfog];
    if (!upload(f, &e->t, 1, col)) { vram_flush(); if (!upload(f, &e->t, 1, col)) return NULL; e = &fogcache[0]; nfog = 0; if (!upload(f, &e->t, 1, col)) return NULL; }
    e->f = f; e->col = col; e->t.gen = vram_gen; nfog++;
    return &e->t;
}

static void apply_blend(void) {
    if (cur_blend == blend_add) return;
    gsKit_set_primalpha(gs, blend_add ? GS_SETREG_ALPHA(0, 2, 0, 1, 0) : GS_SETREG_ALPHA(0, 1, 0, 1, 0), 0);
    cur_blend = blend_add;
}

void gfx_frame_begin(uint32_t clear) {
    gsKit_clear(gs, GS_SETREG_RGBAQ(clear & 255, (clear >> 8) & 255, (clear >> 16) & 255, 0, 0));
    cur_blend = -1; apply_blend();
}
void gfx_frame_end(void) {
    gsKit_queue_exec(gs);
    gsKit_sync_flip(gs);
}
void gfx_set_blend(int add) { blend_add = add; }
void gfx_set_fog(int on, uint32_t col) { fog_on = on; fog_col = col; }

static inline float SX(float x) { return scr_ox + x * scr_s; }
static inline float SY(float y) { return scr_oy + y * scr_s; }
static inline int ALPHA8(float a) { int v = (int)(a * 128.0f + 0.5f); return v < 0 ? 0 : v > 128 ? 128 : v; }

static void blit(Sprite *sp, int frame, float rx, float ry, float rw, float rh, float ox, float oy,
                 float x, float y, float xs, float ys, float rot, uint32_t blend, float alpha) {
    if (frame < 0 || frame >= sp->nframes) return;
    Frame *f = &sp->frames[frame]; if (f->tw <= 0 || !f->pix) return;
    /* recorta a regiao pedida ao retangulo guardado (trim) */
    float u0 = rx > f->tx ? rx : (float)f->tx, v0 = ry > f->ty ? ry : (float)f->ty;
    float u1 = rx + rw < f->tx + f->tw ? rx + rw : (float)(f->tx + f->tw), v1 = ry + rh < f->ty + f->th ? ry + rh : (float)(f->ty + f->th);
    if (u1 <= u0 || v1 <= v0) return;
    if (alpha <= 0) return;
    GTex *t = fog_on ? get_fog_tex(f, fog_col) : get_tex(f);
    if (!t) return;
    apply_blend();
    float c = cosf(rot * 3.14159265f / 180.0f), s = sinf(rot * 3.14159265f / 180.0f);
    float cu[4] = { u0, u1, u0, u1 }, cv[4] = { v0, v0, v1, v1 };   /* TL TR BL BR */
    float px[4], py[4], tu[4], tv[4];
    for (int i = 0; i < 4; i++) {
        float dx = (cu[i] - ox) * xs, dy = (cv[i] - oy) * ys;
        px[i] = SX(x + dx * c + dy * s); py[i] = SY(y - dx * s + dy * c);
        tu[i] = (cu[i] - f->tx) / (float)t->step; tv[i] = (cv[i] - f->ty) / (float)t->step;
    }
    int r = ((blend & 255) * 128) / 255, g = (((blend >> 8) & 255) * 128) / 255, b = (((blend >> 16) & 255) * 128) / 255;
    u64 col = GS_SETREG_RGBAQ(r, g, b, ALPHA8(alpha), 0);
    gsKit_prim_quad_texture(gs, &t->tex, px[0], py[0], tu[0], tv[0], px[1], py[1], tu[1], tv[1],
                            px[2], py[2], tu[2], tv[2], px[3], py[3], tu[3], tv[3], 1, col);
}
void gfx_sprite(Sprite *s, int frame, float x, float y, float xs, float ys, float rot, uint32_t blend, float alpha) {
    blit(s, frame, 0, 0, (float)s->w, (float)s->h, (float)s->xo, (float)s->yo, x, y, xs, ys, rot, blend, alpha);
}
void gfx_sprite_part(Sprite *s, int frame, float sx, float sy, float sw, float sh, float x, float y, float xs, float ys, float rot, uint32_t blend, float alpha) {
    blit(s, frame, sx, sy, sw, sh, sx, sy, x, y, xs, ys, rot, blend, alpha);
}

static u64 flat(uint32_t c, float alpha) { return GS_SETREG_RGBAQ(c & 255, (c >> 8) & 255, (c >> 16) & 255, ALPHA8(alpha), 0); }

void gfx_rect(float x1, float y1, float x2, float y2, uint32_t col, float alpha, int outline) {
    if (alpha <= 0) return;
    apply_blend();
    x1 = SX(x1); x2 = SX(x2); y1 = SY(y1); y2 = SY(y2);
    if (x1 > x2) { float q = x1; x1 = x2; x2 = q; } if (y1 > y2) { float q = y1; y1 = y2; y2 = q; }
    u64 c = flat(col, alpha);
    if (!outline) { gsKit_prim_sprite(gs, x1, y1, x2, y2, 1, c); return; }
    gsKit_prim_sprite(gs, x1, y1, x2, y1 + 1, 1, c); gsKit_prim_sprite(gs, x1, y2 - 1, x2, y2, 1, c);
    gsKit_prim_sprite(gs, x1, y1, x1 + 1, y2, 1, c); gsKit_prim_sprite(gs, x2 - 1, y1, x2, y2, 1, c);
}
void gfx_line(float x1, float y1, float x2, float y2, float w, uint32_t c1, uint32_t c2, float alpha) {
    (void)c2; if (alpha <= 0) return;
    apply_blend();
    x1 = SX(x1); y1 = SY(y1); x2 = SX(x2); y2 = SY(y2);
    u64 c = flat(c1, alpha);
    if (w <= 1.5f) { gsKit_prim_line(gs, x1, y1, x2, y2, 1, c); return; }
    float dx = x2 - x1, dy = y2 - y1, len = sqrtf(dx * dx + dy * dy); if (len < 0.001f) return;
    float nx = -dy / len * w * 0.5f, ny = dx / len * w * 0.5f;
    gsKit_prim_quad(gs, x1 + nx, y1 + ny, x1 - nx, y1 - ny, x2 + nx, y2 + ny, x2 - nx, y2 - ny, 1, c);
}
static void ell(float cx, float cy, float rx, float ry, uint32_t cin, uint32_t cout, int outline, float alpha) {
    if (alpha <= 0) return;
    apply_blend();
    cx = SX(cx); cy = SY(cy); rx *= scr_s; ry *= scr_s;
    int n = (int)((rx > ry ? rx : ry) * 0.7f); if (n < 10) n = 10; if (n > 36) n = 36;
    u64 ci = flat(cin, alpha), co = flat(cout, alpha);
    float pxp = cx + rx, pyp = cy;
    for (int i = 1; i <= n; i++) {
        float a = 6.2831853f * (float)i / (float)n, px = cx + cosf(a) * rx, py = cy + sinf(a) * ry;
        if (outline) gsKit_prim_line(gs, pxp, pyp, px, py, 1, co);
        else gsKit_prim_triangle_gouraud(gs, cx, cy, pxp, pyp, px, py, 1, ci, co, co);
        pxp = px; pyp = py;
    }
}
void gfx_circle(float x, float y, float r, uint32_t cin, uint32_t cout, int outline, float alpha) { ell(x, y, r, r, cin, cout, outline, alpha); }
void gfx_ellipse(float x1, float y1, float x2, float y2, uint32_t cin, uint32_t cout, int outline, float alpha) {
    ell((x1 + x2) * 0.5f, (y1 + y2) * 0.5f, fabsf(x2 - x1) * 0.5f, fabsf(y2 - y1) * 0.5f, cin, cout, outline, alpha);
}
