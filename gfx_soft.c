/* gfx_soft.c - renderizador por software (so para testes no Linux): grava PPM 1024x768 */
#include "engine.h"
#include <math.h>
#define W 1024
#define H 768
static uint8_t fb[W * H * 3];
static int blend_add, fog_on; static uint32_t fog_col;

void gfx_init(void) {}
void gfx_frame_begin(uint32_t clear) {
    uint8_t r = clear & 255, g = (clear >> 8) & 255, b = (clear >> 16) & 255;
    for (int i = 0; i < W * H; i++) { fb[i * 3] = r; fb[i * 3 + 1] = g; fb[i * 3 + 2] = b; }
}
void gfx_frame_end(void) {}
void gfx_set_blend(int add) { blend_add = add; }
void gfx_set_fog(int on, uint32_t col) { fog_on = on; fog_col = col; }
void gfx_set_clear_color(uint32_t c) { (void)c; }

static inline void put(int x, int y, int r, int g, int b, float a) {
    if ((unsigned)x >= W || (unsigned)y >= H || a <= 0) return;
    uint8_t *p = &fb[(y * W + x) * 3];
    if (blend_add) { int v;
        v = p[0] + (int)(r * a); p[0] = v > 255 ? 255 : v; v = p[1] + (int)(g * a); p[1] = v > 255 ? 255 : v; v = p[2] + (int)(b * a); p[2] = v > 255 ? 255 : v; }
    else { p[0] = (uint8_t)(p[0] + (r - p[0]) * a); p[1] = (uint8_t)(p[1] + (g - p[1]) * a); p[2] = (uint8_t)(p[2] + (b - p[2]) * a); }
}

