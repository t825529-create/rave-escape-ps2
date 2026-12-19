/* main_linux.c - harness de teste headless: roda N frames, aplica script de entrada, grava screenshots */
#include "engine.h"
#include <time.h>
void gfx_soft_save(const char *path);

typedef struct Cmd { int frame; char kind[8]; char a[16]; int v1, v2; } Cmd;
static Cmd cmds[4096]; static int ncmd;
static int keyidx(const char *n) {
    static const char *names[] = { "UP", "DOWN", "LEFT", "RIGHT", "SPACE", "SHIFT", "R", "P", "F", "F3", "F4", "W", "A", "S", "D", "ENTER", "ESC", "ANY" };
    for (int i = 0; i < KEY__N; i++) if (!strcmp(names[i], n)) return i; return -1;
}
int main(int argc, char **argv) {
    const char *data = "data", *out = "shots", *script = NULL; int frames = 600; int skipdraw = 1;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-n") && i + 1 < argc) frames = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-d") && i + 1 < argc) data = argv[++i];
        else if (!strcmp(argv[i], "-o") && i + 1 < argc) out = argv[++i];
        else if (!strcmp(argv[i], "-s") && i + 1 < argc) script = argv[++i];
        else if (!strcmp(argv[i], "-D")) skipdraw = 0;
    }
    if (script) {
        FILE *f = fopen(script, "r"); char line[256];
        while (f && fgets(line, sizeof line, f)) {
            Cmd *c = &cmds[ncmd]; memset(c, 0, sizeof *c);
            if (line[0] == '#') continue;
            if (sscanf(line, "%d %7s %15s %d %d", &c->frame, c->kind, c->a, &c->v1, &c->v2) >= 2) ncmd++;
        }
        if (f) fclose(f);
    }
    if (getenv("SEED")) g_time_ms = (uint32_t)atoi(getenv("SEED")) * 7919;
    engine_init(data, NULL, 0, NULL, 0); gfx_init(); engine_start();
    clock_t t0 = clock();
    for (int fr = 1; fr <= frames; fr++) {
        int shot = 0;
        for (int i = 0; i < ncmd; i++) if (cmds[i].frame == fr) {
            Cmd *c = &cmds[i];
            if (!strcmp(c->kind, "key")) { int k = keyidx(c->a); if (k >= 0) g_in.key[k] = (uint8_t)c->v1; }
            else if (!strcmp(c->kind, "mb")) { int b = atoi(c->a); if (b >= 0 && b < 3) g_in.mb[b] = (uint8_t)c->v1; }
            else if (!strcmp(c->kind, "mouse")) { g_in.mouse_x = (float)atoi(c->a); g_in.mouse_y = (float)c->v1; }
            else if (!strcmp(c->kind, "room")) engine_goto_room(atoi(c->a));
            else if (!strcmp(c->kind, "shot")) shot = 1;
        }
        int draw = shot || !skipdraw;
        if (!engine_frame(draw)) break;
        if (shot) { char p[256]; snprintf(p, sizeof p, "%s/f%05d.ppm", out, fr); gfx_soft_save(p); }
    }
    double secs = (double)(clock() - t0) / CLOCKS_PER_SEC;
    if (getenv("HIST")) {
        int cnt[512] = {0};
        for (int i = 0; i < engine_inst_count(); i++) cnt[engine_inst_at(i)->obj]++;
        fprintf(stderr, "sala=%d hist:", g_room);
        for (int o = 0; o < G.nobjects; o++) if (cnt[o]) fprintf(stderr, " %s=%d", G.objects[o].name, cnt[o]);
        fprintf(stderr, "\n");
    }
    if (getenv("POS")) for (int i = 0; i < engine_inst_count(); i++) { Inst *in = engine_inst_at(i); if (strstr(G.objects[in->obj].name, getenv("POS"))) fprintf(stderr, "%s id=%d x=%.1f y=%.1f\n", G.objects[in->obj].name, in->id, in->x, in->y); }
    fprintf(stderr, "ok: %d frames, %.2fs (%.3f ms/frame), %d instancias\n", frames, secs, secs * 1000 / frames, engine_inst_count());
    return 0;
}
