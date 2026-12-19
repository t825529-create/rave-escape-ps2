/* builtins.c - funcoes embutidas do GML */
#include "gml.h"
#include "engine.h"
#include <math.h>
#include <ctype.h>

#define BI(name) static Value bi_##name(Ctx *c, int argc, Value *a)
#define ARG(i) ((i) < argc ? V_toreal(a[i]) : 0.0f)
#define IARG(i) ((int)ARG(i))
#define SELF ((c->self && c->self->inst) ? c->self->inst : NULL)
#define PI_F 3.14159265f
#define RAD(d) ((d) * PI_F / 180.0f)
#define DEG(r) ((r) * 180.0f / PI_F)
#define UNUSED (void)c; (void)argc; (void)a

uint32_t d_color = 0xFFFFFF; real d_alpha = 1; int d_font = -1, d_halign = 0, d_valign = 0;
static int blend_mode = 0;
void draw_set_state_reset(void) { d_color = 0xFFFFFF; d_alpha = 1; d_halign = d_valign = 0; }

static uint32_t rng_s = 2463534242u;
static uint32_t rnd32(void) { rng_s ^= rng_s << 13; rng_s ^= rng_s >> 17; rng_s ^= rng_s << 5; return rng_s; }
static real rndf(void) { return (rnd32() >> 8) / 16777216.0f; }

static int spec_of(Value v) { return v.t == T_REAL ? (int)v.u.r : (v.t == T_STRUCT && v.u.o->inst ? v.u.o->inst->id : -4); }
static Value inst_val(Inst *i) { return V_real(i ? (real)i->id : -4.0f); }

/* ====== matematica ====== */
BI(sin) { UNUSED; return V_real(sinf(ARG(0))); }
BI(cos) { UNUSED; return V_real(cosf(ARG(0))); }
BI(tan) { UNUSED; return V_real(tanf(ARG(0))); }
BI(dsin) { UNUSED; return V_real(sinf(RAD(ARG(0)))); }
BI(dcos) { UNUSED; return V_real(cosf(RAD(ARG(0)))); }
BI(dtan) { UNUSED; return V_real(tanf(RAD(ARG(0)))); }
BI(arctan2) { UNUSED; return V_real(atan2f(ARG(0), ARG(1))); }
BI(arctan) { UNUSED; return V_real(atanf(ARG(0))); }
BI(arccos) { UNUSED; return V_real(acosf(ARG(0))); }
BI(arcsin) { UNUSED; return V_real(asinf(ARG(0))); }
BI(sqrt) { UNUSED; real v = ARG(0); return V_real(v < 0 ? 0 : sqrtf(v)); }
BI(sqr) { UNUSED; real v = ARG(0); return V_real(v * v); }
BI(power) { UNUSED; return V_real(powf(ARG(0), ARG(1))); }
BI(exp) { UNUSED; return V_real(expf(ARG(0))); }
BI(ln) { UNUSED; return V_real(logf(ARG(0))); }
BI(abs) { UNUSED; return V_real(fabsf(ARG(0))); }
BI(sign) { UNUSED; real v = ARG(0); return V_real(v > 0 ? 1.0f : v < 0 ? -1.0f : 0.0f); }
BI(round) { UNUSED; return V_real(rintf(ARG(0))); }
BI(floor) { UNUSED; return V_real(floorf(ARG(0))); }
BI(ceil) { UNUSED; return V_real(ceilf(ARG(0))); }
BI(trunc) { UNUSED; return V_real(truncf(ARG(0))); }
BI(frac) { UNUSED; real v = ARG(0); return V_real(v - truncf(v)); }
BI(degtorad) { UNUSED; return V_real(RAD(ARG(0))); }
BI(radtodeg) { UNUSED; return V_real(DEG(ARG(0))); }
BI(min) { UNUSED; real m = ARG(0); for (int i = 1; i < argc; i++) { real v = V_toreal(a[i]); if (v < m) m = v; } return V_real(m); }
BI(max) { UNUSED; real m = ARG(0); for (int i = 1; i < argc; i++) { real v = V_toreal(a[i]); if (v > m) m = v; } return V_real(m); }
BI(clamp) { UNUSED; real v = ARG(0), lo = ARG(1), hi = ARG(2); return V_real(v < lo ? lo : v > hi ? hi : v); }
BI(lerp) { UNUSED; return V_real(ARG(0) + (ARG(1) - ARG(0)) * ARG(2)); }
BI(point_distance) { UNUSED; real dx = ARG(2) - ARG(0), dy = ARG(3) - ARG(1); return V_real(sqrtf(dx * dx + dy * dy)); }
BI(point_direction) { UNUSED; real d = DEG(atan2f(-(ARG(3) - ARG(1)), ARG(2) - ARG(0))); if (d < 0) d += 360; return V_real(d); }
BI(lengthdir_x) { UNUSED; return V_real(ARG(0) * cosf(RAD(ARG(1)))); }
BI(lengthdir_y) { UNUSED; return V_real(-ARG(0) * sinf(RAD(ARG(1)))); }
BI(angle_difference) { UNUSED; real d = fmodf(ARG(0) - ARG(1) + 540.0f, 360.0f); if (d < 0) d += 360; return V_real(d - 180); }
BI(random) { UNUSED; return V_real(rndf() * ARG(0)); }
BI(random_range) { UNUSED; real lo = ARG(0), hi = ARG(1); return V_real(lo + rndf() * (hi - lo)); }
BI(irandom) { UNUSED; int n = IARG(0); if (n <= 0) return V_real(0); return V_real((real)(rnd32() % (uint32_t)(n + 1))); }
BI(irandom_range) { UNUSED; int lo = IARG(0), hi = IARG(1); if (hi < lo) { int q = lo; lo = hi; hi = q; } return V_real((real)(lo + (int)(rnd32() % (uint32_t)(hi - lo + 1)))); }
BI(choose) { UNUSED; if (!argc) return V_undef(); return a[rnd32() % (uint32_t)argc]; }
BI(randomize) { UNUSED; rng_s ^= (uint32_t)(g_time_ms * 2654435761u) | 1; return V_undef(); }
BI(random_set_seed) { UNUSED; rng_s = (uint32_t)IARG(0) | 1; return V_undef(); }
BI(make_color_rgb) { UNUSED; int r = IARG(0) & 255, g = IARG(1) & 255, b = IARG(2) & 255; return V_real((real)(r | (g << 8) | (b << 16))); }
BI(merge_color) {
    UNUSED; uint32_t c1 = (uint32_t)IARG(0), c2 = (uint32_t)IARG(1); real t = ARG(2); if (t < 0) t = 0; if (t > 1) t = 1;
    int r = (int)((c1 & 255) + ((int)(c2 & 255) - (int)(c1 & 255)) * t), g = (int)(((c1 >> 8) & 255) + ((int)((c2 >> 8) & 255) - (int)((c1 >> 8) & 255)) * t);
    int b = (int)(((c1 >> 16) & 255) + ((int)((c2 >> 16) & 255) - (int)((c1 >> 16) & 255)) * t);
    return V_real((real)(r | (g << 8) | (b << 16)));
}
BI(color_get_red) { UNUSED; return V_real((real)(IARG(0) & 255)); }
BI(color_get_green) { UNUSED; return V_real((real)((IARG(0) >> 8) & 255)); }
BI(color_get_blue) { UNUSED; return V_real((real)((IARG(0) >> 16) & 255)); }

