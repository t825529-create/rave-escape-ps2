/* gml_core.c - simbolos, heap, GC, mapas, conversoes */
#include "gml.h"
#include "engine.h"
#include <stdarg.h>

/* ================= simbolos ================= */
typedef struct SymEnt { char *name; uint32_t hash; } SymEnt;
static SymEnt *syms; static int nsyms = 1, capsyms;
static int *symtab; static int symtab_cap;

static uint32_t hash_str(const char *s, int n) {
    uint32_t h = 2166136261u;
    for (int i = 0; i < n; i++) { h ^= (uint8_t)s[i]; h *= 16777619u; }
    return h ? h : 1;
}
static void symtab_rehash(int cap) {
    free(symtab);
    symtab = (int *)calloc(cap, sizeof(int)); symtab_cap = cap;
    for (int i = 1; i < nsyms; i++) {
        uint32_t p = syms[i].hash & (cap - 1);
        while (symtab[p]) p = (p + 1) & (cap - 1);
        symtab[p] = i;
    }
}
int sym_find(const char *s) {
    if (!symtab) return 0;
    int n = (int)strlen(s); uint32_t h = hash_str(s, n);
    uint32_t p = h & (symtab_cap - 1);
    while (symtab[p]) {
        SymEnt *e = &syms[symtab[p]];
        if (e->hash == h && strcmp(e->name, s) == 0) return symtab[p];
        p = (p + 1) & (symtab_cap - 1);
    }
    return 0;
}
int sym_intern(const char *s) {
    int f = sym_find(s); if (f) return f;
    if (!symtab) symtab_rehash(4096);
    if (nsyms >= capsyms) { capsyms = capsyms ? capsyms * 2 : 2048; syms = (SymEnt *)realloc(syms, capsyms * sizeof(SymEnt)); }
    int n = (int)strlen(s);
    syms[nsyms].name = (char *)malloc(n + 1); memcpy(syms[nsyms].name, s, n + 1);
    syms[nsyms].hash = hash_str(s, n);
    nsyms++;
    if (nsyms * 2 > symtab_cap) symtab_rehash(symtab_cap * 2); else {
        uint32_t p = syms[nsyms - 1].hash & (symtab_cap - 1);
        while (symtab[p]) p = (p + 1) & (symtab_cap - 1);
        symtab[p] = nsyms - 1;
    }
    return nsyms - 1;
}
const char *sym_name(int id) { return (id > 0 && id < nsyms) ? syms[id].name : "?"; }

/* ================= heap + GC ================= */
static Hdr *heap_head;
size_t gc_alloc_since;
static void (*root_fns[8])(void); static int nroots;
void gc_add_root_fn(void (*fn)(void)) { root_fns[nroots++] = fn; }

static void *halloc(size_t sz, int kind) {
    Hdr *h = (Hdr *)calloc(1, sz);
    if (!h) { fprintf(stderr, "OOM\n"); exit(1); }
    h->kind = (uint8_t)kind; h->next = heap_head; heap_head = h;
    gc_alloc_since += sz;
    return h;
}
Str *str_new(const char *s, int len) {
    Str *o = (Str *)halloc(sizeof(Str) + len, K_STR);
    o->len = len; if (s) memcpy(o->d, s, len); o->d[len] = 0; return o;
}
Str *str_perm(const char *s, int len) {
    Str *o = (Str *)calloc(1, sizeof(Str) + len);
    o->h.kind = K_STR; o->h.mark = 1; o->len = len; if (s) memcpy(o->d, s, len); o->d[len] = 0; return o;
}
Value V_cstr(const char *s) { return V_str_(str_new(s, (int)strlen(s))); }
Arr *arr_new(int n) {
    Arr *a = (Arr *)halloc(sizeof(Arr), K_ARR);
    a->n = n; a->cap = n < 4 ? 4 : n; a->v = (Value *)calloc(a->cap, sizeof(Value));
    gc_alloc_since += a->cap * sizeof(Value);
    return a;
}
void arr_push(Arr *a, Value v) {
    if (a->n >= a->cap) { a->cap *= 2; a->v = (Value *)realloc(a->v, a->cap * sizeof(Value)); gc_alloc_since += a->cap * sizeof(Value) / 2; }
    a->v[a->n++] = v;
}
Struct *struct_new(void) { return (Struct *)halloc(sizeof(Struct), K_STRUCT); }
Func *func_new(FuncDef *d, Struct *self) { Func *f = (Func *)halloc(sizeof(Func), K_FUNC); f->def = d; f->self = self; return f; }
void *gc_alloc_inst(size_t sz) { return halloc(sz, K_INST); }

