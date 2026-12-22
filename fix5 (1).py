p='src/engine.c'; s=open(p).read()
if 'mp_flow_step' not in s:
    s += r'''
/* ===== mp_potential_step_object: caminho por BFS em grade de 8 px (contorna obstaculos) ===== */
#define FF_C 8
#define FF_MW 128
#define FF_MH 96
#define FF_N 3
typedef struct { int obj, spec, room, ok, w, h, tcell; uint32_t hash; uint8_t blk[FF_MW * FF_MH]; uint16_t dist[FF_MW * FF_MH]; } FFld;
static FFld ffl[FF_N];
static unsigned ff_rr;
static uint16_t ff_q[FF_MW * FF_MH];
static void ff_build(FFld *f, Inst *self, int spec) {
    int rw = G.rooms[g_room].w, rh = G.rooms[g_room].h;
    f->w = (rw + FF_C - 1) / FF_C; if (f->w > FF_MW) f->w = FF_MW; if (f->w < 1) f->w = 1;
    f->h = (rh + FF_C - 1) / FF_C; if (f->h > FF_MH) f->h = FF_MH; if (f->h < 1) f->h = 1;
    memset(f->blk, 0, sizeof f->blk);
    real bl, bt, br, bb;
    if (inst_bbox_at(self, self->x, self->y, &bl, &bt, &br, &bb)) { bl -= self->x; br -= self->x; bt -= self->y; bb -= self->y; }
    else { bl = bt = -8; br = bb = 8; }
    Inst **tmp = scratch_buf; int n = gather_objs(spec, tmp, 2048);
    for (int k = 0; k < n; k++) {
        Inst *o = tmp[k]; if (o == self) continue;
        real l, t, r, b; if (!inst_bbox_at(o, o->x, o->y, &l, &t, &r, &b)) continue;
        int i0 = (int)floorf((l - br) / FF_C) - 1, i1 = (int)floorf((r - bl) / FF_C) + 1;
        int j0 = (int)floorf((t - bb) / FF_C) - 1, j1 = (int)floorf((b - bt) / FF_C) + 1;
        if (i0 < 0) i0 = 0;
        if (j0 < 0) j0 = 0;
        if (i1 >= f->w) i1 = f->w - 1;
        if (j1 >= f->h) j1 = f->h - 1;
        int pr = is_prec(o);
        for (int j = j0; j <= j1; j++) for (int i = i0; i <= i1; i++) {
            if (f->blk[j * FF_MW + i]) continue;
            real cx = i * FF_C + FF_C * 0.5f, cy = j * FF_C + FF_C * 0.5f;
            if (!(cx + bl < r && cx + br > l && cy + bt < b && cy + bb > t)) continue;
            if (pr) {
                int hit = 0;
                for (int sy = 0; sy < 3 && !hit; sy++) for (int sx = 0; sx < 3 && !hit; sx++) {
                    real px = cx + bl + (br - bl - 1) * sx * 0.5f + 0.5f, py = cy + bt + (bb - bt - 1) * sy * 0.5f + 0.5f;
                    if (prec_solid(o, o->x, o->y, px, py)) hit = 1;
                }
                if (!hit) continue;
            }
            f->blk[j * FF_MW + i] = 1;
        }
    }
}
static void ff_flood(FFld *f, int tc) {
    int W = f->w, H = f->h;
    for (int i = 0; i < FF_MW * FF_MH; i++) f->dist[i] = 0xFFFF;
    int qh = 0, qt = 0; f->dist[tc] = 0; ff_q[qt++] = (uint16_t)tc;
    while (qh < qt) {
        int c = ff_q[qh++], ci = c & (FF_MW - 1), cj = c / FF_MW; uint16_t d = (uint16_t)(f->dist[c] + 1);
        for (int dj = -1; dj <= 1; dj++) for (int di = -1; di <= 1; di++) {
            if (!di && !dj) continue;
            int ni = ci + di, nj = cj + dj; if (ni < 0 || nj < 0 || ni >= W || nj >= H) continue;
            int nc = nj * FF_MW + ni; if (f->blk[nc] || f->dist[nc] != 0xFFFF) continue;
            if (di && dj && (f->blk[cj * FF_MW + ni] || f->blk[nj * FF_MW + ci])) continue;
            f->dist[nc] = d; ff_q[qt++] = (uint16_t)nc;
        }
    }
}
int mp_flow_step(Inst *s, real tx, real ty, real st, int spec) {
    if (g_room < 0 || spec < 0 || spec >= 100000) return 0;
    Inst **tmp = scratch_buf; int n = gather_objs(spec, tmp, 2048);
    if (n > 600) return 0;
    uint32_t h = (uint32_t)n;
    for (int k = 0; k < n; k++) h = h * 31u + (uint32_t)tmp[k]->id + (uint32_t)((int)tmp[k]->x * 7 + (int)tmp[k]->y * 13);
    FFld *f = NULL;
    for (int i = 0; i < FF_N; i++) if (ffl[i].ok && ffl[i].obj == s->obj && ffl[i].spec == spec && ffl[i].room == g_room) { f = &ffl[i]; break; }
    if (!f) { f = &ffl[ff_rr++ % FF_N]; f->ok = 0; }
    if (!f->ok || f->hash != h) { ff_build(f, s, spec); f->obj = s->obj; f->spec = spec; f->room = g_room; f->hash = h; f->ok = 1; f->tcell = -1; }
    int ci = (int)(s->x / FF_C), cj = (int)(s->y / FF_C), ti = (int)(tx / FF_C), tj = (int)(ty / FF_C);
    if (ci < 0) ci = 0;
    if (cj < 0) cj = 0;
    if (ti < 0) ti = 0;
    if (tj < 0) tj = 0;
    if (ci >= f->w) ci = f->w - 1;
    if (cj >= f->h) cj = f->h - 1;
    if (ti >= f->w) ti = f->w - 1;
    if (tj >= f->h) tj = f->h - 1;
    real dx = tx - s->x, dy = ty - s->y, dist = sqrtf(dx * dx + dy * dy);
    if (dist < 0.001f) return 0;
    int steps = (int)(dist / 4.0f), clear = 1;
    for (int k = 1; k < steps && clear; k++) {
        int i = (int)((s->x + dx * k / steps) / FF_C), j = (int)((s->y + dy * k / steps) / FF_C);
        if (i < 0 || j < 0 || i >= f->w || j >= f->h) continue;
        if ((i == ci && j == cj) || (i == ti && j == tj)) continue;
        if (f->blk[j * FF_MW + i]) clear = 0;
    }
    if (clear) return 0;   /* caminho livre: o passo reto do jogo original resolve */
    int tc = tj * FF_MW + ti;
    if (f->tcell != tc) { ff_flood(f, tc); f->tcell = tc; }
    int best = -1; uint32_t bd = 0xFFFF; real bsc = 1e9f;
    for (int dj = -1; dj <= 1; dj++) for (int di = -1; di <= 1; di++) {
        int ni = ci + di, nj = cj + dj; if (ni < 0 || nj < 0 || ni >= f->w || nj >= f->h) continue;
        int nc = nj * FF_MW + ni; if (f->blk[nc]) continue;
        uint32_t d = f->dist[nc]; if (d == 0xFFFF) continue;
        if (di && dj && (f->blk[cj * FF_MW + ni] || f->blk[nj * FF_MW + ci])) continue;
        real ex = ni * FF_C + FF_C * 0.5f - tx, ey = nj * FF_C + FF_C * 0.5f - ty, sc = ex * ex + ey * ey;
        if (d < bd || (d == bd && sc < bsc)) { best = nc; bd = d; bsc = sc; }
    }
    if (best < 0) return 0;
    real wx = (best & (FF_MW - 1)) * FF_C + FF_C * 0.5f, wy = (best / FF_MW) * FF_C + FF_C * 0.5f;
    real mx = wx - s->x, my = wy - s->y;
    if (mx * mx + my * my < 0.000001f) return 0;
    real base = atan2f(-my, mx) * 57.29578f;
    static const real offs[] = { 0, 25, -25, 50, -50 };
    for (int i = 0; i < 5; i++) {
        real a = (base + offs[i]) * 0.017453292f, nx = s->x + cosf(a) * st, ny = s->y - sinf(a) * st;
        if (!coll_place(s, nx, ny, spec)) { s->x = nx; s->y = ny; return 1; }
    }
    return 0;
}
'''
    open(p,'w').write(s)