/* ====== tipos / strings / arrays ====== */
BI(is_undefined) { UNUSED; return V_bool(argc && a[0].t == T_UNDEF); }
BI(is_array) { UNUSED; return V_bool(argc && a[0].t == T_ARR); }
BI(is_struct) { UNUSED; return V_bool(argc && a[0].t == T_STRUCT); }
BI(is_string) { UNUSED; return V_bool(argc && a[0].t == T_STR); }
BI(is_real) { UNUSED; return V_bool(argc && a[0].t == T_REAL); }
BI(is_method) { UNUSED; return V_bool(argc && a[0].t == T_FUNC); }
BI(real) { UNUSED; return V_real(argc ? V_toreal(a[0]) : 0); }
BI(string) { UNUSED; return argc ? V_tostring(a[0]) : V_cstr(""); }
BI(string_length) { UNUSED; char b[64]; const char *s = argc ? V_cstr_of(a[0], b, 64) : ""; int n = 0; for (; *s; s++) if (((uint8_t)*s & 0xC0) != 0x80) n++; return V_real((real)n); }
BI(string_upper) { UNUSED; char b[64]; const char *s = V_cstr_of(a[0], b, 64); Str *r = str_new(s, (int)strlen(s)); for (int i = 0; i < r->len; i++) r->d[i] = (char)toupper((uint8_t)r->d[i]); return V_str_(r); }
BI(string_lower) { UNUSED; char b[64]; const char *s = V_cstr_of(a[0], b, 64); Str *r = str_new(s, (int)strlen(s)); for (int i = 0; i < r->len; i++) r->d[i] = (char)tolower((uint8_t)r->d[i]); return V_str_(r); }
BI(ord) { UNUSED; if (!argc || a[0].t != T_STR || !a[0].u.s->len) return V_real(0); return V_real((real)(uint8_t)a[0].u.s->d[0]); }
BI(chr) { UNUSED; char b[2] = { (char)IARG(0), 0 }; return V_cstr(b); }
BI(string_copy) { UNUSED; char b[64]; const char *s = V_cstr_of(a[0], b, 64); int l = (int)strlen(s), i = IARG(1) - 1, n = IARG(2); if (i < 0) i = 0; if (i > l) i = l; if (n > l - i) n = l - i; if (n < 0) n = 0; return V_str_(str_new(s + i, n)); }
BI(array_length) { UNUSED; return V_real(argc && a[0].t == T_ARR ? (real)a[0].u.a->n : 0); }
BI(array_push) { UNUSED; if (argc && a[0].t == T_ARR) for (int i = 1; i < argc; i++) arr_push(a[0].u.a, a[i]); return V_undef(); }
BI(array_pop) { UNUSED; if (argc && a[0].t == T_ARR && a[0].u.a->n) return a[0].u.a->v[--a[0].u.a->n]; return V_undef(); }
BI(array_delete) {
    UNUSED; if (!argc || a[0].t != T_ARR) return V_undef();
    Arr *r = a[0].u.a; int i = IARG(1), n = argc > 2 ? IARG(2) : 1;
    if (i < 0 || i >= r->n) return V_undef(); if (i + n > r->n) n = r->n - i;
    memmove(&r->v[i], &r->v[i + n], (r->n - i - n) * sizeof(Value)); r->n -= n; return V_undef();
}
BI(array_insert) {
    UNUSED; if (argc < 3 || a[0].t != T_ARR) return V_undef();
    Arr *r = a[0].u.a; int i = IARG(1); if (i < 0) i = 0; if (i > r->n) i = r->n;
    arr_push(r, V_undef()); memmove(&r->v[i + 1], &r->v[i], (r->n - 1 - i) * sizeof(Value)); r->v[i] = a[2]; return V_undef();
}
BI(array_create) { UNUSED; int n = IARG(0); if (n < 0) n = 0; Arr *r = arr_new(n); Value v = argc > 1 ? a[1] : V_real(0); for (int i = 0; i < n; i++) r->v[i] = v; return V_arr_(r); }
BI(array_resize) { UNUSED; if (!argc || a[0].t != T_ARR) return V_undef(); Arr *r = a[0].u.a; int n = IARG(1); while (r->n < n) arr_push(r, V_real(0)); if (n >= 0) r->n = n; return V_undef(); }
BI(array_copy) {
    UNUSED; if (argc < 5 || a[0].t != T_ARR || a[2].t != T_ARR) return V_undef();
    Arr *d = a[0].u.a, *s = a[2].u.a; int di = IARG(1), si = IARG(3), n = IARG(4);
    for (int i = 0; i < n; i++) { if (si + i >= s->n) break; while (d->n <= di + i) arr_push(d, V_real(0)); d->v[di + i] = s->v[si + i]; }
    return V_undef();
}
BI(array_contains) { UNUSED; if (argc < 2 || a[0].t != T_ARR) return V_bool(0); for (int i = 0; i < a[0].u.a->n; i++) if (V_equal(a[0].u.a->v[i], a[1])) return V_bool(1); return V_bool(0); }
BI(show_debug_message) { UNUSED; return V_undef(); }
BI(asset_get_index) { UNUSED; char b[64]; const char *s = V_cstr_of(a[0], b, 64); int sym = sym_find(s); Value v; if (sym && const_lookup(sym, &v)) return v; return V_real(-1); }
BI(variable_instance_exists) {
    UNUSED; if (argc < 2) return V_bool(0);
    Struct *s = eng_value_to_struct(a[0]); if (!s) return V_bool(0);
    char b[64]; int sym = sym_find(V_cstr_of(a[1], b, 64)); if (!sym) return V_bool(0);
    if (sym <= NBV && s->inst) return V_bool(1);
    return V_bool(map_get(&s->m, sym) != NULL);
}
BI(variable_instance_get) { UNUSED; Struct *s = eng_value_to_struct(a[0]); char b[64]; int sym = sym_find(V_cstr_of(a[1], b, 64)); if (!s || !sym) return V_undef(); if (sym <= NBV && s->inst) return builtin_var_get(s->inst, sym); Value *p = map_get(&s->m, sym); return p ? *p : V_undef(); }
BI(variable_instance_set) { UNUSED; Struct *s = eng_value_to_struct(a[0]); char b[64]; int sym = sym_intern(V_cstr_of(a[1], b, 64)); if (!s) return V_undef(); if (sym <= NBV && s->inst) builtin_var_set(s->inst, sym, a[2]); else *map_set(&s->m, sym) = a[2]; return V_undef(); }
BI(variable_global_exists) { UNUSED; char b[64]; int sym = sym_find(V_cstr_of(a[0], b, 64)); return V_bool(sym && map_get(&g_global->m, sym) != NULL); }
BI(variable_global_get) { UNUSED; char b[64]; int sym = sym_find(V_cstr_of(a[0], b, 64)); Value *p = sym ? map_get(&g_global->m, sym) : NULL; return p ? *p : V_undef(); }
BI(variable_global_set) { UNUSED; char b[64]; *map_set(&g_global->m, sym_intern(V_cstr_of(a[0], b, 64))) = a[1]; return V_undef(); }
BI(struct_get_names) { UNUSED; return V_arr_(arr_new(0)); }

