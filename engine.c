/* engine.c - instancias, salas, eventos, colisao, loop de jogo */
#include "gml.h"
#include "engine.h"
#include <math.h>
#include <stdarg.h>


Input g_in;
int g_room = -1, g_frame = 0, g_pending_room = -1;
static int quit_flag, restart_flag;
real cam_x, cam_y, cam_w = 512, cam_h = 384;
static real port_w = 1024, port_h = 768;
real g_sc = 1, g_ox = 0, g_oy = 0;
uint8_t g_kdown[KEY__N], g_kpress[KEY__N], g_krel[KEY__N], g_kprev[KEY__N];
uint8_t g_mdown[3], g_mpress[3], g_mrel[3], g_mprev[3];
real g_mouse_x, g_mouse_y;
uint32_t g_time_ms; int g_fps = 60;

#define PI_F 3.14159265f
#define DEG(r) ((r) * 180.0f / PI_F)
#define RAD(d) ((d) * PI_F / 180.0f)

/* ---------------- variaveis embutidas ---------------- */
enum { BV_x = 1, BV_y, BV_xprevious, BV_yprevious, BV_xstart, BV_ystart, BV_hspeed, BV_vspeed, BV_speed, BV_direction,
       BV_friction, BV_gravity, BV_gravity_direction, BV_sprite_index, BV_image_index, BV_image_speed, BV_image_xscale,
       BV_image_yscale, BV_image_angle, BV_image_alpha, BV_image_blend, BV_depth, BV_visible, BV_solid, BV_persistent,
       BV_mask_index, BV_id, BV_object_index, BV_bbox_left, BV_bbox_right, BV_bbox_top, BV_bbox_bottom, BV_sprite_width,
       BV_sprite_height, BV_sprite_xoffset, BV_sprite_yoffset, BV_image_number, BV_layer, BV_alarm, BV__END };
static const char *bv_names[] = { "", "x", "y", "xprevious", "yprevious", "xstart", "ystart", "hspeed", "vspeed", "speed", "direction",
    "friction", "gravity", "gravity_direction", "sprite_index", "image_index", "image_speed", "image_xscale",
    "image_yscale", "image_angle", "image_alpha", "image_blend", "depth", "visible", "solid", "persistent",
    "mask_index", "id", "object_index", "bbox_left", "bbox_right", "bbox_top", "bbox_bottom", "sprite_width",
    "sprite_height", "sprite_xoffset", "sprite_yoffset", "image_number", "layer", "alarm" };
int NBV;
static int S_view_camera, S_view_wport, S_view_hport, S_view_xport, S_view_yport, S_view_visible, S_view_xview, S_view_yview, S_view_wview, S_view_hview;
static int S_mouse_x, S_mouse_y, S_current_time, S_room, S_room_width, S_room_height, S_room_speed, S_fps, S_fps_real, S_view_enabled,
           S_instance_count, S_delta_time, S_application_surface, S_argument_count, S_keyboard_lastkey, S_event_data;

static real sprw(Inst *in) { int s = in->sprite; return s >= 0 ? G.sprites[s].w * fabsf(in->xscale) : 0; }
static real sprh(Inst *in) { int s = in->sprite; return s >= 0 ? G.sprites[s].h * fabsf(in->yscale) : 0; }

static void recompute_dir(Inst *in) {
    real s2 = in->hspd * in->hspd + in->vspd * in->vspd;
    in->spd = sqrtf(s2);
    if (s2 > 1e-10f) { real d = DEG(atan2f(-in->vspd, in->hspd)); if (d < 0) d += 360; in->dir = d; }
}
void inst_set_speed(Inst *in, real spd) { in->spd = spd; in->hspd = spd * cosf(RAD(in->dir)); in->vspd = -spd * sinf(RAD(in->dir)); }
void inst_set_dir(Inst *in, real dir) { in->dir = dir; in->hspd = in->spd * cosf(RAD(dir)); in->vspd = -in->spd * sinf(RAD(dir)); }
void inst_set_hv(Inst *in, real h, real v) { in->hspd = h; in->vspd = v; recompute_dir(in); }

Value builtin_var_get(Inst *in, int id) {
    real l, t, r, b;
    switch (id) {
    case BV_x: return V_real(in->x); case BV_y: return V_real(in->y);
    case BV_xprevious: return V_real(in->xprev); case BV_yprevious: return V_real(in->yprev);
    case BV_xstart: return V_real(in->xstart); case BV_ystart: return V_real(in->ystart);
    case BV_hspeed: return V_real(in->hspd); case BV_vspeed: return V_real(in->vspd);
    case BV_speed: return V_real(in->spd); case BV_direction: return V_real(in->dir);
    case BV_friction: return V_real(in->friction); case BV_gravity: return V_real(in->gravity); case BV_gravity_direction: return V_real(in->gravdir);
    case BV_sprite_index: return V_real((real)in->sprite); case BV_image_index: return V_real(in->image_index);
    case BV_image_speed: return V_real(in->image_speed); case BV_image_xscale: return V_real(in->xscale); case BV_image_yscale: return V_real(in->yscale);
    case BV_image_angle: return V_real(in->angle); case BV_image_alpha: return V_real(in->alpha); case BV_image_blend: return V_real((real)in->blend);
    case BV_depth: return V_real((real)in->depth); case BV_visible: return V_bool(in->visible); case BV_solid: return V_bool(in->solid);
    case BV_persistent: return V_bool(in->persistent); case BV_mask_index: return V_real((real)in->mask);
    case BV_id: return V_real((real)in->id); case BV_object_index: return V_real((real)in->obj);
    case BV_bbox_left: case BV_bbox_right: case BV_bbox_top: case BV_bbox_bottom:
        if (!inst_bbox_at(in, in->x, in->y, &l, &t, &r, &b)) { l = r = in->x; t = b = in->y; }
        return V_real(id == BV_bbox_left ? l : id == BV_bbox_right ? r : id == BV_bbox_top ? t : b);
    case BV_sprite_width: return V_real(sprw(in)); case BV_sprite_height: return V_real(sprh(in));
    case BV_sprite_xoffset: return V_real(in->sprite >= 0 ? (real)G.sprites[in->sprite].xo : 0);
    case BV_sprite_yoffset: return V_real(in->sprite >= 0 ? (real)G.sprites[in->sprite].yo : 0);
    case BV_image_number: return V_real(in->sprite >= 0 ? (real)G.sprites[in->sprite].nframes : 0);
    case BV_layer: return V_real((real)in->layer);
    }
    return V_undef();
}
void builtin_var_set(Inst *in, int id, Value v) {
    real r = V_toreal(v);
    switch (id) {
    case BV_x: in->x = r; break; case BV_y: in->y = r; break;
    case BV_xprevious: in->xprev = r; break; case BV_yprevious: in->yprev = r; break;
    case BV_xstart: in->xstart = r; break; case BV_ystart: in->ystart = r; break;
    case BV_hspeed: in->hspd = r; recompute_dir(in); break;
    case BV_vspeed: in->vspd = r; recompute_dir(in); break;
    case BV_speed: inst_set_speed(in, r); break;
    case BV_direction: inst_set_dir(in, r); break;
    case BV_friction: in->friction = r; break; case BV_gravity: in->gravity = r; break; case BV_gravity_direction: in->gravdir = r; break;
    case BV_sprite_index: in->sprite = (int)r; break;
    case BV_image_index: in->image_index = r; break; case BV_image_speed: in->image_speed = r; break;
    case BV_image_xscale: in->xscale = r; break; case BV_image_yscale: in->yscale = r; break;
    case BV_image_angle: in->angle = r; break; case BV_image_alpha: in->alpha = r; break;
    case BV_image_blend: in->blend = (uint32_t)(int)r & 0xFFFFFF; break;
    case BV_depth: in->depth = (int)r; break;
    case BV_visible: in->visible = V_truth(v); break; case BV_solid: in->solid = V_truth(v); break;
    case BV_persistent: in->persistent = V_truth(v); break;
    case BV_mask_index: in->mask = (int)r; break;
    case BV_layer: in->layer = (int)r; break;
    default: break;
    }
}