void gc_mark_value(Value v);
void gc_mark_struct(Struct *o) {
    if (!o || o->h.mark) return;
    o->h.mark = 1;
    for (int i = 0; i < o->m.cap; i++) if (o->m.e[i].key) gc_mark_value(o->m.e[i].v);
}
void gc_mark_value(Value v) {
    switch (v.t) {
    case T_STR: v.u.s->h.mark = 1; break;
    case T_ARR: { Arr *a = v.u.a; if (a->h.mark) break; a->h.mark = 1; for (int i = 0; i < a->n; i++) gc_mark_value(a->v[i]); break; }
    case T_STRUCT: gc_mark_struct(v.u.o); break;
    case T_FUNC: { Func *f = v.u.f; if (f->h.mark) break; f->h.mark = 1; if (f->self) gc_mark_struct(f->self); break; }
    }
}
static void free_obj(Hdr *h) {
    switch (h->kind) {
    case K_ARR: free(((Arr *)h)->v); break;
    case K_STRUCT: case K_INST: free(((Struct *)h)->m.e); break;
    }
    free(h);
}
void gc_collect(void) {
    gc_mark_struct(g_global);
    for (int i = 0; i < nroots; i++) root_fns[i]();
    Hdr **pp = &heap_head;
    while (*pp) {
        Hdr *h = *pp;
        if (h->mark) { h->mark = 0; pp = &h->next; }
        else { *pp = h->next; free_obj(h); }
    }
    gc_alloc_since = 0;
}

/* ================= mapas ================= */
static void map_grow(Map *m) {
    int nc = m->cap ? m->cap * 2 : 8;
    MapEnt *ne = (MapEnt *)calloc(nc, sizeof(MapEnt));
    for (int i = 0; i < m->cap; i++) if (m->e[i].key) {
        uint32_t p = ((uint32_t)m->e[i].key * 2654435761u) >> 3 & (nc - 1);
        while (ne[p].key) p = (p + 1) & (nc - 1);
        ne[p] = m->e[i];
    }
    free(m->e); m->e = ne; m->cap = nc;
}
Value *map_get(Map *m, int key) {
    if (!m->cap) return NULL;
    uint32_t p = ((uint32_t)key * 2654435761u) >> 3 & (m->cap - 1);
    while (m->e[p].key) { if (m->e[p].key == key) return &m->e[p].v; p = (p + 1) & (m->cap - 1); }
    return NULL;
}
Value *map_set(Map *m, int key) {
    if ((m->n + 1) * 2 > m->cap) map_grow(m);
    uint32_t p = ((uint32_t)key * 2654435761u) >> 3 & (m->cap - 1);
    while (m->e[p].key) { if (m->e[p].key == key) return &m->e[p].v; p = (p + 1) & (m->cap - 1); }
    m->e[p].key = key; m->e[p].v = V_undef(); m->n++;
    return &m->e[p].v;
}