/* ====== ds_list ====== */
static Arr **dsl; static int ndsl, capdsl;
BI(ds_list_create) { UNUSED; if (ndsl >= capdsl) { capdsl = capdsl ? capdsl * 2 : 16; dsl = (Arr **)realloc(dsl, capdsl * sizeof(Arr *)); } dsl[ndsl] = arr_new(0); return V_real((real)ndsl++); }
static Arr *dsget(Value v) { int i = (int)V_toreal(v); return (i >= 0 && i < ndsl) ? dsl[i] : NULL; }
BI(ds_list_destroy) { UNUSED; int i = IARG(0); if (i >= 0 && i < ndsl) dsl[i] = NULL; return V_undef(); }
BI(ds_list_clear) { UNUSED; Arr *l = dsget(a[0]); if (l) l->n = 0; return V_undef(); }
BI(ds_list_add) { UNUSED; Arr *l = dsget(a[0]); if (l) for (int i = 1; i < argc; i++) arr_push(l, a[i]); return V_undef(); }
BI(ds_list_size) { UNUSED; Arr *l = dsget(a[0]); return V_real(l ? (real)l->n : 0); }
BI(ds_list_find_index) { UNUSED; Arr *l = dsget(a[0]); if (l) for (int i = 0; i < l->n; i++) if (V_equal(l->v[i], a[1])) return V_real((real)i); return V_real(-1); }
BI(ds_list_find_value) { UNUSED; Arr *l = dsget(a[0]); int i = IARG(1); if (l && i >= 0 && i < l->n) return l->v[i]; return V_undef(); }
BI(ds_list_delete) { UNUSED; Arr *l = dsget(a[0]); int i = IARG(1); if (l && i >= 0 && i < l->n) { memmove(&l->v[i], &l->v[i + 1], (l->n - i - 1) * sizeof(Value)); l->n--; } return V_undef(); }

Value dslist_get(Value id, int i) { Arr *l = dsget(id); return (l && i >= 0 && i < l->n) ? l->v[i] : V_undef(); }
void dslist_set(Value id, int i, Value v) { Arr *l = dsget(id); if (l && i >= 0 && i < l->n) l->v[i] = v; }
void builtins_gc_roots(void) { for (int i = 0; i < ndsl; i++) if (dsl[i]) gc_mark_value(V_arr_(dsl[i])); }
void builtins_frame_begin(void) {}