Value global_builtin_get(int sym, int *found) {
    *found = 1;
    if (sym == S_mouse_x) return V_real(g_mouse_x);
    if (sym == S_mouse_y) return V_real(g_mouse_y);
    if (sym == S_current_time) return V_real((real)(g_time_ms & 0xFFFFFF));
    if (sym == S_room) return V_real((real)g_room);
    if (sym == S_room_width) return V_real((real)G.rooms[g_room].w);
    if (sym == S_room_height) return V_real((real)G.rooms[g_room].h);
    if (sym == S_room_speed) return V_real((real)G.game_speed);
    if (sym == S_fps || sym == S_fps_real) return V_real((real)g_fps);
    if (sym == S_view_enabled) return V_bool(G.rooms[g_room].view_enabled);
    if (sym == S_instance_count) return V_real((real)g_ninst);
    if (sym == S_delta_time) return V_real(1000000.0f / 60);
    if (sym == S_application_surface) return V_real(-1);
    if (sym == S_keyboard_lastkey) return V_real(0);
    *found = 0; return V_undef();
}
void global_builtin_set(int sym, Value v, int *found) { (void)sym; (void)v; *found = 0; }

/* alarm[i], view_*[i] */
Value eng_member_base(Node *n, Ctx *c);

int eng_special_index_get(Node *base, Ctx *c, Value idx, Value *out) {
    int sym = base->sym; int i = (int)V_toreal(idx);
    if (base->k == N_VAR) {
        if (sym == BV_alarm) { Inst *in = c->self ? c->self->inst : NULL; if (!in || i < 0 || i >= NALARM) { *out = V_real(-1); return 1; } *out = V_real((real)in->alarm[i]); return 1; }
        if (sym == S_view_camera) { *out = V_real(0); return 1; }
        if (sym == S_view_wport) { *out = V_real(port_w); return 1; }
        if (sym == S_view_hport) { *out = V_real(port_h); return 1; }
        if (sym == S_view_xport || sym == S_view_yport) { *out = V_real(0); return 1; }
        if (sym == S_view_visible) { *out = V_bool(G.rooms[g_room].view_enabled); return 1; }
        if (sym == S_view_xview) { *out = V_real(cam_x); return 1; }
        if (sym == S_view_yview) { *out = V_real(cam_y); return 1; }
        if (sym == S_view_wview) { *out = V_real(cam_w); return 1; }
        if (sym == S_view_hview) { *out = V_real(cam_h); return 1; }
    } else if (base->k == N_MEMBER && sym == BV_alarm) {
        Value ov = eng_member_base(base, c); Struct *s = eng_value_to_struct(ov);
        if (s && s->inst && i >= 0 && i < NALARM) { *out = V_real((real)s->inst->alarm[i]); return 1; }
        *out = V_real(-1); return 1;
    }
    return 0;
}
int eng_special_index_set(Node *base, Ctx *c, Value idx, Value v) {
    int sym = base->sym; int i = (int)V_toreal(idx);
    if (base->k == N_VAR && sym == BV_alarm) { Inst *in = c->self ? c->self->inst : NULL; if (in && i >= 0 && i < NALARM) in->alarm[i] = (int)V_toreal(v); return 1; }
    if (base->k == N_MEMBER && sym == BV_alarm) {
        Value ov = eng_member_base(base, c); Struct *s = eng_value_to_struct(ov);
        if (s && s->inst && i >= 0 && i < NALARM) s->inst->alarm[i] = (int)V_toreal(v);
        return 1;
    }
    return 0;
}

/* ---------------- instancias ---------------- */
Inst **g_inst; int g_ninst, cap_inst;
Inst **g_deact; int g_ndeact, cap_deact;
static Inst **dead_list; static int ndead, cap_dead;
static int *obj_desc_start; static int *obj_desc; /* descendentes por objeto (inclui ele proprio) */
static int next_id = 100000;
static Inst **idhash; static int idhash_cap;
static int *evbase; static FuncDef **evfn;

int obj_is_a(int obj, int anc) {
    for (int g = 0; obj >= 0 && g < 16; g++) { if (obj == anc) return 1; obj = G.objects[obj].parent; }
    return 0;
}
static void idhash_put(Inst *in) {
    if (!idhash_cap) { idhash_cap = 4096; idhash = (Inst **)calloc(idhash_cap, sizeof(Inst *)); }
    uint32_t p = ((uint32_t)in->id * 2654435761u) % idhash_cap;
    in->hnext = idhash[p]; idhash[p] = in;
}
static void idhash_del(Inst *in) {
    uint32_t p = ((uint32_t)in->id * 2654435761u) % idhash_cap;
    Inst **pp = &idhash[p];
    while (*pp) { if (*pp == in) { *pp = in->hnext; return; } pp = &(*pp)->hnext; }
}
Inst *inst_by_id(int id) {
    if (!idhash_cap) return NULL;
    uint32_t p = ((uint32_t)id * 2654435761u) % idhash_cap;
    for (Inst *i = idhash[p]; i; i = i->hnext) if (i->id == id) return i;
    return NULL;
}
typedef struct { Inst **a; int n, cap; } IList;
static IList *ol;
static void il_add(IList *l, Inst *in) { if (l->n >= l->cap) { l->cap = l->cap ? l->cap * 2 : 8; l->a = (Inst **)realloc(l->a, l->cap * sizeof(Inst *)); } l->a[l->n++] = in; }
static void il_del(IList *l, Inst *in) { for (int i = 0; i < l->n; i++) if (l->a[i] == in) { memmove(&l->a[i], &l->a[i + 1], (l->n - i - 1) * sizeof(Inst *)); l->n--; return; } }
int engine_inst_count(void) { return g_ninst; }
Inst *engine_inst_at(int i) { return g_inst[i]; }

/* ---------------- eventos ---------------- */
enum { EV_CREATE, EV_DESTROY, EV_STEP_BEGIN, EV_STEP, EV_STEP_END, EV_DRAW, EV_DRAW_GUI, EV_DRAW_BEGIN, EV_DRAW_END,
       EV_DRAWGUI_BEGIN, EV_DRAWGUI_END, EV_ANIM_END, EV_ROOM_START, EV_ALARM0, EV__N = EV_ALARM0 + NALARM };