static void blit(Sprite *sp, int frame, float rx, float ry, float rw, float rh, float ox, float oy,
                 float x, float y, float xs, float ys, float rot, uint32_t blend, float alpha) {
    if (frame < 0 || frame >= sp->nframes) return;
    Frame *f = &sp->frames[frame]; if (f->tw <= 0 || !f->pix) return;
    float c = cosf(rot * 3.14159265f / 180), s = sinf(rot * 3.14159265f / 180);
    /* bbox destino: 4 cantos da regiao */
    float cx[4] = { rx, rx + rw, rx, rx + rw }, cy[4] = { ry, ry, ry + rh, ry + rh };
    float minx = 1e9f, miny = 1e9f, maxx = -1e9f, maxy = -1e9f;
    for (int i = 0; i < 4; i++) {
        float dx = (cx[i] - ox) * xs, dy = (cy[i] - oy) * ys;
        float px = x + dx * c + dy * s, py = y - dx * s + dy * c;
        if (px < minx) minx = px; if (px > maxx) maxx = px; if (py < miny) miny = py; if (py > maxy) maxy = py;
    }
    int x0 = (int)floorf(minx), x1 = (int)ceilf(maxx), y0 = (int)floorf(miny), y1 = (int)ceilf(maxy);
    if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x1 > W) x1 = W; if (y1 > H) y1 = H;
    if (xs == 0 || ys == 0) return;
    int br = blend & 255, bg = (blend >> 8) & 255, bb = (blend >> 16) & 255;
    int fr = fog_col & 255, fg = (fog_col >> 8) & 255, fb_ = (fog_col >> 16) & 255;
    for (int py = y0; py < y1; py++) for (int px = x0; px < x1; px++) {
        float dx = px + 0.5f - x, dy = py + 0.5f - y;
        float lx = dx * c - dy * s, ly = dx * s + dy * c;
        float u = lx / xs + ox, v = ly / ys + oy;
        if (u < rx || v < ry || u >= rx + rw || v >= ry + rh) continue;
        int iu = (int)floorf(u) - f->tx, iv = (int)floorf(v) - f->ty;
        if (iu < 0 || iv < 0 || iu >= f->tw || iv >= f->th) continue;
        const uint8_t *q = f->pal + f->pix[iv * f->tw + iu] * 4;
        float a = q[3] / 255.0f * alpha; if (a <= 0) continue;
        int r = q[0] * br / 255, g = q[1] * bg / 255, b = q[2] * bb / 255;
        if (fog_on) { r = fr; g = fg; b = fb_; }
        put(px, py, r, g, b, a);
    }
}
void gfx_sprite(Sprite *s, int frame, float x, float y, float xs, float ys, float rot, uint32_t blend, float alpha) {
    blit(s, frame, 0, 0, (float)s->w, (float)s->h, (float)s->xo, (float)s->yo, x, y, xs, ys, rot, blend, alpha);
}
void gfx_sprite_part(Sprite *s, int frame, float sx, float sy, float sw, float sh, float x, float y, float xs, float ys, float rot, uint32_t blend, float alpha) {
    blit(s, frame, sx, sy, sw, sh, sx, sy, x, y, xs, ys, rot, blend, alpha);
}
void gfx_rect(float x1, float y1, float x2, float y2, uint32_t col, float alpha, int outline) {
    if (x1 > x2) { float q = x1; x1 = x2; x2 = q; } if (y1 > y2) { float q = y1; y1 = y2; y2 = q; }
    int r = col & 255, g = (col >> 8) & 255, b = (col >> 16) & 255;
    int ix1 = (int)floorf(x1), iy1 = (int)floorf(y1), ix2 = (int)floorf(x2), iy2 = (int)floorf(y2);
    for (int y = iy1 < 0 ? 0 : iy1; y <= iy2 && y < H; y++) for (int x = ix1 < 0 ? 0 : ix1; x <= ix2 && x < W; x++) {
        if (outline && x > ix1 && x < ix2 && y > iy1 && y < iy2) continue;
        put(x, y, r, g, b, alpha);
    }
}
void gfx_line(float x1, float y1, float x2, float y2, float w, uint32_t c1, uint32_t c2, float alpha) {
    float dx = x2 - x1, dy = y2 - y1, len = sqrtf(dx * dx + dy * dy); if (w < 1) w = 1;
    float minx = fminf(x1, x2) - w, maxx = fmaxf(x1, x2) + w, miny = fminf(y1, y2) - w, maxy = fmaxf(y1, y2) + w;
    for (int y = (int)miny; y <= (int)maxy; y++) for (int x = (int)minx; x <= (int)maxx; x++) {
        float px = x + 0.5f - x1, py = y + 0.5f - y1;
        float t = len > 0 ? (px * dx + py * dy) / (len * len) : 0; if (t < 0) t = 0; if (t > 1) t = 1;
        float qx = px - dx * t, qy = py - dy * t;
        if (qx * qx + qy * qy <= w * w / 4 + 0.25f) {
            uint32_t c = t < 0.5f ? c1 : c2; put(x, y, c & 255, (c >> 8) & 255, (c >> 16) & 255, alpha);
        }
    }
}
static void ell(float cx, float cy, float rx, float ry, uint32_t cin, uint32_t cout, int outline, float alpha) {
    if (rx < 0.5f) rx = 0.5f; if (ry < 0.5f) ry = 0.5f;
    for (int y = (int)(cy - ry - 1); y <= (int)(cy + ry + 1); y++) for (int x = (int)(cx - rx - 1); x <= (int)(cx + rx + 1); x++) {
        float nx = (x + 0.5f - cx) / rx, ny = (y + 0.5f - cy) / ry, d = sqrtf(nx * nx + ny * ny);
        if (d > 1) continue;
        if (outline && d < 1 - 1.5f / rx) continue;
        int r = (int)((cin & 255) + (int)((cout & 255) - (cin & 255)) * d), g = (int)(((cin >> 8) & 255) + (int)(((cout >> 8) & 255) - ((cin >> 8) & 255)) * d);
        int b = (int)(((cin >> 16) & 255) + (int)(((cout >> 16) & 255) - ((cin >> 16) & 255)) * d);
        put(x, y, r, g, b, alpha);
    }
}
void gfx_circle(float x, float y, float r, uint32_t cin, uint32_t cout, int outline, float alpha) { ell(x, y, r, r, cin, cout, outline, alpha); }
void gfx_ellipse(float x1, float y1, float x2, float y2, uint32_t cin, uint32_t cout, int outline, float alpha) { ell((x1 + x2) / 2, (y1 + y2) / 2, fabsf(x2 - x1) / 2, fabsf(y2 - y1) / 2, cin, cout, outline, alpha); }

void gfx_soft_save(const char *path) {
    FILE *f = fopen(path, "wb"); if (!f) return;
    fprintf(f, "P6\n%d %d\n255\n", W, H); fwrite(fb, 1, sizeof fb, f); fclose(f);
}