/* ====== instancias ====== */
extern void inst_run_create(Inst *in);
BI(instance_exists) { UNUSED; int spec = argc ? spec_of(a[0]) : -4; if (spec == -4 || spec == -1) return V_bool(0); Inst *t[1]; return V_bool(gather_objs(spec, t, 1) > 0); }
BI(instance_number) { UNUSED; int spec = spec_of(a[0]); static Inst *t[4096]; return V_real((real)gather_objs(spec, t, 4096)); }
BI(instance_find) { UNUSED; int spec = spec_of(a[0]), n = IARG(1); static Inst *t[4096]; int m = gather_objs(spec, t, 4096); return n >= 0 && n < m ? inst_val(t[n]) : V_real(-4); }
BI(instance_nearest) {
    UNUSED; int spec = spec_of(a[2]); static Inst *t[4096]; int m = gather_objs(spec, t, 4096); Inst *best = NULL; real bd = 1e30f;
    for (int i = 0; i < m; i++) { real dx = t[i]->x - ARG(0), dy = t[i]->y - ARG(1), d = dx * dx + dy * dy; if (d < bd) { bd = d; best = t[i]; } }
    return inst_val(best);
}
BI(instance_place) { UNUSED; Inst *s = SELF; if (!s) return V_real(-4); return inst_val(coll_place(s, ARG(0), ARG(1), spec_of(a[2]))); }
BI(place_meeting) { UNUSED; Inst *s = SELF; if (!s) return V_bool(0); return V_bool(coll_place(s, ARG(0), ARG(1), spec_of(a[2])) != NULL); }
BI(position_meeting) { UNUSED; return V_bool(coll_point(ARG(0), ARG(1), spec_of(a[2]), NULL) != NULL); }
BI(instance_position) { UNUSED; return inst_val(coll_point(ARG(0), ARG(1), spec_of(a[2]), NULL)); }
BI(collision_point) { UNUSED; return inst_val(coll_point(ARG(0), ARG(1), spec_of(a[2]), argc > 4 && V_truth(a[4]) ? SELF : NULL)); }
BI(collision_line) { UNUSED; return inst_val(coll_line(ARG(0), ARG(1), ARG(2), ARG(3), spec_of(a[4]), argc > 6 && V_truth(a[6]) ? SELF : NULL)); }
BI(collision_rectangle) { UNUSED; return inst_val(coll_rect(ARG(0), ARG(1), ARG(2), ARG(3), spec_of(a[4]), argc > 6 && V_truth(a[6]) ? SELF : NULL)); }
BI(collision_circle) { UNUSED; return inst_val(coll_circle(ARG(0), ARG(1), ARG(2), spec_of(a[3]), argc > 5 && V_truth(a[5]) ? SELF : NULL)); }
BI(collision_circle_list) {
    UNUSED; real x = ARG(0), y = ARG(1), rad = ARG(2); int spec = spec_of(a[3]); Inst *notme = (argc > 5 && V_truth(a[5])) ? SELF : NULL;
    Arr *l = dsget(a[6]); static Inst *t[4096]; int m = gather_objs(spec, t, 4096), cnt = 0;
    for (int i = 0; i < m; i++) {
        Inst *o = t[i]; if (o == notme) continue; real bl, bt, br, bb; if (!inst_bbox_at(o, o->x, o->y, &bl, &bt, &br, &bb)) continue;
        real cx = x < bl ? bl : x > br ? br : x, cy = y < bt ? bt : y > bb ? bb : y;
        if ((cx - x) * (cx - x) + (cy - y) * (cy - y) <= rad * rad) { if (l) arr_push(l, V_real((real)o->id)); cnt++; }
    }
    return V_real((real)cnt);
}
BI(mp_potential_step_object) {
    UNUSED; Inst *s = SELF; if (!s) return V_bool(0);
    real tx = ARG(0), ty = ARG(1), st = ARG(2); int spec = spec_of(a[3]);
    real dx = tx - s->x, dy = ty - s->y, dist = sqrtf(dx * dx + dy * dy);
    if (dist < 0.001f) return V_bool(1);
    if (st > dist) st = dist;
    real base = DEG(atan2f(-dy, dx));
    static const real offs[] = { 0, 20, -20, 45, -45, 70, -70, 90, -90, 120, -120 };
    for (int i = 0; i < 11; i++) {
        real ang = RAD(base + offs[i]), nx = s->x + cosf(ang) * st, ny = s->y - sinf(ang) * st;
        if (!coll_place(s, nx, ny, spec)) { s->x = nx; s->y = ny; return V_bool(dist - st < 0.001f); }
    }
    return V_bool(0);
}
BI(instance_create_layer) {
    UNUSED; real x = ARG(0), y = ARG(1); int layer = -1;
    if (a[2].t == T_STR) layer = layer_find(a[2].u.s->d); else layer = (int)V_toreal(a[2]);
    int obj = IARG(3);
    Inst *in = inst_create(x, y, layer_depth(layer), obj); if (!in) return V_real(-4);
    in->layer = layer;
    if (argc > 4 && a[4].t == T_STRUCT) { Struct *vs = a[4].u.o; for (int i = 0; i < vs->m.cap; i++) if (vs->m.e[i].key) { if (vs->m.e[i].key <= NBV) builtin_var_set(in, vs->m.e[i].key, vs->m.e[i].v); else *map_set(&in->s.m, vs->m.e[i].key) = vs->m.e[i].v; } }
    inst_run_create(in);
    return V_real((real)in->id);
}
BI(instance_create_depth) {
    UNUSED; Inst *in = inst_create(ARG(0), ARG(1), IARG(2), IARG(3)); if (!in) return V_real(-4);
    if (argc > 4 && a[4].t == T_STRUCT) { Struct *vs = a[4].u.o; for (int i = 0; i < vs->m.cap; i++) if (vs->m.e[i].key) { if (vs->m.e[i].key <= NBV) builtin_var_set(in, vs->m.e[i].key, vs->m.e[i].v); else *map_set(&in->s.m, vs->m.e[i].key) = vs->m.e[i].v; } }
    inst_run_create(in); return V_real((real)in->id);
}
BI(instance_destroy) {
    UNUSED;
    if (argc) { static Inst *t[4096]; int spec = spec_of(a[0]); int m = gather_objs(spec, t, 4096); for (int i = 0; i < m; i++) inst_destroy(t[i]); }
    else if (SELF) inst_destroy(SELF);
    return V_undef();
}
BI(instance_deactivate_object) { UNUSED; static Inst *t[4096]; int m = gather_objs(spec_of(a[0]), t, 4096); for (int i = 0; i < m; i++) inst_deactivate(t[i]); return V_undef(); }
BI(instance_deactivate_all) { UNUSED; inst_deactivate_all(argc && V_truth(a[0]) ? SELF : NULL); return V_undef(); }
BI(instance_activate_all) { UNUSED; inst_activate_all(); return V_undef(); }
BI(instance_activate_object) { UNUSED; return V_undef(); }
BI(event_inherited) { UNUSED; eng_event_inherited(c); return V_undef(); }
BI(object_get_name) { UNUSED; int o = IARG(0); return o >= 0 && o < G.nobjects ? V_cstr(G.objects[o].name) : V_cstr("<undefined>"); }
BI(object_get_sprite) { UNUSED; int o = IARG(0); return V_real(o >= 0 && o < G.nobjects ? (real)G.objects[o].sprite : -1); }
BI(room_goto) { UNUSED; engine_goto_room(IARG(0)); return V_undef(); }
BI(room_goto_next) { UNUSED; engine_goto_room(g_room + 1); return V_undef(); }
BI(room_restart) { UNUSED; engine_goto_room(g_room); return V_undef(); }
BI(game_restart) { UNUSED; engine_restart(); return V_undef(); }
BI(game_end) { UNUSED; engine_quit(); return V_undef(); }
BI(game_set_speed) { UNUSED; return V_undef(); }
BI(game_get_speed) { UNUSED; return V_real(60); }
BI(layer_get_id) { UNUSED; if (argc && a[0].t == T_STR) return V_real((real)layer_find(a[0].u.s->d)); return V_real(-1); }
BI(layer_get_depth) { UNUSED; return V_real((real)layer_depth(IARG(0))); }