typedef struct EvRef { EventDef *e; int fo; } EvRef;
static EvRef *evtab;   /* [obj*EV__N + slot] */
typedef struct CollRef { int target; EventDef *e; int fo; } CollRef;
static CollRef **collev; static int *ncollev;

static EventDef *find_event(int obj, int type, int num, int coll, int *fo) {
    for (int g = 0; obj >= 0 && g < 16; g++) {
        Object *o = &G.objects[obj];
        for (int i = 0; i < o->nevents; i++) {
            EventDef *e = &o->events[i];
            if (e->type == type && e->num == num && (type != 4 || e->coll_obj == coll)) { *fo = obj; return e; }
        }
        obj = o->parent;
    }
    return NULL;
}
static void ev_slot_spec(int slot, int *type, int *num) {
    static const int tn[][2] = { {0,0},{1,0},{3,1},{3,0},{3,2},{8,0},{8,64},{8,72},{8,73},{8,74},{8,75},{7,7},{7,4} };
    if (slot < EV_ALARM0) { *type = tn[slot][0]; *num = tn[slot][1]; } else { *type = 2; *num = slot - EV_ALARM0; }
}
static FuncDef *ev_fn(int fo, EventDef *e) {
    int idx = evbase[fo] + (int)(e - G.objects[fo].events);
    if (!evfn[idx]) {
        char nm[160]; snprintf(nm, sizeof nm, "%s", e->src ? e->src : G.objects[fo].name);
        evfn[idx] = gml_compile(e->code, e->src ? e->src : G.objects[fo].name, 0);
        (void)nm;
    }
    return evfn[idx];
}
static void run_ev(Inst *in, EventDef *e, int fo, Inst *other) {
    if (!e->code || !e->code[0]) return;
    FuncDef *d = ev_fn(fo, e);
    gml_run_event_code(d, &in->s, other ? &other->s : NULL, fo, e->type, e->num, e->type == 4 ? e->coll_obj : -1);
}
static int run_slot(Inst *in, int slot, Inst *other) {
    EvRef *r = &evtab[in->obj * EV__N + slot];
    if (!r->e) return 0;
    run_ev(in, r->e, r->fo, other);
    return 1;
}
void eng_run_event(Inst *in, int type, int num, Inst *other) {
    int fo; EventDef *e = find_event(in->obj, type, num, -1, &fo);
    if (e) run_ev(in, e, fo, other);
}
int eng_event_inherited(Ctx *c) {
    if (c->ev_obj < 0 || !c->self || !c->self->inst) return 0;
    int parent = G.objects[c->ev_obj].parent;
    if (parent < 0) return 0;
    int fo; EventDef *e = find_event(parent, c->ev_type, c->ev_num, c->ev_coll, &fo);
    if (e) run_ev(c->self->inst, e, fo, c->other ? c->other->inst : NULL);
    return 1;
}

/* ---------------- criacao/destruicao ---------------- */
#define DECAL_MAX 400
static int decal_obj = -2;
Inst *inst_create(real x, real y, int depth, int obj) {
    if (obj < 0 || obj >= G.nobjects) { gml_warn("instance_create: objeto %d invalido", obj); return NULL; }
    Object *o = &G.objects[obj];
    Inst *in = (Inst *)gc_alloc_inst(sizeof(Inst));
    in->s.inst = in;
    in->id = next_id++; in->obj = obj;
    in->x = in->xprev = in->xstart = x; in->y = in->yprev = in->ystart = y;
    in->sprite = o->sprite; in->mask = o->mask >= 0 ? o->mask : -1;
    in->image_index = 0; in->image_speed = 1; in->xscale = in->yscale = 1; in->alpha = 1; in->blend = 0xFFFFFF;
    in->depth = depth; in->layer = -1; in->visible = o->visible; in->solid = o->solid; in->persistent = o->persistent;
    in->gravdir = 270; in->active = 1;
    for (int i = 0; i < NALARM; i++) in->alarm[i] = -1;
    if (g_ninst >= cap_inst) { cap_inst = cap_inst ? cap_inst * 2 : 256; g_inst = (Inst **)realloc(g_inst, cap_inst * sizeof(Inst *)); }
    g_inst[g_ninst++] = in;
    il_add(&ol[obj], in);
    idhash_put(in);
    if (obj == decal_obj && ol[obj].n > DECAL_MAX) inst_destroy(ol[obj].a[0]);   /* limite de manchas p/ o PS2 */
    return in;
}
void inst_run_create(Inst *in) {
    if (in->created) return;
    in->created = 1;
    run_slot(in, EV_CREATE, NULL);
}
void inst_destroy(Inst *in) {
    if (!in || in->dead) return;
    run_slot(in, EV_DESTROY, NULL);
    in->dead = 1;
    il_del(&ol[in->obj], in);
    idhash_del(in);
    if (ndead >= cap_dead) { cap_dead = cap_dead ? cap_dead * 2 : 64; dead_list = (Inst **)realloc(dead_list, cap_dead * sizeof(Inst *)); }
    dead_list[ndead++] = in;
}
static void compact_instances(void) {
    if (!ndead) return;
    int w = 0;
    for (int i = 0; i < g_ninst; i++) if (!g_inst[i]->dead) g_inst[w++] = g_inst[i];
    g_ninst = w; ndead = 0;
}
void inst_deactivate(Inst *in) {
    if (in->dead || !in->active) return;
    in->active = 0; il_del(&ol[in->obj], in);
    for (int i = 0; i < g_ninst; i++) if (g_inst[i] == in) { memmove(&g_inst[i], &g_inst[i + 1], (g_ninst - i - 1) * sizeof(Inst *)); g_ninst--; break; }
    if (g_ndeact >= cap_deact) { cap_deact = cap_deact ? cap_deact * 2 : 64; g_deact = (Inst **)realloc(g_deact, cap_deact * sizeof(Inst *)); }
    g_deact[g_ndeact++] = in;
}
void inst_activate_all(void) {
    for (int i = 0; i < g_ndeact; i++) {
        Inst *in = g_deact[i]; if (in->dead) continue;
        in->active = 1; il_add(&ol[in->obj], in);
        if (g_ninst >= cap_inst) { cap_inst *= 2; g_inst = (Inst **)realloc(g_inst, cap_inst * sizeof(Inst *)); }
        g_inst[g_ninst++] = in;
    }
    g_ndeact = 0;
}
void inst_deactivate_all(Inst *except) {
    int n = g_ninst; Inst **tmp = (Inst **)malloc((n + 1) * sizeof(Inst *)); memcpy(tmp, g_inst, n * sizeof(Inst *));
    for (int i = 0; i < n; i++) if (tmp[i] != except && !tmp[i]->dead) inst_deactivate(tmp[i]);
    free(tmp);
}

