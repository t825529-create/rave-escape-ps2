#FIXVER 6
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


# ===================== FIX 6: co-op (itens por jogador, bala azul, portas, fantasma, Game Over), moedas, municao, lojas, escada, desempenho =====================
import base64 as _b64, zlib as _zl, subprocess as _sp
if 'gml_patches_apply' not in open('src/engine.c').read():
    _B = (
        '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'
    )
    open('fix6.patch', 'wb').write(_zl.decompress(_b64.b64decode(_B)))
    _r = _sp.run(['patch', '-p1', '--no-backup-if-mismatch', '-i', 'fix6.patch'], capture_output=True, text=True)
    print(_r.stdout, _r.stderr)
    assert _r.returncode == 0, 'falha ao aplicar o fix6'
    assert 'gml_patches_apply' in open('src/engine.c').read()