/* ====== entrada ====== */
static int keymap(int k) {
    switch (k) {
    case 37: return KEY_LEFT; case 38: return KEY_UP; case 39: return KEY_RIGHT; case 40: return KEY_DOWN;
    case 32: return KEY_SPACE; case 16: return KEY_SHIFT; case 13: return KEY_ENTER; case 27: return KEY_ESC;
    case 114: return KEY_F3; case 115: return KEY_F4;
    case 'W': return KEY_W; case 'A': return KEY_A; case 'S': return KEY_S; case 'D': return KEY_D;
    case 'R': return KEY_R; case 'P': return KEY_P; case 'F': return KEY_F;
    }
    return -1;
}
BI(keyboard_check) { UNUSED; int k = IARG(0); if (k == 0 || k == -1) { for (int i = 0; i < KEY__N; i++) if (g_kdown[i]) return V_bool(1); return V_bool(0); } k = keymap(k); return V_bool(k >= 0 && g_kdown[k]); }
BI(keyboard_check_pressed) { UNUSED; int k = IARG(0); if (k == 0 || k == -1) { for (int i = 0; i < KEY__N; i++) if (g_kpress[i]) return V_bool(1); return V_bool(0); } k = keymap(k); return V_bool(k >= 0 && g_kpress[k]); }
BI(keyboard_check_released) { UNUSED; int k = keymap(IARG(0)); return V_bool(k >= 0 && g_krel[k]); }
static int mbidx(int b) { return b == 1 ? 0 : b == 2 ? 1 : b == 3 ? 2 : -1; }
BI(mouse_check_button) { UNUSED; int b = IARG(0); if (b == -1) return V_bool(g_mdown[0] || g_mdown[1] || g_mdown[2]); b = mbidx(b); return V_bool(b >= 0 && g_mdown[b]); }
BI(mouse_check_button_pressed) { UNUSED; int b = IARG(0); if (b == -1) return V_bool(g_mpress[0] || g_mpress[1] || g_mpress[2]); b = mbidx(b); return V_bool(b >= 0 && g_mpress[b]); }
BI(mouse_check_button_released) { UNUSED; int b = mbidx(IARG(0)); return V_bool(b >= 0 && g_mrel[b]); }
BI(keyboard_clear) { UNUSED; return V_undef(); }
BI(io_clear) { UNUSED; return V_undef(); }

/* ====== camera / janela / display ====== */
BI(camera_get_view_x) { UNUSED; return V_real(cam_x); }
BI(camera_get_view_y) { UNUSED; return V_real(cam_y); }
BI(camera_get_view_width) { UNUSED; return V_real(cam_w); }
BI(camera_get_view_height) { UNUSED; return V_real(cam_h); }
BI(camera_set_view_pos) { UNUSED; cam_x = ARG(1); cam_y = ARG(2); return V_undef(); }
BI(camera_set_view_size) { UNUSED; cam_w = ARG(1); cam_h = ARG(2); return V_undef(); }
BI(display_get_gui_width) { UNUSED; return V_real((real)G.gui_w); }
BI(display_get_gui_height) { UNUSED; return V_real((real)G.gui_h); }
BI(display_get_width) { UNUSED; return V_real((real)G.gui_w); }
BI(display_get_height) { UNUSED; return V_real((real)G.gui_h); }
BI(zero) { UNUSED; return V_real(0); }
BI(noop) { UNUSED; return V_undef(); }
BI(application_get_position) { UNUSED; Arr *r = arr_new(4); r->v[0] = V_real(0); r->v[1] = V_real(0); r->v[2] = V_real((real)G.gui_w); r->v[3] = V_real((real)G.gui_h); return V_arr_(r); }

/* ====== audio (sem som) ====== */
BI(audio_play_sound) { UNUSED; return V_real(0); }
BI(audio_is_playing) { UNUSED; return V_bool(0); }

/* ====== sprites ====== */
static Sprite *spr_of(Value v) { int i = (int)V_toreal(v); return (i >= 0 && i < G.nsprites) ? &G.sprites[i] : NULL; }
BI(sprite_get_width) { UNUSED; Sprite *s = spr_of(a[0]); return V_real(s ? (real)s->w : 0); }
BI(sprite_get_height) { UNUSED; Sprite *s = spr_of(a[0]); return V_real(s ? (real)s->h : 0); }
BI(sprite_get_xoffset) { UNUSED; Sprite *s = spr_of(a[0]); return V_real(s ? (real)s->xo : 0); }
BI(sprite_get_yoffset) { UNUSED; Sprite *s = spr_of(a[0]); return V_real(s ? (real)s->yo : 0); }
BI(sprite_get_number) { UNUSED; Sprite *s = spr_of(a[0]); return V_real(s ? (real)s->nframes : 0); }
BI(sprite_get_speed) { UNUSED; Sprite *s = spr_of(a[0]); return V_real(s ? s->speed : 0); }
BI(sprite_get_speed_type) { UNUSED; Sprite *s = spr_of(a[0]); return V_real(s ? (real)s->speed_type : 0); }
BI(sprite_exists) { UNUSED; return V_bool(spr_of(a[0]) != NULL); }

/* ====== desenho ====== */
BI(draw_set_color) { UNUSED; d_color = (uint32_t)IARG(0) & 0xFFFFFF; return V_undef(); }
BI(draw_set_alpha) { UNUSED; d_alpha = ARG(0); return V_undef(); }
BI(draw_set_font) { UNUSED; d_font = IARG(0); return V_undef(); }
BI(draw_get_font) { UNUSED; return V_real((real)d_font); }
BI(draw_set_halign) { UNUSED; d_halign = IARG(0); return V_undef(); }
BI(draw_set_valign) { UNUSED; d_valign = IARG(0); return V_undef(); }
BI(draw_get_alpha) { UNUSED; return V_real(d_alpha); }
BI(draw_get_color) { UNUSED; return V_real((real)d_color); }

static int cur_surface = -1;
typedef struct Surf { int w, h; Sprite *lay; int frame; int used; } Surf;
static Surf surfs[16];
BI(surface_create) { UNUSED; for (int i = 0; i < 16; i++) if (!surfs[i].used) { surfs[i].used = 1; surfs[i].w = IARG(0); surfs[i].h = IARG(1); surfs[i].lay = NULL; return V_real((real)i); } return V_real(-1); }
BI(surface_exists) { UNUSED; int i = IARG(0); return V_bool(i >= 0 && i < 16 && surfs[i].used); }
BI(surface_free) { UNUSED; int i = IARG(0); if (i >= 0 && i < 16) surfs[i].used = 0; return V_undef(); }
BI(surface_set_target) { UNUSED; cur_surface = IARG(0); return V_undef(); }
BI(surface_reset_target) { UNUSED; cur_surface = -1; return V_undef(); }
BI(surface_get_width) { UNUSED; int i = IARG(0); return V_real(i >= 0 && i < 16 ? (real)surfs[i].w : 0); }
BI(surface_get_height) { UNUSED; int i = IARG(0); return V_real(i >= 0 && i < 16 ? (real)surfs[i].h : 0); }
typedef struct Buf { int used; Sprite *lay; int frame; int w; } Buf;
static Buf bufs[16];
BI(buffer_create) { UNUSED; for (int i = 0; i < 16; i++) if (!bufs[i].used) { bufs[i].used = 1; bufs[i].lay = NULL; return V_real((real)i); } return V_real(-1); }
BI(buffer_delete) { UNUSED; int i = IARG(0); if (i >= 0 && i < 16) bufs[i].used = 0; return V_undef(); }
BI(buffer_get_surface) { UNUSED; int b = IARG(0), s = IARG(1); if (b >= 0 && b < 16 && s >= 0 && s < 16) { bufs[b].lay = surfs[s].lay; bufs[b].frame = surfs[s].frame; bufs[b].w = surfs[s].w; } return V_undef(); }
BI(buffer_peek) {
    UNUSED; int b = IARG(0), pos = IARG(1);
    if (b < 0 || b >= 16 || !bufs[b].lay || bufs[b].w <= 0) return V_real(0);
    Sprite *sp = bufs[b].lay; int px = (pos / 4) % bufs[b].w, py = (pos / 4) / bufs[b].w, ch = pos & 3;
    int cx = px / sp->grid_cell, cy = py / sp->grid_cell; if (cx >= sp->grid_w) cx = sp->grid_w - 1; if (cy >= sp->grid_h) cy = sp->grid_h - 1;
    const uint8_t *q = sp->grid + (((size_t)bufs[b].frame * sp->grid_h + cy) * sp->grid_w + cx) * 4;
    int al = q[3]; int v = q[ch];
    if (ch < 3 && al < 255) v = v * al / 255;
    return V_real((real)v);
}