int match_obj(Inst *i, int spec) {
    if (i->dead) return 0;
    if (spec == -3) return 1;
    if (spec >= 100000) return i->id == spec;
    if (spec >= 0) return obj_is_a(i->obj, spec);
    return 0;
}
int gather_objs(int spec, Inst **out, int cap) {
    int n = 0;
    if (spec == -3) { for (int i = 0; i < g_ninst && n < cap; i++) if (!g_inst[i]->dead) out[n++] = g_inst[i]; return n; }
    if (spec >= 100000) { Inst *in = inst_by_id(spec); if (in && in->active && n < cap) out[n++] = in; return n; }
    if (spec >= 0 && spec < G.nobjects) {
        for (int d = obj_desc_start[spec]; d < obj_desc_start[spec + 1]; d++) {
            IList *l = &ol[obj_desc[d]];
            for (int i = 0; i < l->n && n < cap; i++) out[n++] = l->a[i];
        }
    }
    return n;
}

Struct *eng_value_to_struct(Value v) {
    if (v.t == T_STRUCT) return v.u.o;
    if (v.t != T_REAL) return NULL;
    int id = (int)v.u.r;
    if (id >= 100000) { Inst *in = inst_by_id(id); return in ? &in->s : NULL; }
    if (id >= 0 && id < G.nobjects) { Inst *o[1]; if (gather_objs(id, o, 1)) return &o[0]->s; }
    return NULL;
}
Value eng_self_value(Struct *s) {
    if (!s) return V_undef();
    if (s->inst) return V_real((real)s->inst->id);
    return V_struct_(s);
}
int eng_collect_with(Value v, Ctx *c, Struct **out, int cap) {
    int n = 0;
    if (v.t == T_STRUCT) { out[0] = v.u.o; return 1; }
    if (v.t != T_REAL) return 0;
    int id = (int)v.u.r;
    if (id == -1) { if (c->self) out[n++] = c->self; return n; }
    if (id == -2) { if (c->other) out[n++] = c->other; return n; }
    if (id == -4) return 0;
    Inst *tmp[512]; int m = gather_objs(id, tmp, cap < 512 ? cap : 512);
    for (int i = 0; i < m; i++) out[n++] = &tmp[i]->s;
    return n;
}

/* ---------------- colisao ---------------- */
int inst_bbox_at(Inst *in, real x, real y, real *l, real *t, real *r, real *b) {
    int si = in->mask >= 0 ? in->mask : in->sprite;
    if (si < 0 || si >= G.nsprites) return 0;
    if (in->bk_si != si + 1 || in->bk_xs != in->xscale || in->bk_ys != in->yscale) {
        Sprite *sp = &G.sprites[si];
        real xs = in->xscale, ys = in->yscale;
        real x1 = (sp->bl - sp->xo) * xs, x2 = (sp->br + 1 - sp->xo) * xs;
        real y1 = (sp->bt - sp->yo) * ys, y2 = (sp->bb + 1 - sp->yo) * ys;
        if (x1 > x2) { real q = x1; x1 = x2; x2 = q; }
        if (y1 > y2) { real q = y1; y1 = y2; y2 = q; }
        in->bk_si = si + 1; in->bk_xs = xs; in->bk_ys = ys; in->bk_l = x1; in->bk_r = x2; in->bk_t = y1; in->bk_b = y2;
    }
    *l = x + in->bk_l; *r = x + in->bk_r; *t = y + in->bk_t; *b = y + in->bk_b; return 1;
}
/* ---- mascaras de colisao precisas (pixel-perfect) para poucos sprites ---- */
static uint8_t *prec_flag;          /* por sprite: 1 = preciso */
static uint8_t ***prec_mask;        /* por sprite -> por frame -> bits (linhas de (w+7)/8 bytes) */
static void precise_init(void) {
    static const char *names[] = { "Sprite17", "Sprite17_1", "Sprite17_boss", "spr_inimigo", "spr_player_w", NULL };
    prec_flag = (uint8_t *)calloc(G.nsprites + 1, 1);
    prec_mask = (uint8_t ***)calloc(G.nsprites + 1, sizeof(uint8_t **));
    for (int i = 0; names[i]; i++) { int s = res_find_sprite(names[i]); if (s >= 0) prec_flag[s] = 1; }
}
static const uint8_t *prec_frame_mask(int si, int fr) {
    Sprite *sp = &G.sprites[si];
    if (!prec_mask[si]) prec_mask[si] = (uint8_t **)calloc(sp->nframes > 0 ? sp->nframes : 1, sizeof(uint8_t *));
    if (!prec_mask[si][fr]) {
        int stride = (sp->w + 7) / 8;
        uint8_t *m = (uint8_t *)calloc((size_t)stride * sp->h + 1, 1);
        Frame *f = &sp->frames[fr];
        if (f->tw > 0 && f->pix) for (int y = 0; y < f->th; y++) for (int x = 0; x < f->tw; x++) {
            if (f->pal[f->pix[y * f->tw + x] * 4 + 3] > 0) { int px = x + f->tx, py = y + f->ty; m[py * stride + (px >> 3)] |= (uint8_t)(1 << (px & 7)); }
        }
        prec_mask[si][fr] = m;
    }
    return prec_mask[si][fr];
}
static int inst_mask_sprite(Inst *in) { int si = in->mask >= 0 ? in->mask : in->sprite; return (si >= 0 && si < G.nsprites) ? si : -1; }
/* o ponto de mundo (wx,wy) e' solido na mascara da instancia (so chamado se o sprite e' preciso)? */
static int prec_solid(Inst *in, real ix, real iy, real wx, real wy) {
    int si = inst_mask_sprite(in); Sprite *sp = &G.sprites[si];
    if (in->xscale == 0 || in->yscale == 0 || sp->nframes <= 0) return 0;
    int u = (int)floorf((wx - ix) / in->xscale + sp->xo), v = (int)floorf((wy - iy) / in->yscale + sp->yo);
    if (u < 0 || v < 0 || u >= sp->w || v >= sp->h) return 0;
    int fr = (int)floorf(in->image_index) % sp->nframes; if (fr < 0) fr += sp->nframes;
    const uint8_t *m = prec_frame_mask(si, fr);
    return (m[v * ((sp->w + 7) / 8) + (u >> 3)] >> (u & 7)) & 1;
}
static int is_prec(Inst *in) { int si = inst_mask_sprite(in); return si >= 0 && prec_flag[si]; }

