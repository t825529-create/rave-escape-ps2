/* main_ps2.c - ponto de entrada do PS2: pad -> teclado/mouse do GameMaker, laco principal */
#include <kernel.h>
#include <sifrpc.h>
#include <loadfile.h>
#include <libpad.h>
#include <malloc.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "engine.h"

extern unsigned char game_bin_start[], game_bin_end[], tex_bin_start[], tex_bin_end[];
extern void *_gp;
extern void *memalign(size_t alignment, size_t size);

static char pad_buf[256] __attribute__((aligned(64)));
static int pad_ok;
#define STACK_SIZE (512 * 1024)

static void pad_setup(void) {
    SifInitRpc(0);
    if (SifLoadModule("rom0:SIO2MAN", 0, NULL) < 0) SifLoadModule("rom0:XSIO2MAN", 0, NULL);
    if (SifLoadModule("rom0:PADMAN", 0, NULL) < 0) SifLoadModule("rom0:XPADMAN", 0, NULL);
    padInit(0);
    if (padPortOpen(0, 0, pad_buf) == 0) return;
    for (int i = 0; i < 600; i++) {            /* espera o controle ficar pronto (~10 s no maximo) */
        int st = padGetState(0, 0);
        if (st == PAD_STATE_STABLE || st == PAD_STATE_FINDCTP1) break;
        for (volatile int k = 0; k < 200000; k++) {}
    }
    padSetMainMode(0, 0, PAD_MMODE_DUALSHOCK, PAD_MMODE_LOCK);
    pad_ok = 1;
}

static float aim_dx = 0, aim_dy = -1;      /* ultima direcao de mira (analogico direito) */
static float free_cx = 512, free_cy = 384; /* cursor livre quando nao ha jogador */
static int obj_player_idx = -2;

static void poll_pad(void) {
    struct padButtonStatus b;
    memset(&g_in, 0, sizeof g_in);
    if (!pad_ok) return;
    int st = padGetState(0, 0);
    if (st != PAD_STATE_STABLE && st != PAD_STATE_FINDCTP1) { return; }
    if (padRead(0, 0, &b) == 0) return;
    unsigned int btn = 0xffff ^ b.btns;
    float lx = ((int)b.ljoy_h - 128) / 128.0f, ly = ((int)b.ljoy_v - 128) / 128.0f;
    float rx = ((int)b.rjoy_h - 128) / 128.0f, ry = ((int)b.rjoy_v - 128) / 128.0f;
    const float dz = 0.30f;
    /* andar: analogico esquerdo ou direcional -> W A S D */
    g_in.key[KEY_W] = (ly < -dz) || (btn & PAD_UP);
    g_in.key[KEY_S] = (ly > dz) || (btn & PAD_DOWN);
    g_in.key[KEY_A] = (lx < -dz) || (btn & PAD_LEFT);
    g_in.key[KEY_D] = (lx > dz) || (btn & PAD_RIGHT);
    g_in.key[KEY_UP] = g_in.key[KEY_W]; g_in.key[KEY_DOWN] = g_in.key[KEY_S];
    g_in.key[KEY_LEFT] = g_in.key[KEY_A]; g_in.key[KEY_RIGHT] = g_in.key[KEY_D];
    /* botoes */
    g_in.key[KEY_SPACE] = (btn & PAD_CROSS) ? 1 : 0;       /* X: pular cutscene */
    g_in.key[KEY_SHIFT] = (btn & PAD_SQUARE) ? 1 : 0;      /* []: segurar (habilidade de item) */
    g_in.key[KEY_R] = (btn & PAD_SELECT) ? 1 : 0;          /* Select: reiniciar */
    g_in.key[KEY_ENTER] = (btn & PAD_START) ? 1 : 0;
    g_in.key[KEY_F] = 0; g_in.key[KEY_P] = 0;
    g_in.mb[0] = (btn & (PAD_R1 | PAD_R2)) ? 1 : 0;        /* R1/R2: atirar (clique esquerdo) */
    g_in.mb[1] = (btn & (PAD_L1 | PAD_L2)) ? 1 : 0;        /* L1/L2: soco (clique direito) */
    /* mira estilo "twin stick": a mira fica a uma distancia fixa do jogador na direcao do analogico direito */
    if (obj_player_idx == -2) obj_player_idx = res_find_object("obj_player");
    Inst *pl = NULL;
    if (obj_player_idx >= 0) { Inst *t[1]; if (gather_objs(obj_player_idx, t, 1)) pl = t[0]; }
    float mag = sqrtf(rx * rx + ry * ry);
    if (pl) {
        if (mag > 0.35f) { aim_dx = rx / mag; aim_dy = ry / mag; }
        float wx = pl->x + aim_dx * 150.0f, wy = pl->y - 6.0f + aim_dy * 150.0f;
        g_in.mouse_x = (wx - cam_x) * (1024.0f / cam_w); g_in.mouse_y = (wy - cam_y) * (768.0f / cam_h);
    } else {
        if (mag > 0.2f) { free_cx += rx * 14.0f; free_cy += ry * 14.0f; }
        if (free_cx < 0) { free_cx = 0; }
        if (free_cx > 1023) { free_cx = 1023; }
        if (free_cy < 0) { free_cy = 0; }
        if (free_cy > 767) { free_cy = 767; }
        g_in.mouse_x = free_cx; g_in.mouse_y = free_cy;
    }
}

static void game_thread(void *arg) {
    (void)arg;
    pad_setup();
    gfx_init();
    engine_init(NULL, game_bin_start, (size_t)(game_bin_end - game_bin_start), tex_bin_start, (size_t)(tex_bin_end - tex_bin_start));
    engine_start();
    for (;;) {
        poll_pad();
        if (!engine_frame(1)) break;
    }
    SleepThread();
}

int main(int argc, char **argv) {
    (void)argc; (void)argv;
    ee_thread_t th; memset(&th, 0, sizeof th);
    th.func = (void *)game_thread;
    th.stack = memalign(64, STACK_SIZE);
    th.stack_size = STACK_SIZE;
    th.gp_reg = &_gp;
    th.initial_priority = 40;
    int id = CreateThread(&th);
    if (id < 0) { game_thread(NULL); return 0; }
    StartThread(id, NULL);
    SleepThread();
    return 0;
}