static Sprite *sprite_for_draw(Value v, Value sub, int *frame, Inst *self) {
    Sprite *sp = spr_of(v); if (!sp || sp->nframes <= 0) return NULL;
    int f = (int)floorf(V_toreal(sub));
    if (V_toreal(sub) < 0) f = self ? (int)floorf(self->image_index) : 0;
    f %= sp->nframes; if (f < 0) f += sp->nframes; *frame = f; return sp;
}
BI(draw_sprite_ext) {
    UNUSED; int f; Sprite *sp = sprite_for_draw(a[0], a[1], &f, SELF); if (!sp) return V_undef();
    if (cur_surface >= 0) { if (sp->grid_cell) { surfs[cur_surface].lay = sp; surfs[cur_surface].frame = f; } return V_undef(); }
    eng_draw_sprite(sp, f, ARG(2), ARG(3), ARG(4), ARG(5), ARG(6), (uint32_t)IARG(7) & 0xFFFFFF, ARG(8)); return V_undef();
}
BI(draw_sprite) {
    UNUSED; int f; Sprite *sp = sprite_for_draw(a[0], a[1], &f, SELF); if (!sp) return V_undef();
    if (cur_surface >= 0) { if (sp->grid_cell) { surfs[cur_surface].lay = sp; surfs[cur_surface].frame = f; } return V_undef(); }
    eng_draw_sprite(sp, f, ARG(2), ARG(3), 1, 1, 0, 0xFFFFFF, d_alpha); return V_undef();
}
BI(draw_sprite_stretched) {
    UNUSED; int f; Sprite *sp = sprite_for_draw(a[0], a[1], &f, SELF); if (!sp || cur_surface >= 0) return V_undef();
    eng_draw_sprite(sp, f, ARG(2) + sp->xo * ARG(4) / sp->w, ARG(3) + sp->yo * ARG(5) / sp->h, ARG(4) / sp->w, ARG(5) / sp->h, 0, 0xFFFFFF, d_alpha); return V_undef();
}
BI(draw_self) { UNUSED; if (SELF && cur_surface < 0) eng_draw_self(SELF); return V_undef(); }
BI(draw_rectangle) { UNUSED; if (cur_surface >= 0) return V_undef(); real x1 = ARG(0) * g_sc + g_ox, y1 = ARG(1) * g_sc + g_oy, x2 = ARG(2) * g_sc + g_ox, y2 = ARG(3) * g_sc + g_oy; gfx_rect(x1, y1, x2, y2, d_color, d_alpha, argc > 4 && V_truth(a[4])); return V_undef(); }
BI(draw_rectangle_color) { UNUSED; real x1 = ARG(0) * g_sc + g_ox, y1 = ARG(1) * g_sc + g_oy, x2 = ARG(2) * g_sc + g_ox, y2 = ARG(3) * g_sc + g_oy; gfx_rect(x1, y1, x2, y2, (uint32_t)IARG(4) & 0xFFFFFF, d_alpha, argc > 8 && V_truth(a[8])); return V_undef(); }
BI(draw_line_width) { UNUSED; gfx_line(ARG(0) * g_sc + g_ox, ARG(1) * g_sc + g_oy, ARG(2) * g_sc + g_ox, ARG(3) * g_sc + g_oy, ARG(4) * g_sc, d_color, d_color, d_alpha); return V_undef(); }
BI(draw_line) { UNUSED; gfx_line(ARG(0) * g_sc + g_ox, ARG(1) * g_sc + g_oy, ARG(2) * g_sc + g_ox, ARG(3) * g_sc + g_oy, g_sc, d_color, d_color, d_alpha); return V_undef(); }
BI(draw_line_colour) { UNUSED; gfx_line(ARG(0) * g_sc + g_ox, ARG(1) * g_sc + g_oy, ARG(2) * g_sc + g_ox, ARG(3) * g_sc + g_oy, g_sc, (uint32_t)IARG(4) & 0xFFFFFF, (uint32_t)IARG(5) & 0xFFFFFF, d_alpha); return V_undef(); }
BI(draw_line_width_colour) { UNUSED; gfx_line(ARG(0) * g_sc + g_ox, ARG(1) * g_sc + g_oy, ARG(2) * g_sc + g_ox, ARG(3) * g_sc + g_oy, ARG(4) * g_sc, (uint32_t)IARG(5) & 0xFFFFFF, (uint32_t)IARG(6) & 0xFFFFFF, d_alpha); return V_undef(); }
BI(draw_circle) { UNUSED; gfx_circle(ARG(0) * g_sc + g_ox, ARG(1) * g_sc + g_oy, ARG(2) * g_sc, d_color, d_color, argc > 3 && V_truth(a[3]), d_alpha); return V_undef(); }
BI(draw_circle_color) { UNUSED; gfx_circle(ARG(0) * g_sc + g_ox, ARG(1) * g_sc + g_oy, ARG(2) * g_sc, (uint32_t)IARG(3) & 0xFFFFFF, (uint32_t)IARG(4) & 0xFFFFFF, argc > 5 && V_truth(a[5]), d_alpha); return V_undef(); }
BI(draw_ellipse) { UNUSED; gfx_ellipse(ARG(0) * g_sc + g_ox, ARG(1) * g_sc + g_oy, ARG(2) * g_sc + g_ox, ARG(3) * g_sc + g_oy, d_color, d_color, argc > 4 && V_truth(a[4]), d_alpha); return V_undef(); }
BI(gpu_set_blendmode) { UNUSED; blend_mode = IARG(0); gfx_set_blend(blend_mode == 1); return V_undef(); }
BI(gpu_get_blendmode) { UNUSED; return V_real((real)blend_mode); }
BI(gpu_set_fog) { UNUSED; gfx_set_fog(argc && V_truth(a[0]), argc > 1 ? ((uint32_t)IARG(1) & 0xFFFFFF) : 0xFFFFFF); return V_undef(); }
BI(effect_create_above) { UNUSED; eng_effect(IARG(0), ARG(1), ARG(2), ARG(3), (uint32_t)IARG(4) & 0xFFFFFF); return V_undef(); }