static int overlap_inst(Inst *a, real ax, real ay, Inst *b) {
    real l1, t1, r1, b1, l2, t2, r2, b2;
    if (!inst_bbox_at(a, ax, ay, &l1, &t1, &r1, &b1)) return 0;
    if (!inst_bbox_at(b, b->x, b->y, &l2, &t2, &r2, &b2)) return 0;
    if (!(l1 < r2 && r1 > l2 && t1 < b2 && b1 > t2)) return 0;
    int pa = is_prec(a), pb = is_prec(b);
    if (!pa && !pb) return 1;
    real l = l1 > l2 ? l1 : l2, r = r1 < r2 ? r1 : r2, t = t1 > t2 ? t1 : t2, bt = b1 < b2 ? b1 : b2;
    for (real y = floorf(t) + 0.5f; y < bt; y += 1.0f) for (real x = floorf(l) + 0.5f; x < r; x += 1.0f) {
        if (x < l || y < t) continue;
        if (pa && !prec_solid(a, ax, ay, x, y)) continue;
        if (pb && !prec_solid(b, b->x, b->y, x, y)) continue;
        return 1;
    }
    return 0;
}
static Inst *scratch_buf[2048];
Inst *coll_place(Inst *self, real x, real y, int spec) {
    Inst **tmp = scratch_buf; int n = gather_objs(spec, tmp, 2048);
    for (int i = 0; i < n; i++) { Inst *o = tmp[i]; if (o != self && overlap_inst(self, x, y, o)) return o; }
    return NULL;
}
int coll_list(Inst *self, real x, real y, int spec, Inst **out, int cap) {
    Inst **tmp = scratch_buf; int n = gather_objs(spec, tmp, 2048), m = 0;
    for (int i = 0; i < n && m < cap; i++) { Inst *o = tmp[i]; if (o != self && overlap_inst(self, x, y, o)) out[m++] = o; }
    return m;
}
Inst *coll_rect(real x1, real y1, real x2, real y2, int spec, Inst *notme) {
    if (x1 > x2) { real q = x1; x1 = x2; x2 = q; } if (y1 > y2) { real q = y1; y1 = y2; y2 = q; }
    Inst **tmp = scratch_buf; int n = gather_objs(spec, tmp, 2048);
    for (int i = 0; i < n; i++) {
        Inst *o = tmp[i]; if (o == notme) continue;
        real l, t, r, b; if (!inst_bbox_at(o, o->x, o->y, &l, &t, &r, &b)) continue;
        if (l <= x2 && r > x1 && t <= y2 && b > y1) return o;
    }
    return NULL;
}
Inst *coll_point(real x, real y, int spec, Inst *notme) {
    Inst **tmp = scratch_buf; int n = gather_objs(spec, tmp, 2048);
    for (int i = 0; i < n; i++) {
        Inst *o = tmp[i]; if (o == notme) continue;
        real l, t, r, b; if (!inst_bbox_at(o, o->x, o->y, &l, &t, &r, &b)) continue;
        if (x >= l && x < r && y >= t && y < b && (!is_prec(o) || prec_solid(o, o->x, o->y, x, y))) return o;
    }
    return NULL;
}
static int seg_rect(real x1, real y1, real x2, real y2, real l, real t, real r, real b) {
    real dx = x2 - x1, dy = y2 - y1, t0 = 0, t1 = 1;
    real p[4] = { -dx, dx, -dy, dy }, q[4] = { x1 - l, r - x1, y1 - t, b - y1 };
    for (int i = 0; i < 4; i++) {
        if (p[i] == 0) { if (q[i] < 0) return 0; }
        else { real tt = q[i] / p[i]; if (p[i] < 0) { if (tt > t1) return 0; if (tt > t0) t0 = tt; } else { if (tt < t0) return 0; if (tt < t1) t1 = tt; } }
    }
    return 1;
}
Inst *coll_line(real x1, real y1, real x2, real y2, int spec, Inst *notme) {
    Inst **tmp = scratch_buf; int n = gather_objs(spec, tmp, 2048);
    for (int i = 0; i < n; i++) {
        Inst *o = tmp[i]; if (o == notme) continue;
        real l, t, r, b; if (!inst_bbox_at(o, o->x, o->y, &l, &t, &r, &b)) continue;
        if (seg_rect(x1, y1, x2, y2, l, t, r, b)) return o;
    }
    return NULL;
}
Inst *coll_circle(real x, real y, real rad, int spec, Inst *notme) {
    Inst **tmp = scratch_buf; int n = gather_objs(spec, tmp, 2048);
    for (int i = 0; i < n; i++) {
        Inst *o = tmp[i]; if (o == notme) continue;
        real l, t, r, b; if (!inst_bbox_at(o, o->x, o->y, &l, &t, &r, &b)) continue;
        real cx = x < l ? l : x > r ? r : x, cy = y < t ? t : y > b ? b : y;
        if ((cx - x) * (cx - x) + (cy - y) * (cy - y) <= rad * rad) return o;
    }
    return NULL;
}

/* ---------------- salas ---------------- */
static int cur_nlayers; static RoomLayer *cur_layers;
int layer_find(const char *name) {
    if (g_room < 0) return -1;
    Room *r = &G.rooms[g_room];
    for (int i = 0; i < r->nlayers; i++) if (strcmp(r->layers[i].name, name) == 0) return i;
    return -1;
}
int layer_depth(int idx) {
    if (g_room < 0 || idx < 0 || idx >= G.rooms[g_room].nlayers) return 0;
    return G.rooms[g_room].layers[idx].depth;
}
void engine_goto_room(int r) { if (r >= 0 && r < G.nrooms) g_pending_room = r; }
void engine_quit(void) { quit_flag = 1; }
void engine_restart(void) { restart_flag = 1; }
int engine_wants_quit(void) { return quit_flag; }

typedef struct Effect { real x, y, vx, vy, size, life, maxlife; uint32_t col; int kind; real ang; } Effect;
static Effect effects[256]; static int neffects;
static real asset_phase[512];
static void eff_clear(void) { neffects = 0; }

static void load_room(int ri) {
    Room *r = &G.rooms[ri];
    g_room = ri; cur_nlayers = r->nlayers; cur_layers = r->layers;
    cam_x = (real)r->view_x; cam_y = (real)r->view_y; cam_w = (real)(r->view_w ? r->view_w : r->w); cam_h = (real)(r->view_h ? r->view_h : r->h);
    port_w = (real)(r->port_w ? r->port_w : r->view_w); port_h = (real)(r->port_h ? r->port_h : r->view_h);
    eff_clear(); memset(asset_phase, 0, sizeof asset_phase);
    int first = g_ninst;
    Inst *created[4096]; int nc = 0;
    /* instancias persistentes que sobreviveram ja estao em g_inst */
    for (int i = 0; i < r->ninst; i++) {
        RoomInst *ri2 = &r->inst[i];
        int depth = ri2->layer >= 0 ? r->layers[ri2->layer].depth : 0;
        Inst *in = inst_create(ri2->x, ri2->y, depth, ri2->obj);
        if (!in) continue;
        in->layer = ri2->layer;
        in->xscale = ri2->sx; in->yscale = ri2->sy; in->angle = ri2->rot; in->image_index = (real)ri2->img_index;
        in->image_speed = ri2->img_speed; in->blend = ri2->blend & 0xFFFFFF; in->alpha = ri2->alpha > 0 ? ri2->alpha : 1.0f;
        if (nc < 4096) created[nc++] = in;
    }
    (void)first;
    for (int i = 0; i < nc; i++) {
        Inst *in = created[i]; if (in->dead) continue;
        RoomInst *ri2 = &r->inst[i];
        if (ri2->ccode && ri2->ccode[0]) { FuncDef *d = gml_compile(ri2->ccode, "instcreate", 0); gml_run_event_code(d, &in->s, NULL, -1, -1, 0, -1); }
        inst_run_create(in);
    }
    if (r->ccode && r->ccode[0]) { FuncDef *d = gml_compile(r->ccode, "roomcreate", 0); gml_run_event_code(d, g_global, NULL, -1, -1, 0, -1); }
    for (int i = 0; i < nc; i++) if (!created[i]->dead) run_slot(created[i], EV_ROOM_START, NULL);
    /* instancias persistentes recebem Room Start tambem */
}