p='src/builtins.c'; b=open(p).read()
if 'mp_flow_step' not in b:
    old="    if (st > dist) st = dist;\n    real base = DEG(atan2f(-dy, dx));"
    new="    { extern int mp_flow_step(Inst *, real, real, real, int); if (dist > st + 0.5f && mp_flow_step(s, tx, ty, st, spec)) return V_bool(0); }\n"+old
    assert old in b; b=b.replace(old,new,1)
    old="BI(lerp) { UNUSED; return V_real(ARG(0) + (ARG(1) - ARG(0)) * ARG(2)); }"
    new="BI(lerp) { UNUSED; real l0 = ARG(0), l1 = ARG(1), lr = l0 + (l1 - l0) * ARG(2); if (fabsf(lr - l1) < 0.01f) lr = l1; return V_real(lr); }"
    assert old in b; b=b.replace(old,new,1)
    open(p,'w').write(b)
p='src/gfx_ps2.c'; g=open(p).read()
if 'pad_edge' not in g:
    old="        else for (int x = 0; x < tw; x++) dst[x] = src[x * step];\n    }\n    for (int i = 0; i < 256; i++) {"
    new="        else for (int x = 0; x < tw; x++) dst[x] = src[x * step];\n    }\n    /* pad_edge: o espaco de padding da textura (potencia de 2) tinha lixo de texturas anteriores -> riscos coloridos nas bordas */\n    for (int y = 0; y < th; y++) { uint8_t *pd = tmp_pix + (size_t)y * pw; if (pw > tw) memset(pd + tw, pd[tw - 1], (size_t)(pw - tw)); }\n    for (int y = th; y < ph; y++) memcpy(tmp_pix + (size_t)y * pw, tmp_pix + (size_t)(th - 1) * pw, (size_t)pw);\n    for (int i = 0; i < 256; i++) {"
    assert old in g; g=g.replace(old,new,1)
    open(p,'w').write(g)