/* ---- texto ---- */
static Font *cur_font(void) { int f = d_font; if (f < 0 || f >= G.nfonts) f = 0; return G.nfonts ? &G.fonts[f] : NULL; }
static Glyph *glyph_of(Font *f, int ch) {
    int lo = 0, hi = f->nglyphs - 1;
    while (lo <= hi) { int mid = (lo + hi) / 2; if (f->glyphs[mid].ch == ch) return &f->glyphs[mid]; if (f->glyphs[mid].ch < ch) lo = mid + 1; else hi = mid - 1; }
    return NULL;
}
static int utf8_next(const char **p) {
    const uint8_t *s = (const uint8_t *)*p; int c = *s++;
    if (c < 0x80) {} else if ((c & 0xE0) == 0xC0) { c = ((c & 0x1F) << 6) | (*s++ & 0x3F); }
    else if ((c & 0xF0) == 0xE0) { c = ((c & 0x0F) << 12) | ((s[0] & 0x3F) << 6) | (s[1] & 0x3F); s += 2; }
    else { c = '?'; s += 3; }
    *p = (const char *)s; return c;
}
static real line_width(Font *f, const char *s, const char *end) {
    real w = 0; while (s < end) { int ch = utf8_next(&s); Glyph *g = glyph_of(f, ch); if (g) w += g->shift; } return w;
}
static void text_size(const char *s, real *w, real *h) {
    Font *f = cur_font(); if (!f) { *w = *h = 0; return; }
    real mw = 0; int lines = 1; const char *ls = s;
    for (const char *p = s;; p++) { if (*p == '\n' || !*p) { real lw = line_width(f, ls, p); if (lw > mw) mw = lw; ls = p + 1; if (!*p) break; lines++; } }
    *w = mw; *h = (real)lines * f->lineh;
}
static void text_draw(real x, real y, const char *s, real xs, real ys, uint32_t col, real alpha) {
    Font *f = cur_font(); if (!f) return;
    real tw, th; text_size(s, &tw, &th);
    real oy = d_valign == 1 ? -th * ys / 2 : d_valign == 2 ? -th * ys : 0;
    Sprite *atlas = &G.sprites[f->atlas];
    const char *ls = s; real ly = y + oy;
    for (const char *p = s;; p++) {
        if (*p == '\n' || !*p) {
            real lw = line_width(f, ls, p);
            real px = x + (d_halign == 1 ? -lw * xs / 2 : d_halign == 2 ? -lw * xs : 0);
            const char *q = ls;
            while (q < p) {
                int ch = utf8_next(&q); Glyph *g = glyph_of(f, ch); if (!g) continue;
                if (g->w > 0 && g->h > 0)
                    gfx_sprite_part(atlas, 0, g->x, g->y, g->w, g->h, (px + g->offset * xs) * g_sc + g_ox, ly * g_sc + g_oy, xs * g_sc, ys * g_sc, 0, col, alpha);
                px += g->shift * xs;
            }
            ly += f->lineh * ys; ls = p + 1; if (!*p) break;
        }
    }
}
BI(string_width) { UNUSED; char b[64]; real w, h; text_size(V_cstr_of(a[0], b, 64), &w, &h); return V_real(w); }
BI(string_height) { UNUSED; char b[64]; real w, h; text_size(V_cstr_of(a[0], b, 64), &w, &h); return V_real(h); }
BI(draw_text) { UNUSED; char b[64]; if (cur_surface >= 0) return V_undef(); text_draw(ARG(0), ARG(1), V_cstr_of(a[2], b, 64), 1, 1, d_color, d_alpha); return V_undef(); }
BI(draw_text_transformed) { UNUSED; char b[64]; text_draw(ARG(0), ARG(1), V_cstr_of(a[2], b, 64), ARG(3), ARG(4), d_color, d_alpha); return V_undef(); }
BI(draw_text_colour) { UNUSED; char b[64]; text_draw(ARG(0), ARG(1), V_cstr_of(a[2], b, 64), 1, 1, (uint32_t)IARG(3) & 0xFFFFFF, argc > 7 ? ARG(7) : d_alpha); return V_undef(); }