static void change_room(int ri) {
    /* destroi nao-persistentes (sem eventos Destroy) */
    inst_activate_all();
    int w = 0;
    for (int i = 0; i < g_ninst; i++) {
        Inst *in = g_inst[i];
        if (in->persistent && !in->dead) { g_inst[w++] = in; continue; }
        if (!in->dead) { in->dead = 1; il_del(&ol[in->obj], in); idhash_del(in); }
    }
    g_ninst = w; ndead = 0;
    load_room(ri);
}

/* ---------------- init ---------------- */
static void gc_roots(void) {
    for (int i = 0; i < g_ninst; i++) gc_mark_struct(&g_inst[i]->s);
    for (int i = 0; i < g_ndeact; i++) gc_mark_struct(&g_deact[i]->s);
    for (int i = 0; i < ndead; i++) gc_mark_struct(&dead_list[i]->s);
    builtins_gc_roots();
}

void gml_prescan_enums(const char *code);
void engine_init(const char *datadir, const uint8_t *gbin, size_t gn, const uint8_t *tbin, size_t tn) {
    /* simbolos embutidos primeiro */
    for (int i = 1; i < BV__END; i++) { int s = sym_intern(bv_names[i]); if (s != i) { fprintf(stderr, "sym mismatch %s\n", bv_names[i]); exit(1); } }
    NBV = BV__END - 1;
    S_view_camera = sym_intern("view_camera"); S_view_wport = sym_intern("view_wport"); S_view_hport = sym_intern("view_hport");
    S_view_xport = sym_intern("view_xport"); S_view_yport = sym_intern("view_yport"); S_view_visible = sym_intern("view_visible");
    S_view_xview = sym_intern("view_xview"); S_view_yview = sym_intern("view_yview"); S_view_wview = sym_intern("view_wview"); S_view_hview = sym_intern("view_hview");
    S_mouse_x = sym_intern("mouse_x"); S_mouse_y = sym_intern("mouse_y"); S_current_time = sym_intern("current_time"); S_room = sym_intern("room");
    S_room_width = sym_intern("room_width"); S_room_height = sym_intern("room_height"); S_room_speed = sym_intern("room_speed"); S_fps = sym_intern("fps");
    S_fps_real = sym_intern("fps_real"); S_view_enabled = sym_intern("view_enabled"); S_instance_count = sym_intern("instance_count");
    S_delta_time = sym_intern("delta_time"); S_application_surface = sym_intern("application_surface"); S_argument_count = sym_intern("argument_count");
    S_keyboard_lastkey = sym_intern("keyboard_lastkey"); S_event_data = sym_intern("event_data");

    if (gbin ? data_load_mem(gbin, gn, tbin, tn) : data_load(datadir)) { fprintf(stderr, "falha ao carregar dados\n"); exit(1); }
    g_global = struct_new();
    gc_add_root_fn(gc_roots);
    builtins_init();
    precise_init();
    decal_obj = res_find_object("obj_sangue");

    /* tabelas por objeto */
    ol = (IList *)calloc(G.nobjects, sizeof(IList));
    evbase = (int *)calloc(G.nobjects + 1, sizeof(int));
    for (int i = 0; i < G.nobjects; i++) evbase[i + 1] = evbase[i] + G.objects[i].nevents;
    evfn = (FuncDef **)calloc(evbase[G.nobjects] + 1, sizeof(FuncDef *));
    evtab = (EvRef *)calloc(G.nobjects * EV__N, sizeof(EvRef));
    for (int o = 0; o < G.nobjects; o++) for (int s = 0; s < EV__N; s++) {
        int type, num, fo; ev_slot_spec(s, &type, &num);
        EventDef *e = find_event(o, type, num, -1, &fo);
        if (e) { evtab[o * EV__N + s].e = e; evtab[o * EV__N + s].fo = fo; }
    }
    collev = (CollRef **)calloc(G.nobjects, sizeof(CollRef *)); ncollev = (int *)calloc(G.nobjects, sizeof(int));
    for (int o = 0; o < G.nobjects; o++) {
        CollRef tmp[64]; int n = 0;
        for (int ob = o, g = 0; ob >= 0 && g < 16; ob = G.objects[ob].parent, g++) {
            Object *ob_ = &G.objects[ob];
            for (int i = 0; i < ob_->nevents; i++) if (ob_->events[i].type == 4) {
                int dup = 0; for (int k = 0; k < n; k++) if (tmp[k].target == ob_->events[i].coll_obj) dup = 1;
                if (!dup && n < 64) { tmp[n].target = ob_->events[i].coll_obj; tmp[n].e = &ob_->events[i]; tmp[n].fo = ob; n++; }
            }
        }
        if (n) { collev[o] = (CollRef *)malloc(n * sizeof(CollRef)); memcpy(collev[o], tmp, n * sizeof(CollRef)); ncollev[o] = n; }
    }
    obj_desc_start = (int *)calloc(G.nobjects + 2, sizeof(int));
    { int tot = 0; for (int a = 0; a < G.nobjects; a++) { obj_desc_start[a] = tot; for (int o = 0; o < G.nobjects; o++) if (obj_is_a(o, a)) tot++; } obj_desc_start[G.nobjects] = tot;
      obj_desc = (int *)malloc((tot + 1) * sizeof(int)); int k = 0;
      for (int a = 0; a < G.nobjects; a++) for (int o = 0; o < G.nobjects; o++) if (obj_is_a(o, a)) obj_desc[k++] = o; }

    /* constantes de recursos */
    for (int i = 0; i < G.nsprites; i++) const_define(G.sprites[i].name, (real)i);
    for (int i = 0; i < G.nobjects; i++) const_define(G.objects[i].name, (real)i);
    for (int i = 0; i < G.nrooms; i++) const_define(G.rooms[i].name, (real)i);
    for (int i = 0; i < G.nfonts; i++) const_define(G.fonts[i].name, (real)i);
    for (int i = 0; i < G.nsounds; i++) const_define(G.sounds[i], (real)i);
    for (int i = 0; i < G.nscripts; i++) const_define(G.scripts[i].name, (real)i);
    const_define("shd_crt", 0);

    /* scripts: enums primeiro */
    for (int i = 0; i < G.nscripts; i++) gml_prescan_enums(G.scripts[i].code);
    for (int o = 0; o < G.nobjects; o++) for (int e = 0; e < G.objects[o].nevents; e++) gml_prescan_enums(G.objects[o].events[e].code);
}

void engine_start(void) {
    for (int i = 0; i < G.nscripts; i++) {
        FuncDef *d = gml_compile(G.scripts[i].code, G.scripts[i].name, 1);
        gml_run_event_code(d, g_global, NULL, -1, -1, 0, -1);
    }
    g_room = G.start_room;
    load_room(G.start_room);
}