# ======================= CO-OP: jogador 2 + Game Over =======================
p='src/engine.h'; h=open(p).read()
if 'g_cur_pad' not in h:
    old="uint8_t visible, solid, persistent, dead, active, created;"
    assert old in h; h=h.replace(old,"uint8_t visible, solid, persistent, dead, active, created, pad;",1)
    old="extern Input g_in;"
    assert old in h; h=h.replace(old,"extern Input g_in, g_in2;\nextern int g_cur_pad, g_p2_req, g_hud_dx, g_hud_dy, g_gameover;",1)
    old="extern uint8_t g_kdown[KEY__N], g_kpress[KEY__N], g_krel[KEY__N];\nextern uint8_t g_mdown[3], g_mpress[3], g_mrel[3];\nextern real g_mouse_x, g_mouse_y;"
    assert old in h
    new="extern uint8_t g_kdown2[2][KEY__N], g_kpress2[2][KEY__N], g_krel2[2][KEY__N];\nextern uint8_t g_mdown2[2][3], g_mpress2[2][3], g_mrel2[2][3];\nextern real g_mouse_x2[2], g_mouse_y2[2];\n#define g_kdown (g_kdown2[g_cur_pad])\n#define g_kpress (g_kpress2[g_cur_pad])\n#define g_krel (g_krel2[g_cur_pad])\n#define g_mdown (g_mdown2[g_cur_pad])\n#define g_mpress (g_mpress2[g_cur_pad])\n#define g_mrel (g_mrel2[g_cur_pad])\n#define g_mouse_x (g_mouse_x2[g_cur_pad])\n#define g_mouse_y (g_mouse_y2[g_cur_pad])"
    h=h.replace(old,new,1)
    i=h.rindex("#endif")
    h=h[:i]+"extern Inst *g_cur_inst;\nint coop_pobj(Inst *in); Inst *coop_pick(int id, Inst *first); void coop_update(void); void coop_outline(Inst *in);\nvoid coop_ghosts_draw(void); void coop_draw_gui(void); void coop_hud_begin(Inst *in); void coop_reset(void);\nvoid build_p2_variants(void); Sprite *p2_variant(Sprite *s); int eng_pad_pos(int pad, float *x, float *y);\n"+h[i:]
    open(p,'w').write(h)