/* ====== registro ====== */
#define R(n) builtin_register(#n, bi_##n)
#define RA(alias, n) builtin_register(alias, bi_##n)
void builtins_init(void) {
    R(sin); R(cos); R(tan); R(dsin); R(dcos); R(dtan); R(arctan2); RA("darctan2", arctan2); R(arctan); R(arccos); R(arcsin); R(sqrt); R(sqr); R(power); R(exp); R(ln);
    R(abs); R(sign); R(round); R(floor); R(ceil); R(trunc); R(frac); R(degtorad); R(radtodeg); R(min); R(max); R(clamp); R(lerp);
    R(point_distance); R(point_direction); R(lengthdir_x); R(lengthdir_y); R(angle_difference);
    R(random); R(random_range); R(irandom); R(irandom_range); R(choose); R(randomize); R(random_set_seed);
    R(make_color_rgb); RA("make_colour_rgb", make_color_rgb); R(merge_color); RA("merge_colour", merge_color);
    R(color_get_red); R(color_get_green); R(color_get_blue);
    R(is_undefined); R(is_array); R(is_struct); R(is_string); R(is_real); R(is_method); R(real); R(string); R(string_length); R(string_upper); R(string_lower); R(ord); R(chr); R(string_copy);
    R(array_length); R(array_push); R(array_pop); R(array_delete); R(array_insert); R(array_create); R(array_resize); R(array_copy); R(array_contains);
    R(show_debug_message); R(asset_get_index);
    R(variable_instance_exists); R(variable_instance_get); R(variable_instance_set); R(variable_global_exists); R(variable_global_get); R(variable_global_set); R(struct_get_names);
    R(ds_list_create); R(ds_list_destroy); R(ds_list_clear); R(ds_list_add); R(ds_list_size); R(ds_list_find_index); R(ds_list_find_value); R(ds_list_delete);
    R(instance_exists); R(instance_number); R(instance_find); R(instance_nearest); R(instance_place); R(place_meeting); R(position_meeting); R(instance_position);
    R(collision_point); R(collision_line); R(collision_rectangle); R(collision_circle); R(collision_circle_list); R(mp_potential_step_object);
    R(instance_create_layer); R(instance_create_depth); R(instance_destroy); R(instance_deactivate_object); R(instance_deactivate_all); R(instance_activate_all); R(instance_activate_object);
    R(event_inherited); R(object_get_name); R(object_get_sprite); R(room_goto); R(room_goto_next); R(room_restart); R(game_restart); R(game_end); R(game_set_speed); R(game_get_speed);
    R(layer_get_id); R(layer_get_depth);
    R(keyboard_check); R(keyboard_check_pressed); R(keyboard_check_released); R(mouse_check_button); R(mouse_check_button_pressed); R(mouse_check_button_released); R(keyboard_clear); R(io_clear);
    R(camera_get_view_x); R(camera_get_view_y); R(camera_get_view_width); R(camera_get_view_height); R(camera_set_view_pos); R(camera_set_view_size);
    R(display_get_gui_width); R(display_get_gui_height); R(display_get_width); R(display_get_height); R(application_get_position);
    RA("window_get_fullscreen", zero); RA("window_get_x", zero); RA("window_get_y", zero); RA("window_set_fullscreen", noop); RA("window_set_position", noop); RA("window_set_size", noop); RA("window_set_cursor", noop);
    RA("display_set_gui_size", noop); RA("application_surface_draw_enable", noop); RA("shader_set", noop); RA("shader_reset", noop); RA("shader_set_uniform_f", noop); RA("shader_get_uniform", zero);
    RA("draw_clear_alpha", noop); RA("draw_clear", noop); RA("draw_surface", noop); RA("draw_surface_stretched", noop); RA("gpu_set_alphatestenable", noop); RA("gpu_set_texfilter", noop); RA("texture_set_interpolation", noop);
    R(audio_play_sound); R(audio_is_playing); RA("audio_sound_gain", noop); RA("audio_sound_pitch", noop); RA("audio_stop_sound", noop); RA("audio_stop_all", noop); RA("audio_pause_all", noop); RA("audio_resume_all", noop); RA("audio_group_load", noop);
    R(sprite_get_width); R(sprite_get_height); R(sprite_get_xoffset); R(sprite_get_yoffset); R(sprite_get_number); R(sprite_get_speed); R(sprite_get_speed_type); R(sprite_exists);
    R(draw_set_color); RA("draw_set_colour", draw_set_color); R(draw_set_alpha); R(draw_set_font); R(draw_get_font); R(draw_set_halign); R(draw_set_valign); R(draw_get_alpha); R(draw_get_color);
    R(surface_create); R(surface_exists); R(surface_free); R(surface_set_target); R(surface_reset_target); R(surface_get_width); R(surface_get_height);
    R(buffer_create); R(buffer_delete); R(buffer_get_surface); R(buffer_peek);
    R(draw_sprite_ext); R(draw_sprite); R(draw_sprite_stretched); R(draw_self); R(draw_rectangle); R(draw_rectangle_color); RA("draw_rectangle_colour", draw_rectangle_color);
    R(draw_line_width); R(draw_line); R(draw_line_colour); RA("draw_line_color", draw_line_colour); R(draw_line_width_colour); RA("draw_line_width_color", draw_line_width_colour);
    R(draw_circle); R(draw_circle_color); RA("draw_circle_colour", draw_circle_color); R(draw_ellipse);
    R(gpu_set_blendmode); R(gpu_get_blendmode); R(gpu_set_fog); R(effect_create_above);
    R(string_width); R(string_height); R(draw_text); R(draw_text_transformed); R(draw_text_colour); RA("draw_text_color", draw_text_colour);

    /* constantes */
    static const struct { const char *n; real v; } K[] = {
        {"c_white", 0xFFFFFF}, {"c_black", 0}, {"c_red", 0x0000FF}, {"c_yellow", 0x00FFFF}, {"c_lime", 0x00FF00}, {"c_orange", 0x4080FF},
        {"c_blue", 0xFF0000}, {"c_purple", 0x800080}, {"c_gray", 0x808080}, {"c_grey", 0x808080}, {"c_aqua", 0xFFFF00}, {"c_fuchsia", 0xFF00FF},
        {"c_green", 0x008000}, {"c_ltgray", 0xC0C0C0}, {"c_ltgrey", 0xC0C0C0}, {"c_dkgray", 0x404040}, {"c_dkgrey", 0x404040}, {"c_maroon", 0x000080},
        {"c_navy", 0x800000}, {"c_olive", 0x008080}, {"c_teal", 0x808000}, {"c_silver", 0xC0C0C0},
        {"fa_left", 0}, {"fa_center", 1}, {"fa_right", 2}, {"fa_top", 0}, {"fa_middle", 1}, {"fa_bottom", 2},
        {"bm_normal", 0}, {"bm_add", 1}, {"bm_max", 2}, {"bm_subtract", 3},
        {"vk_left", 37}, {"vk_up", 38}, {"vk_right", 39}, {"vk_down", 40}, {"vk_space", 32}, {"vk_shift", 16}, {"vk_enter", 13}, {"vk_escape", 27},
        {"vk_f3", 114}, {"vk_f4", 115}, {"vk_anykey", -1}, {"vk_nokey", 0},
        {"mb_left", 1}, {"mb_right", 2}, {"mb_middle", 3}, {"mb_any", -1},
        {"ef_explosion", 0}, {"ef_ring", 1}, {"ef_ellipse", 2}, {"ef_firework", 3}, {"ef_smoke", 4}, {"ef_smokeup", 5}, {"ef_star", 6}, {"ef_spark", 7}, {"ef_flare", 8}, {"ef_cloud", 9}, {"ef_rain", 10}, {"ef_snow", 11},
        {"buffer_fixed", 0}, {"buffer_grow", 1}, {"buffer_u8", 1}, {"buffer_s8", 2}, {"buffer_u16", 3},
        {"application_surface", -1}, {"gamespeed_fps", 0}, {"spritespeed_framespersecond", 0}, {"spritespeed_framespergameframe", 1}, {"gamespeed_microseconds", 1}, {"noone", -4}, {"all", -3}, {"pi", PI_F},
    };
    for (unsigned i = 0; i < sizeof K / sizeof K[0]; i++) const_define(K[i].n, K[i].v);
}