/* ---------------- passo ---------------- */
static void update_input(void) {
    for (int k = 0; k < KEY__N; k++) {
        g_kdown[k] = g_in.key[k];
        g_kpress[k] = g_in.key[k] && !g_kprev[k]; g_krel[k] = !g_in.key[k] && g_kprev[k]; g_kprev[k] = g_in.key[k];
    }
    for (int m = 0; m < 3; m++) { g_mdown[m] = g_in.mb[m]; g_mpress[m] = g_in.mb[m] && !g_mprev[m]; g_mrel[m] = !g_in.mb[m] && g_mprev[m]; g_mprev[m] = g_in.mb[m]; }
    real zx = port_w / cam_w, zy = port_h / cam_h;
    g_mouse_x = cam_x + g_in.mouse_x / zx; g_mouse_y = cam_y + g_in.mouse_y / zy;
}

static void phase_events(int slot) {
    for (int i = 0; i < g_ninst; i++) {
        Inst *in = g_inst[i]; if (in->dead || !in->active) continue;
        run_slot(in, slot, NULL);
    }
    compact_instances();
}

static void phase_alarms(void) {
    for (int i = 0; i < g_ninst; i++) {
        Inst *in = g_inst[i]; if (in->dead) continue;
        for (int a = 0; a < NALARM; a++) {
            if (in->alarm[a] > 0) { if (--in->alarm[a] == 0) { in->alarm[a] = -1; run_slot(in, EV_ALARM0 + a, NULL); if (in->dead) break; } }
        }
    }
    compact_instances();
}

static void phase_movement(void) {
    for (int i = 0; i < g_ninst; i++) {
        Inst *in = g_inst[i]; if (in->dead) continue;
        in->xprev = in->x; in->yprev = in->y;
        if (in->gravity != 0) { in->hspd += in->gravity * cosf(RAD(in->gravdir)); in->vspd -= in->gravity * sinf(RAD(in->gravdir)); recompute_dir(in); }
        if (in->friction != 0 && in->spd > 0) {
            real ns = in->spd - in->friction; if (ns < 0) ns = 0;
            in->spd = ns; in->hspd = ns * cosf(RAD(in->dir)); in->vspd = -ns * sinf(RAD(in->dir));
        }
        in->x += in->hspd; in->y += in->vspd;
    }
}

static void phase_collisions(void) {
    for (int i = 0; i < g_ninst; i++) {
        Inst *a = g_inst[i]; if (a->dead || !a->active) continue;
        int n = ncollev[a->obj]; if (!n) continue;
        for (int k = 0; k < n; k++) {
            CollRef *cr = &collev[a->obj][k];
            if (cr->target < 0) continue;
            Inst *hits[128]; int nh = coll_list(a, a->x, a->y, cr->target, hits, 128);
            for (int h = 0; h < nh; h++) {
                if (a->dead) break;
                if (hits[h]->dead) continue;
                run_ev(a, cr->e, cr->fo, hits[h]);
            }
            if (a->dead) break;
        }
    }
    compact_instances();
}

static void phase_animation(void) {
    for (int i = 0; i < g_ninst; i++) {
        Inst *in = g_inst[i]; if (in->dead || in->sprite < 0 || in->sprite >= G.nsprites) continue;
        Sprite *sp = &G.sprites[in->sprite]; int nf = sp->nframes; if (nf <= 0) continue;
        real sp_spd = sp->speed_type == 0 ? sp->speed / (real)G.game_speed : sp->speed;
        real adv = in->image_speed * sp_spd;
        if (adv == 0) continue;
        in->image_index += adv;
        int wrapped = 0;
        while (in->image_index >= nf) { in->image_index -= nf; wrapped = 1; }
        while (in->image_index < 0) { in->image_index += nf; wrapped = 1; }
        if (wrapped) { run_slot(in, EV_ANIM_END, NULL); }
    }
    compact_instances();
}

static void phase_effects(void) {
    for (int i = 0; i < neffects; i++) {
        Effect *e = &effects[i];
        e->x += e->vx; e->y += e->vy; e->life -= 1;
        if (e->life <= 0) { effects[i--] = effects[--neffects]; }
    }
}
void eng_effect(int kind, real x, real y, real size, uint32_t col) {
    int n = 1;
    switch (kind) { case 0: n = 8; break; case 3: n = 14; break; case 4: n = 3; break; case 7: n = 5; break; default: n = 4; }
    for (int i = 0; i < n && neffects < 256; i++) {
        Effect *e = &effects[neffects++]; memset(e, 0, sizeof *e);
        real a = (real)(rand() % 628) / 100.0f, sp = 0.5f + (rand() % 100) / 50.0f;
        e->kind = kind; e->x = x; e->y = y; e->col = col; e->size = size;
        e->ang = a;
        switch (kind) {
        case 0: e->vx = cosf(a) * sp * 1.2f; e->vy = sinf(a) * sp * 1.2f; e->life = e->maxlife = 20; e->col = 0x20A0FF; break;   /* explosao laranja */
        case 3: e->vx = cosf(a) * sp * 2; e->vy = sinf(a) * sp * 2; e->life = e->maxlife = 25; break;                       /* firework */
        case 4: e->vx = cosf(a) * 0.3f; e->vy = -0.6f; e->life = e->maxlife = 30; e->col = col; break;                       /* fumaca */
        case 7: e->vx = cosf(a) * sp * 2.5f; e->vy = sinf(a) * sp * 2.5f; e->life = e->maxlife = 12; break;                 /* faisca */
        default: e->vx = cosf(a) * sp; e->vy = sinf(a) * sp; e->life = e->maxlife = 20;
        }
    }
}

static int cmp_draw(const void *a, const void *b);
typedef struct Drawable { int depth; int seq; int kind; void *p; } Drawable;
static Drawable *dr; static int ndr, capdr;
static void dr_add(int depth, int kind, void *p) {
    if (ndr >= capdr) { capdr = capdr ? capdr * 2 : 512; dr = (Drawable *)realloc(dr, capdr * sizeof(Drawable)); }
    dr[ndr].depth = depth; dr[ndr].seq = ndr; dr[ndr].kind = kind; dr[ndr].p = p; ndr++;
}
static int cmp_draw(const void *a, const void *b) {
    const Drawable *x = (const Drawable *)a, *y = (const Drawable *)b;
    if (x->depth != y->depth) return x->depth > y->depth ? -1 : 1;
    return x->seq - y->seq;
}

void eng_draw_sprite(Sprite *sp, int frame, real x, real y, real xs, real ys, real rot, uint32_t col, real alpha) {
    gfx_sprite(sp, frame, x * g_sc + g_ox, y * g_sc + g_oy, xs * g_sc, ys * g_sc, rot, col, alpha);
}
void eng_draw_self(Inst *in) {
    if (in->sprite < 0 || in->sprite >= G.nsprites) return;
    Sprite *sp = &G.sprites[in->sprite]; if (sp->nframes <= 0) return;
    int f = (int)floorf(in->image_index); f %= sp->nframes; if (f < 0) f += sp->nframes;
    eng_draw_sprite(sp, f, in->x, in->y, in->xscale, in->yscale, in->angle, in->blend, in->alpha);
}