p='src/engine.c'; s=open(p).read()
if 'coop_update' not in s:
    old="uint8_t g_kdown[KEY__N], g_kpress[KEY__N], g_krel[KEY__N], g_kprev[KEY__N];\nuint8_t g_mdown[3], g_mpress[3], g_mrel[3], g_mprev[3];\nreal g_mouse_x, g_mouse_y;\n"
    assert old in s
    s=s.replace(old,"uint8_t g_kdown2[2][KEY__N], g_kpress2[2][KEY__N], g_krel2[2][KEY__N], g_kprev2[2][KEY__N];\nuint8_t g_mdown2[2][3], g_mpress2[2][3], g_mrel2[2][3], g_mprev2[2][3];\nreal g_mouse_x2[2], g_mouse_y2[2];\nInput g_in2; int g_cur_pad, g_p2_req, g_hud_dx, g_hud_dy; Inst *g_cur_inst;\n",1)
    a=s.index("static void update_input(void) {"); b=s.index("static void phase_events(int slot) {")
    s=s[:a]+'''static void update_input(void) {
    Input *src[2] = { &g_in, &g_in2 };
    real zx = port_w / cam_w, zy = port_h / cam_h;
    for (int p = 0; p < 2; p++) {
        Input *si = src[p];
        for (int k = 0; k < KEY__N; k++) {
            g_kdown2[p][k] = si->key[k];
            g_kpress2[p][k] = si->key[k] && !g_kprev2[p][k]; g_krel2[p][k] = !si->key[k] && g_kprev2[p][k]; g_kprev2[p][k] = si->key[k];
        }
        for (int m = 0; m < 3; m++) { g_mdown2[p][m] = si->mb[m]; g_mpress2[p][m] = si->mb[m] && !g_mprev2[p][m]; g_mrel2[p][m] = !si->mb[m] && g_mprev2[p][m]; g_mprev2[p][m] = si->mb[m]; }
        g_mouse_x2[p] = cam_x + si->mouse_x / zx; g_mouse_y2[p] = cam_y + si->mouse_y / zy;
    }
}

'''+s[b:]
    old="    gml_run_event_code(d, &in->s, other ? &other->s : NULL, fo, e->type, e->num, e->type == 4 ? e->coll_obj : -1);\n}\nstatic int run_slot"
    assert old in s
    s=s.replace(old,"    { int svp = g_cur_pad; Inst *svi = g_cur_inst; g_cur_pad = in->pad; g_cur_inst = in;\n      gml_run_event_code(d, &in->s, other ? &other->s : NULL, fo, e->type, e->num, e->type == 4 ? e->coll_obj : -1);\n      g_cur_pad = svp; g_cur_inst = svi; }\n}\nstatic int run_slot",1)
    old="    if (id >= 0 && id < G.nobjects) { Inst *o[1]; if (gather_objs(id, o, 1)) return &o[0]->s; }"
    assert old in s
    s=s.replace(old,"    if (id >= 0 && id < G.nobjects) { Inst *o[1]; if (gather_objs(id, o, 1)) return &coop_pick(id, o[0])->s; }",1)
    old="            if (!run_slot(in, EV_DRAW, NULL)) eng_draw_self(in);\n"
    assert old in s
    s=s.replace(old,"            coop_outline(in);\n            if (!run_slot(in, EV_DRAW, NULL)) { g_cur_pad = in->pad; g_cur_inst = in; eng_draw_self(in); g_cur_pad = 0; g_cur_inst = NULL; }\n",1)
    old="void eng_draw_sprite(Sprite *sp, int frame, real x, real y, real xs, real ys, real rot, uint32_t col, real alpha) {\n"
    assert old in s
    s=s.replace(old,old+"    if (g_cur_pad == 1) sp = p2_variant(sp);\n    x += g_hud_dx; y += g_hud_dy;\n",1)
    old="    g_prof_logic = pcnt() - prof_t0; g_prof_t1 = pcnt();\n"
    assert s.count(old)==1
    s=s.replace(old,"    coop_update();\n"+old,1)
    old="if (in->dead) continue; run_slot(in, slot, NULL); gfx_set_blend(0); gfx_set_fog(0, 0); }"
    assert s.count(old)==1
    s=s.replace(old,"if (in->dead) continue; if (in->pad == 1 && slot == EV_DRAW_GUI) coop_hud_begin(in); run_slot(in, slot, NULL); g_hud_dx = g_hud_dy = 0; gfx_set_blend(0); gfx_set_fog(0, 0); }",1)
    old="    draw_effects();\n    /* ---- GUI ---- */\n"
    assert old in s
    s=s.replace(old,"    draw_effects();\n    coop_ghosts_draw();\n    /* ---- GUI ---- */\n",1)
    old="    g_prof_draw = pcnt() - g_prof_t1;\n    gfx_frame_end();\n}"
    assert old in s
    s=s.replace(old,"    coop_draw_gui();\n"+old,1)
    old="    { extern void builtins_reset(void); builtins_reset(); }\n"
    assert old in s
    s=s.replace(old,old+"    coop_reset(); { static int vb; if (!vb) { vb = 1; build_p2_variants(); } }\n",1)
    s += r'''
/* ===================== CO-OP: jogador 2, fantasma e Game Over ===================== */
typedef struct { int ghost; real gx, gy; } CoopPad;
static CoopPad cp[2];
static int cp_active, boss_seen, cp_lastroom = -1;
static real cp_px[2], cp_py[2];
int g_gameover;
static int o_player = -2, o_arma, o_mira, o_boss, o_coll, spr_ghost = -1, spr_idle = -1;
static int Sm_morto, Sm_morte_t, Sm_hp, Sm_max_hp, Sm_invenc, Sm_invt, Sm_mz, Sm_mang, Sm_msx, Sm_msy, Sm_incl, Sm_vscale;
static int *p2map;

static void coop_ids(void) {
    if (o_player != -2) return;
    o_player = res_find_object("obj_player"); o_arma = res_find_object("obj_arma01"); o_mira = res_find_object("obj_mira");
    o_boss = res_find_object("obj_boss_pai_fase1"); o_coll = res_find_object("obj_collision");
    if (o_coll < 0) o_coll = res_find_object("obj_wall");
    for (int i = 0; i < G.nsprites; i++) {
        const char *nm = G.sprites[i].name; if (!nm) continue;
        if (spr_ghost < 0 && !strcmp(nm, "spr_lencolzinho_1")) spr_ghost = i;
        if (spr_idle < 0 && !strcmp(nm, "spr_player_idle")) spr_idle = i;
    }
    Sm_morto = sym_intern("morto"); Sm_morte_t = sym_intern("morte_t"); Sm_hp = sym_intern("hp"); Sm_max_hp = sym_intern("max_hp");
    Sm_invenc = sym_intern("invencivel"); Sm_invt = sym_intern("inv_timer"); Sm_mz = sym_intern("morte_z"); Sm_mang = sym_intern("morte_ang");
    Sm_msx = sym_intern("morte_sx"); Sm_msy = sym_intern("morte_sy"); Sm_incl = sym_intern("inclination"); Sm_vscale = sym_intern("vida_scale");
}
static real ivr(Inst *in, int sym, real def) { Value *v = map_get(&in->s.m, sym); return (v && v->t == T_REAL) ? v->u.r : def; }
static void ivs(Inst *in, int sym, real val) { Value *v = map_set(&in->s.m, sym); v->t = T_REAL; v->u.r = val; }
int coop_pobj(Inst *in) { coop_ids(); return in->obj == o_player || in->obj == o_arma || in->obj == o_mira; }
static Inst *pad_obj(int obj, int pad) {
    Inst *b[8]; int n = gather_objs(obj, b, 8);
    for (int i = 0; i < n; i++) if (b[i]->pad == pad) return b[i];
    return NULL;
}
static int is_dead(Inst *p) { return ivr(p, Sm_morto, 0) > 0.5f; }

Inst *coop_pick(int id, Inst *first) {
    coop_ids();
    if (!cp_active || (id != o_player && id != o_arma && id != o_mira)) return first;
    Inst *b[8]; int n = gather_objs(id, b, 8); if (n < 2) return first;
    Inst *me = g_cur_inst;
    if (me && coop_pobj(me)) { for (int i = 0; i < n; i++) if (b[i]->pad == me->pad) return b[i]; return first; }
    Inst *best = NULL; real bd = 1e30f;
    for (int i = 0; i < n; i++) {
        if (b[i]->x < -1000) continue;
        real d = (real)i;
        if (me) d = (b[i]->x - me->x) * (b[i]->x - me->x) + (b[i]->y - me->y) * (b[i]->y - me->y);
        if (id == o_player && is_dead(b[i])) d += 1e7f;
        if (d < bd) { bd = d; best = b[i]; }
    }
    return best ? best : first;
}

static void inst_activate_one(Inst *in) {
    for (int i = 0; i < g_ndeact; i++) if (g_deact[i] == in) {
        memmove(&g_deact[i], &g_deact[i + 1], (g_ndeact - i - 1) * sizeof(Inst *)); g_ndeact--;
        in->active = 1; il_add(&ol[in->obj], in);
        if (g_ninst >= cap_inst) { cap_inst *= 2; g_inst = (Inst **)realloc(g_inst, cap_inst * sizeof(Inst *)); }
        g_inst[g_ninst++] = in; return;
    }
}
static void gun_off(int pad) { Inst *g = pad_obj(o_arma, pad); if (g) inst_deactivate(g); }
static void gun_on(int pad) {
    for (int i = 0; i < g_ndeact; i++) { Inst *in = g_deact[i]; if (!in->dead && in->obj == o_arma && in->pad == pad) { inst_activate_one(in); return; } }
}
static Inst *coop_spawn(int obj, int pad, real x, real y) {
    Inst *in = inst_create(x, y, 0, obj); if (!in) return NULL;
    in->pad = (uint8_t)pad; inst_run_create(in); return in;
}
static int free_spot(Inst *self, real bx, real by, real *ox, real *oy) {
    static const int off[][2] = { {24,0},{-24,0},{0,24},{0,-24},{24,24},{-24,24},{24,-24},{-24,-24},{44,0},{-44,0},{0,44},{0,-44},{0,0} };
    for (unsigned i = 0; i < sizeof off / sizeof off[0]; i++) {
        if (!coll_place(self, bx + off[i][0], by + off[i][1], o_coll)) { *ox = bx + off[i][0]; *oy = by + off[i][1]; return 1; }
    }
    *ox = bx; *oy = by; return 0;
}
static void place_near(Inst *p, Inst *anchor) {
    real nx, ny; free_spot(p, anchor->x, anchor->y, &nx, &ny);
    p->x = p->xprev = nx; p->y = p->yprev = ny;
}
static void coop_revive(int k) {
    Inst *p = pad_obj(o_player, k), *a = pad_obj(o_player, 1 - k);
    if (!p) { cp[k].ghost = 0; return; }
    real nx = cp[k].gx, ny = cp[k].gy;
    p->x = p->xprev = nx; p->y = p->yprev = ny;
    if (coll_place(p, nx, ny, o_coll) && a) place_near(p, a);
    cp[k].ghost = 0; p->visible = 1;
    ivs(p, Sm_morto, 0); ivs(p, Sm_morte_t, 0); ivs(p, Sm_mz, 0); ivs(p, Sm_mang, 0); ivs(p, Sm_msx, 1); ivs(p, Sm_msy, 1);
    real mh = ivr(p, Sm_max_hp, 3); real h = ceilf(mh / 2); if (h < 1) h = 1;
    ivs(p, Sm_hp, h); ivs(p, Sm_invenc, 1); ivs(p, Sm_invt, 120);
    if (spr_idle >= 0) p->sprite = spr_idle;
    p->image_speed = 1; p->image_index = 0; p->alpha = 1; p->blend = 0xFFFFFF;
    gun_on(k);
}

void coop_reset(void) {
    memset(cp, 0, sizeof cp); cp_active = 0; g_gameover = 0; boss_seen = 0; g_p2_req = 0; cp_lastroom = -1;
    memset(cp_px, 0, sizeof cp_px); memset(cp_py, 0, sizeof cp_py);
}

void coop_update(void) {
    coop_ids();
    if (o_player < 0) return;
    Inst *pl[2] = { pad_obj(o_player, 0), pad_obj(o_player, 1) };
    /* entrada do jogador 2 (Bolinha no controle 2) */
    if (g_p2_req) {
        g_p2_req = 0;
        if (!cp_active && pl[0] && !is_dead(pl[0]) && o_arma >= 0) {
            Inst *p2 = coop_spawn(o_player, 1, pl[0]->x, pl[0]->y);
            if (p2) {
                place_near(p2, pl[0]);
                coop_spawn(o_arma, 1, p2->x, p2->y);
                if (o_mira >= 0) coop_spawn(o_mira, 1, 0, 0);
                cp_active = 1; pl[1] = p2; cp_lastroom = g_room;
            }
        }
    }
    if (!cp_active) {
        /* sozinho: Game Over quando o jogador morre e a animacao termina */
        g_gameover = (pl[0] && is_dead(pl[0]) && ivr(pl[0], Sm_morte_t, 0) >= 60);
        return;
    }
    /* mira do jogador 2 precisa existir em cada sala */
    if (o_mira >= 0 && !pad_obj(o_mira, 1) && pad_obj(o_mira, 0)) coop_spawn(o_mira, 1, 0, 0);
    /* troca de sala ou porta: reposiciona quem ficou longe */
    int moved = (g_room != cp_lastroom); cp_lastroom = g_room;
    for (int k = 0; k < 2; k++) if (pl[k] && pl[k]->x > -1000) {
        real dx = pl[k]->x - cp_px[k], dy = pl[k]->y - cp_py[k];
        if (dx * dx + dy * dy > 150.0f * 150.0f && (cp_px[k] != 0 || cp_py[k] != 0)) moved = 1;
    }
    if (moved) {
        Inst *anc = (pl[0] && !is_dead(pl[0]) && !cp[0].ghost) ? pl[0] : (pl[1] && !is_dead(pl[1]) && !cp[1].ghost) ? pl[1] : NULL;
        if (anc) {
            for (int k = 0; k < 2; k++) {
                if (!pl[k] || pl[k] == anc) continue;
                if (cp[k].ghost) { cp[k].gx = anc->x; cp[k].gy = anc->y; }
                else if (!is_dead(pl[k])) place_near(pl[k], anc);
            }
        }
    }
    /* mortes, fantasmas e arma */
    for (int k = 0; k < 2; k++) {
        Inst *p = pl[k]; if (!p) continue;
        Inst *o = pl[1 - k];
        int dead = is_dead(p);
        if (dead || cp[k].ghost) {
            gun_off(k);
            Inst *m = pad_obj(o_mira, k); if (m) m->visible = 0;
        } else { Inst *m = pad_obj(o_mira, k); if (m) m->visible = 1; }
        int o_alive = o && !is_dead(o) && !cp[1 - k].ghost;
        if (dead && !cp[k].ghost && o_alive && ivr(p, Sm_morte_t, 0) >= 50) {
            cp[k].ghost = 1; cp[k].gx = p->x; cp[k].gy = p->y;
        }
        if (cp[k].ghost) {
            p->x = p->xprev = -4000; p->visible = 0;
            Input *in = k ? &g_in2 : &g_in;
            real mx = (real)((in->key[KEY_D] ? 1 : 0) - (in->key[KEY_A] ? 1 : 0)), my = (real)((in->key[KEY_S] ? 1 : 0) - (in->key[KEY_W] ? 1 : 0));
            if (mx != 0 && my != 0) { mx *= 0.7071f; my *= 0.7071f; }
            cp[k].gx += mx * 2.2f; cp[k].gy += my * 2.2f;
            real rw = (real)G.rooms[g_room].w, rh = (real)G.rooms[g_room].h;
            if (cp[k].gx < 8) cp[k].gx = 8;
            if (cp[k].gy < 8) cp[k].gy = 8;
            if (cp[k].gx > rw - 8) cp[k].gx = rw - 8;
            if (cp[k].gy > rh - 8) cp[k].gy = rh - 8;
        }
    }
    for (int k = 0; k < 2; k++) if (pl[k] && pl[k]->x > -1000) { cp_px[k] = pl[k]->x; cp_py[k] = pl[k]->y; }
    /* chefe morreu: os fantasmas voltam */
    if (o_boss >= 0) {
        Inst *b[32]; int n = gather_objs(o_boss, b, 32), alive = 0;
        for (int i = 0; i < n; i++) if (ivr(b[i], Sm_hp, 0) > 0) alive++;
        if (alive > 0) boss_seen = 1;
        else if (boss_seen) { boss_seen = 0; for (int k = 0; k < 2; k++) if (cp[k].ghost) coop_revive(k); }
    }
    /* Game Over: ninguem de pe */
    int alive_any = 0, all_done = 1;
    for (int k = 0; k < 2; k++) {
        Inst *p = pl[k]; if (!p || cp[k].ghost) continue;
        if (!is_dead(p)) alive_any = 1;
        else if (ivr(p, Sm_morte_t, 0) < 60) all_done = 0;
    }
    g_gameover = (!alive_any && all_done);
}

/* ---- desenho ---- */
Sprite *p2_variant(Sprite *s) {
    if (!p2map) return s;
    int i = (int)(s - G.sprites);
    if (i < 0 || i >= G.nsprites || p2map[i] < 0) return s;
    return &G.sprites[p2map[i]];
}
static void hue_rot(uint8_t *o, const uint8_t *p, int n, float deg) {
    for (int i = 0; i < n; i++) {
        float r = p[4 * i] / 255.0f, g = p[4 * i + 1] / 255.0f, b = p[4 * i + 2] / 255.0f;
        float mx = fmaxf(r, fmaxf(g, b)), mn = fminf(r, fminf(g, b)), d = mx - mn, h = 0;
        if (d > 1e-5f) {
            if (mx == r) h = fmodf((g - b) / d, 6.0f); else if (mx == g) h = (b - r) / d + 2.0f; else h = (r - g) / d + 4.0f;
            h *= 60.0f; if (h < 0) h += 360.0f;
        }
        float s = mx > 0 ? d / mx : 0, v = mx;
        h = fmodf(h + deg, 360.0f);
        float c = v * s, x = c * (1.0f - fabsf(fmodf(h / 60.0f, 2.0f) - 1.0f)), m = v - c, rr, gg, bb;
        int hi = (int)(h / 60.0f) % 6;
        switch (hi) { case 0: rr = c; gg = x; bb = 0; break; case 1: rr = x; gg = c; bb = 0; break; case 2: rr = 0; gg = c; bb = x; break;
                      case 3: rr = 0; gg = x; bb = c; break; case 4: rr = x; gg = 0; bb = c; break; default: rr = c; gg = 0; bb = x; break; }
        o[4 * i] = (uint8_t)((rr + m) * 255.0f + 0.5f); o[4 * i + 1] = (uint8_t)((gg + m) * 255.0f + 0.5f);
        o[4 * i + 2] = (uint8_t)((bb + m) * 255.0f + 0.5f); o[4 * i + 3] = p[4 * i + 3];
    }
}
void build_p2_variants(void) {
    if (p2map) return;
    int n0 = G.nsprites, k = 0;
    uint8_t *sel = (uint8_t *)calloc((size_t)n0 + 1, 1);
    for (int i = 0; i < n0; i++) {
        const char *nm = G.sprites[i].name; if (!nm || G.sprites[i].nframes <= 0) continue;
        if ((!strncmp(nm, "spr_player", 10) && strncmp(nm, "spr_player2", 11)) || !strncmp(nm, "spr_gun", 7) || !strcmp(nm, "spr_mira")) { sel[i] = 1; k++; }
    }
    int *map = (int *)malloc(((size_t)n0 + 1) * sizeof(int));
    for (int i = 0; i < n0; i++) map[i] = -1;
    G.sprites = (Sprite *)realloc(G.sprites, (size_t)(n0 + k) * sizeof(Sprite));
    int j = n0;
    for (int i = 0; i < n0; i++) if (sel[i]) {
        Sprite *d = &G.sprites[j]; *d = G.sprites[i];
        d->frames = (Frame *)malloc((size_t)d->nframes * sizeof(Frame)); memcpy(d->frames, G.sprites[i].frames, (size_t)d->nframes * sizeof(Frame));
        for (int f = 0; f < d->nframes; f++) {
            Frame *fr = &d->frames[f]; fr->gfx = NULL;
            if (fr->pal && fr->ncol) { uint8_t *np = (uint8_t *)malloc((size_t)fr->ncol * 4); hue_rot(np, fr->pal, fr->ncol, 215.0f); fr->pal = np; }
        }
        map[i] = j++;
    }
    G.nsprites = n0 + k; free(sel); p2map = map;
}

void coop_outline(Inst *in) {
    coop_ids();
    if (!cp_active || in->obj != o_player || cp[in->pad].ghost || in->sprite < 0 || in->sprite >= G.nsprites) return;
    Sprite *sp = &G.sprites[in->sprite]; if (sp->nframes <= 0) return;
    int f = (int)floorf(in->image_index) % sp->nframes; if (f < 0) f += sp->nframes;
    real xs = in->xscale * ivr(in, Sm_msx, 1), ys = in->yscale * ivr(in, Sm_msy, 1);
    real yy = in->y - ivr(in, Sm_mz, 0), rot = ivr(in, Sm_incl, 0) + ivr(in, Sm_mang, 0);
    static const int d[4][2] = { {-1,0},{1,0},{0,-1},{0,1} };
    g_cur_pad = in->pad;
    gfx_set_fog(1, in->pad ? 0xFFE600u : 0x00D7FFu);
    for (int j = 0; j < 4; j++) eng_draw_sprite(sp, f, in->x + d[j][0], yy + d[j][1], xs, ys, rot, 0xFFFFFF, in->alpha);
    gfx_set_fog(0, 0);
    g_cur_pad = 0;
}
void coop_ghosts_draw(void) {
    coop_ids();
    if (!cp_active || spr_ghost < 0) return;
    Sprite *sp = &G.sprites[spr_ghost]; if (sp->nframes <= 0) return;
    int f = (int)(g_frame / 5) % sp->nframes;
    for (int k = 0; k < 2; k++) if (cp[k].ghost) {
        real bob = sinf((real)g_frame * 0.09f) * 3.0f, x = cp[k].gx, y = cp[k].gy + bob;
        static const int d[4][2] = { {-1,0},{1,0},{0,-1},{0,1} };
        gfx_set_fog(1, k ? 0xFFE600u : 0x00D7FFu);
        for (int j = 0; j < 4; j++) eng_draw_sprite(sp, f, x + d[j][0], y + d[j][1], 2, 2, 0, 0xFFFFFF, 0.8f);
        gfx_set_fog(0, 0);
        eng_draw_sprite(sp, f, x, y, 2, 2, 0, k ? 0xFFB070u : 0xFFFFFFu, 0.75f);
    }
}
void coop_hud_begin(Inst *in) {
    coop_ids();
    real s = ivr(in, Sm_vscale, 1);
    g_hud_dx = (int)(1024.0f - 100.0f - 210.0f * s); g_hud_dy = 0;
}
int eng_pad_pos(int pad, float *x, float *y) {
    coop_ids();
    if (cp_active && cp[pad].ghost) { *x = (float)cp[pad].gx; *y = (float)cp[pad].gy; return 1; }
    Inst *p = pad_obj(o_player, pad); if (!p) return 0;
    *x = (float)p->x; *y = (float)p->y; return 1;
}
static void gm_text(const char *s, float x, float y, float cell, uint32_t col) {
    static const struct { char c; const char *p; } G3[] = {
        {'A',"010101111101101"},{'C',"011100100100011"},{'E',"111100110100111"},{'G',"011100101101011"},{'I',"111010010010111"},
        {'L',"100100100100111"},{'M',"101111111101101"},{'N',"110101101101101"},{'O',"010101101101010"},{'P',"110101110100100"},
        {'R',"110101110101101"},{'S',"011100010001110"},{'T',"111010010010010"},{'V',"101101101101010"} };
    for (; *s; s++, x += cell * 4) {
        for (unsigned g = 0; g < sizeof G3 / sizeof G3[0]; g++) if (G3[g].c == *s)
            for (int r = 0; r < 5; r++) for (int q = 0; q < 3; q++)
                if (G3[g].p[r * 3 + q] == '1') gfx_rect(x + q * cell, y + r * cell, x + (q + 1) * cell, y + (r + 1) * cell, col, 1.0f, 0);
    }
}
extern int g_pad2_state;
void coop_draw_gui(void) {
    { static int tag_t; if (tag_t < 600) { tag_t++; gm_text("VERSAO NOVA", 20, 740, 3, 0x00FF00); gm_text(g_pad2_state == 2 ? "CONTROLE PRONTO" : g_pad2_state == 1 ? "CONTROLE SEM RESPOSTA" : "CONTROLE SEM PORTA", 250, 740, 3, g_pad2_state == 2 ? 0x00FF00 : 0x3030FF); } }
    if (!g_gameover) return;
    gfx_rect(0, 0, 1024, 768, 0x000000, 0.6f, 0);
    gm_text("GAME OVER", 260, 250, 14, 0x3030FF);
    gm_text("PRESSIONE SELECT PARA REINICIAR", 140, 420, 6, 0xFFFFFF);
}
'''
    open(p,'w').write(s)