/* ================= conversoes ================= */
real V_toreal(Value v) {
    switch (v.t) {
    case T_REAL: return v.u.r;
    case T_STR: return (real)atof(v.u.s->d);
    default: return 0;
    }
}
int V_truth(Value v) { return v.t == T_REAL && v.u.r >= 0.5f; }
static void fmt_real(real r, char *buf, int n) {
    if (r != r) { snprintf(buf, n, "NaN"); return; }
    if (fabsf(r) < 1e15f && r == floorf(r)) snprintf(buf, n, "%.0f", r);
    else {
        snprintf(buf, n, "%.2f", r);
        char *p = buf + strlen(buf) - 1;
        while (p > buf && *p == '0') *p-- = 0;
        if (*p == '.') *p = 0;
    }
}
const char *V_cstr_of(Value v, char *buf, int n) {
    switch (v.t) {
    case T_STR: return v.u.s->d;
    case T_REAL: fmt_real(v.u.r, buf, n); return buf;
    case T_UNDEF: return "undefined";
    case T_ARR: return "<array>";
    case T_STRUCT: return "<struct>";
    default: return "<function>";
    }
}
Value V_tostring(Value v) {
    if (v.t == T_STR) return v;
    char b[64]; const char *s = V_cstr_of(v, b, sizeof b);
    return V_cstr(s);
}
int V_equal(Value a, Value b) {
    if (a.t != b.t) return 0;
    switch (a.t) {
    case T_UNDEF: return 1;
    case T_REAL: return a.u.r == b.u.r;
    case T_STR: return a.u.s->len == b.u.s->len && memcmp(a.u.s->d, b.u.s->d, a.u.s->len) == 0;
    case T_ARR: return a.u.a == b.u.a;
    case T_STRUCT: return a.u.o == b.u.o;
    default: return a.u.f == b.u.f;
    }
}

/* ================= registros ================= */
static BuiltinFn *bi_tab; static int bi_cap;
void builtin_register(const char *name, BuiltinFn fn) {
    int s = sym_intern(name);
    if (s >= bi_cap) { int nc = s + 1024; bi_tab = (BuiltinFn *)realloc(bi_tab, nc * sizeof(BuiltinFn)); memset(bi_tab + bi_cap, 0, (nc - bi_cap) * sizeof(BuiltinFn)); bi_cap = nc; }
    bi_tab[s] = fn;
}
BuiltinFn builtin_lookup(int s) { return (s > 0 && s < bi_cap) ? bi_tab[s] : NULL; }

static FuncDef **sc_tab; static int sc_cap;
void script_define(int s, FuncDef *d) {
    if (s >= sc_cap) { int nc = s + 1024; sc_tab = (FuncDef **)realloc(sc_tab, nc * sizeof(FuncDef *)); memset(sc_tab + sc_cap, 0, (nc - sc_cap) * sizeof(FuncDef *)); sc_cap = nc; }
    sc_tab[s] = d;
}
FuncDef *script_lookup(int s) { return (s > 0 && s < sc_cap) ? sc_tab[s] : NULL; }

static Value *cn_tab; static uint8_t *cn_has; static int cn_cap;
static void const_set(int s, Value v) {
    if (s >= cn_cap) { int nc = s + 1024; cn_tab = (Value *)realloc(cn_tab, nc * sizeof(Value)); cn_has = (uint8_t *)realloc(cn_has, nc); memset(cn_has + cn_cap, 0, nc - cn_cap); cn_cap = nc; }
    cn_tab[s] = v; cn_has[s] = 1;
}
void const_define(const char *name, real v) { const_set(sym_intern(name), V_real(v)); }
int const_lookup(int s, Value *out) { if (s > 0 && s < cn_cap && cn_has[s]) { *out = cn_tab[s]; return 1; } return 0; }

Struct *g_global;
int gml_curline; const char *gml_cursrc = "";
void gml_warn(const char *fmt, ...) {
    static int count;
    if (count++ > 400) return;
    va_list ap; va_start(ap, fmt);
    fprintf(stderr, "[GML %s:%d] ", gml_cursrc, gml_curline);
    vfprintf(stderr, fmt, ap); fprintf(stderr, "\n");
    va_end(ap);
}