static void draw_effects(void) {
    for (int i = 0; i < neffects; i++) {
        Effect *e = &effects[i]; real t = e->life / e->maxlife; real x = (e->x) * g_sc + g_ox, y = e->y * g_sc + g_oy;
        real s = (e->size < 0.5f ? 1.0f : e->size > 6 ? 6 : e->size);
        switch (e->kind) {
        case 4: gfx_circle(x, y, (3 + (1 - t) * 6 * s) * g_sc, e->col, e->col, 0, 0.5f * t); break;
        case 0: gfx_circle(x, y, (2 + (1 - t) * 5) * g_sc, 0x20A0FF, 0x0050D0, 0, t); break;
        case 7: gfx_line(x, y, x - e->vx * 3 * g_sc, y - e->vy * 3 * g_sc, 1.5f * g_sc, e->col, e->col, t); break;
        default: gfx_circle(x, y, (1.5f + s * 0.6f) * g_sc, e->col, e->col, 0, t); break;
        }
    }
}

void gfx_set_clear_color(uint32_t c);
static uint32_t room_clear_color(void) {
    Room *r = &G.rooms[g_room];
    for (int i = 0; i < r->nbgs; i++) if (r->bgs[i].show_colour) return r->bgs[i].colour & 0xFFFFFF;
    return 0;
}

static void draw_all(void) {
    Room *r = &G.rooms[g_room];
    gfx_frame_begin(room_clear_color());
    gfx_set_blend(0); gfx_set_fog(0, 0);
    real zx = port_w / cam_w, zy = port_h / cam_h; (void)zy;
    /* ---- mundo ---- */
    g_sc = zx; g_ox = -cam_x * zx; g_oy = -cam_y * zx;
    ndr = 0;
    for (int i = 0; i < r->nbgs; i++) if (r->bgs[i].sprite >= 0) dr_add(r->layers[r->bgs[i].layer].depth, 2, &r->bgs[i]);
    for (int i = 0; i < r->nassets; i++) dr_add(r->layers[r->assets[i].layer].depth, 1, &r->assets[i]);
    for (int i = 0; i < g_ninst; i++) { Inst *in = g_inst[i]; if (!in->dead && in->visible) dr_add(in->depth, 0, in); }
    qsort(dr, ndr, sizeof(Drawable), cmp_draw);
    /* Draw Begin */
    for (int i = 0; i < ndr; i++) if (dr[i].kind == 0) run_slot((Inst *)dr[i].p, EV_DRAW_BEGIN, NULL);
    for (int i = 0; i < ndr; i++) {
        Drawable *d = &dr[i];
        if (d->kind == 0) {
            Inst *in = (Inst *)d->p; if (in->dead || !in->visible) continue;
            if (!run_slot(in, EV_DRAW, NULL)) eng_draw_self(in);
            gfx_set_blend(0); gfx_set_fog(0, 0);
        } else if (d->kind == 1) {
            RoomAsset *a = (RoomAsset *)d->p; if (a->sprite < 0) continue;
            Sprite *sp = &G.sprites[a->sprite]; if (sp->nframes <= 0) continue;
            int idx = (int)asset_phase[(int)(a - r->assets) & 511];
            real spd = sp->speed_type == 0 ? sp->speed / G.game_speed : sp->speed;
            asset_phase[(int)(a - r->assets) & 511] += a->img_speed * spd;
            idx = ((int)(a->img_index + idx)) % sp->nframes;
            eng_draw_sprite(sp, idx, a->x, a->y, a->sx, a->sy, a->rot, a->blend & 0xFFFFFF, a->alpha > 0 ? a->alpha : 1.0f);
        } else {
            RoomBG *b = (RoomBG *)d->p; Sprite *sp = &G.sprites[b->sprite]; if (sp->nframes <= 0) continue;
            if (b->stretch) eng_draw_sprite(sp, 0, 0, 0, (real)r->w / sp->w, (real)r->h / sp->h, 0, 0xFFFFFF, 1);
            else if (b->htiled || b->vtiled) {
                real x0 = b->x + 0, y0 = b->y;
                real sx = cam_x, sy = cam_y;
                int ix0 = b->htiled ? (int)floorf((sx - x0) / sp->w) : 0, iy0 = b->vtiled ? (int)floorf((sy - y0) / sp->h) : 0;
                int ix1 = b->htiled ? (int)floorf((sx + cam_w - x0) / sp->w) : 0, iy1 = b->vtiled ? (int)floorf((sy + cam_h - y0) / sp->h) : 0;
                for (int ty = iy0; ty <= iy1; ty++) for (int tx = ix0; tx <= ix1; tx++) eng_draw_sprite(sp, 0, x0 + tx * sp->w + sp->xo, y0 + ty * sp->h + sp->yo, 1, 1, 0, 0xFFFFFF, 1);
            } else eng_draw_sprite(sp, 0, b->x + sp->xo, b->y + sp->yo, 1, 1, 0, 0xFFFFFF, 1);
        }
    }
    for (int i = 0; i < ndr; i++) if (dr[i].kind == 0) { Inst *in = (Inst *)dr[i].p; if (!in->dead) { run_slot(in, EV_DRAW_END, NULL); gfx_set_blend(0); gfx_set_fog(0, 0); } }
    draw_effects();
    /* ---- GUI ---- */
    g_sc = 1; g_ox = 0; g_oy = 0;
    ndr = 0;
    for (int i = 0; i < g_ninst; i++) { Inst *in = g_inst[i]; if (!in->dead) dr_add(in->depth, 0, in); }
    qsort(dr, ndr, sizeof(Drawable), cmp_draw);
    for (int pass = 0; pass < 3; pass++) {
        int slot = pass == 0 ? EV_DRAWGUI_BEGIN : pass == 1 ? EV_DRAW_GUI : EV_DRAWGUI_END;
        for (int i = 0; i < ndr; i++) { Inst *in = (Inst *)dr[i].p; if (in->dead) continue; run_slot(in, slot, NULL); gfx_set_blend(0); gfx_set_fog(0, 0); }
    }
    gfx_frame_end();
}

extern void builtins_frame_begin(void);
int engine_frame(int draw) {
    g_frame++; g_time_ms += 1000 / 60 + (g_frame % 3 == 0 ? 1 : 0);
    if (g_pending_room >= 0) { int r = g_pending_room; g_pending_room = -1; change_room(r); }
    update_input();
    builtins_frame_begin();
    phase_events(EV_STEP_BEGIN);
    phase_alarms();
    phase_events(EV_STEP);
    phase_movement();
    phase_collisions();
    phase_events(EV_STEP_END);
    phase_animation();
    phase_effects();
    if (restart_flag) { restart_flag = 0;
        for (int i = 0; i < g_ninst; i++) { g_inst[i]->dead = 1; il_del(&ol[g_inst[i]->obj], g_inst[i]); idhash_del(g_inst[i]); }
        for (int i = 0; i < g_ndeact; i++) g_deact[i]->dead = 1;
        g_ninst = 0; g_ndeact = 0; ndead = 0; g_global->m.n = 0; memset(g_global->m.e, 0, g_global->m.cap * sizeof(MapEnt));
        engine_start();
    }
    if (draw) draw_all();
    if (gc_alloc_since > 600000) gc_collect();
    return !quit_flag;
}