p='src/builtins.c'; b=open(p).read()
if 'coop_pobj' not in b:
    old="for (int i = 0; i < m; i++) inst_deactivate(t[i]); return V_undef(); }\nBI(instance_deactivate_all)"
    assert old in b
    b=b.replace(old,"for (int i = 0; i < m; i++) { if (g_cur_inst && t[i]->pad != g_cur_inst->pad && coop_pobj(t[i]) && coop_pobj(g_cur_inst)) continue; inst_deactivate(t[i]); } return V_undef(); }\nBI(instance_deactivate_all)",1)
    open(p,'w').write(b)

p='src/main_ps2.c'; m=open(p).read()
if 'poll_pad2' not in m:
    old="static void pad_setup(void) {"
    assert old in m
    m=m.replace(old,"static char pad_buf2[256] __attribute__((aligned(64)));\nstatic int pad2_ok, pad2_locked;\n"+old,1)
    old="    padSetMainMode(0, 0, PAD_MMODE_DUALSHOCK, PAD_MMODE_LOCK);\n    pad_ok = 1;\n}"
    assert old in m
    m=m.replace(old,"    padSetMainMode(0, 0, PAD_MMODE_DUALSHOCK, PAD_MMODE_LOCK);\n    pad_ok = 1;\n    if (padPortOpen(1, 0, pad_buf2) != 0) pad2_ok = 1;\n}",1)
    a=m.index("extern int g_prof_on;\nstatic void poll_pad(void) {"); b2=m.index("static void stage(")
    m=m[:a]+r'''extern int g_prof_on;
extern int eng_pad_pos(int pad, float *x, float *y);
static float aim2x = 0, aim2y = -1, free2x = 512, free2y = 384;
static void fill_input(Input *in, unsigned int btn, float lx, float ly) {
    const float dz = 0.30f;
    in->key[KEY_W] = (ly < -dz) || (btn & PAD_UP);
    in->key[KEY_S] = (ly > dz) || (btn & PAD_DOWN);
    in->key[KEY_A] = (lx < -dz) || (btn & PAD_LEFT);
    in->key[KEY_D] = (lx > dz) || (btn & PAD_RIGHT);
    in->key[KEY_UP] = in->key[KEY_W]; in->key[KEY_DOWN] = in->key[KEY_S];
    in->key[KEY_LEFT] = in->key[KEY_A]; in->key[KEY_RIGHT] = in->key[KEY_D];
    in->key[KEY_SPACE] = (btn & PAD_CROSS) ? 1 : 0;
    in->key[KEY_SHIFT] = (btn & PAD_SQUARE) ? 1 : 0;
    in->mb[0] = (btn & (PAD_R1 | PAD_R2)) ? 1 : 0;
    in->mb[1] = (btn & (PAD_L1 | PAD_L2)) ? 1 : 0;
}
/* mira estilo "twin stick": a mira fica a uma distancia fixa do jogador na direcao do analogico direito */
static void set_aim(Input *in, int pad, float rx, float ry, float *adx, float *ady, float *fx, float *fy) {
    float mag = sqrtf(rx * rx + ry * ry), px, py;
    if (eng_pad_pos(pad, &px, &py)) {
        if (mag > 0.35f) { *adx = rx / mag; *ady = ry / mag; }
        float wx = px + *adx * 150.0f, wy = py - 6.0f + *ady * 150.0f;
        in->mouse_x = (wx - cam_x) * (1024.0f / cam_w); in->mouse_y = (wy - cam_y) * (768.0f / cam_h);
    } else {
        if (mag > 0.2f) { *fx += rx * 14.0f; *fy += ry * 14.0f; }
        if (*fx < 0) { *fx = 0; }
        if (*fx > 1023) { *fx = 1023; }
        if (*fy < 0) { *fy = 0; }
        if (*fy > 767) { *fy = 767; }
        in->mouse_x = *fx; in->mouse_y = *fy;
    }
}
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
    fill_input(&g_in, btn, lx, ly);
    g_in.key[KEY_R] = (btn & PAD_SELECT) ? 1 : 0;          /* Select: reiniciar */
    g_in.key[KEY_ENTER] = (btn & PAD_START) ? 1 : 0;
    g_in.key[KEY_F] = 0; g_in.key[KEY_P] = 0;
    { static int tri_prev; int tri = (btn & PAD_TRIANGLE) ? 1 : 0; if (tri && !tri_prev) g_prof_on ^= 1; tri_prev = tri; }
    set_aim(&g_in, 0, rx, ry, &aim_dx, &aim_dy, &free_cx, &free_cy);
}
/* controle 2: Bolinha entra no jogo; mesmos botoes do controle 1 */
int g_pad2_state;
static void poll_pad2(void) {
    struct padButtonStatus b;
    memset(&g_in2, 0, sizeof g_in2);
    if (!pad2_ok) { g_pad2_state = 0; return; }
    int st = padGetState(1, 0);
    if (st != PAD_STATE_STABLE && st != PAD_STATE_FINDCTP1) { g_pad2_state = 1; return; }
    g_pad2_state = 2;
    if (!pad2_locked) { padSetMainMode(1, 0, PAD_MMODE_DUALSHOCK, PAD_MMODE_LOCK); pad2_locked = 1; }
    if (padRead(1, 0, &b) == 0) return;
    unsigned int btn = 0xffff ^ b.btns;
    float lx = ((int)b.ljoy_h - 128) / 128.0f, ly = ((int)b.ljoy_v - 128) / 128.0f;
    float rx = ((int)b.rjoy_h - 128) / 128.0f, ry = ((int)b.rjoy_v - 128) / 128.0f;
    fill_input(&g_in2, btn, lx, ly);
    if (btn & PAD_SELECT) g_in.key[KEY_R] = 1;             /* Select de qualquer controle reinicia */
    { static int ci_prev; int ci = (btn & PAD_CIRCLE) ? 1 : 0; if (ci && !ci_prev) g_p2_req = 1; ci_prev = ci; }
    set_aim(&g_in2, 1, rx, ry, &aim2x, &aim2y, &free2x, &free2y);
}

'''+m[b2:]
    old="        poll_pad();\n"
    assert m.count(old)==1
    m=m.replace(old,"        poll_pad(); poll_pad2();\n",1)
    open(p,'w').write(m)
