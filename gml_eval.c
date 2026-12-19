/* gml_eval.c - avaliador da AST */
#include "gml.h"
#include "engine.h"
#include <math.h>

enum { ST_NORMAL = 0, ST_BREAK, ST_CONT, ST_RETURN, ST_EXIT };

/* fornecidos pela engine */
Struct *eng_value_to_struct(Value v);
int eng_collect_with(Value v, Ctx *c, Struct **out, int cap);
Value eng_self_value(Struct *s);
int eng_special_index_get(Node *base, Ctx *c, Value idx, Value *out);
int eng_special_index_set(Node *base, Ctx *c, Value idx, Value v);

Value dslist_get(Value id, int i);
void dslist_set(Value id, int i, Value v);
static Value eval(Node *n, Ctx *c);
static int exec(Node *n, Ctx *c);
static int depth_guard;

static Value copy_if_array(Node *src, Value v) {
    if (v.t == T_ARR && (src->k == N_VAR || src->k == N_LOCAL || src->k == N_MEMBER || src->k == N_INDEX || src->k == N_GVAR || src->k == N_INDEXS)) {
        Arr *o = v.u.a, *a = arr_new(o->n);
        memcpy(a->v, o->v, o->n * sizeof(Value)); return V_arr_(a);
    }
    return v;
}

static Struct *to_struct(Value v) { return v.t == T_STRUCT ? v.u.o : (v.t == T_REAL ? eng_value_to_struct(v) : NULL); }

static Value member_get(Struct *s, int sym) {
    if (!s) { gml_warn("acesso a membro '%s' de instancia inexistente", sym_name(sym)); return V_undef(); }
    if (sym <= NBV && s->inst) return builtin_var_get(s->inst, sym);
    Value *p = map_get(&s->m, sym);
    if (p) return *p;
    int f; Value g = global_builtin_get(sym, &f); (void)g;
    return V_undef();
}

static Value read_var(Ctx *c, Node *n) {
    int sym = n->sym; Struct *s = c->self;
    if (s) {
        if (sym <= NBV && s->inst) return builtin_var_get(s->inst, sym);
        Value *p = map_get(&s->m, sym); if (p) return *p;
    }
    Value cv; if (const_lookup(sym, &cv)) return cv;
    int f; Value gv = global_builtin_get(sym, &f); if (f) return gv;
    FuncDef *d = script_lookup(sym); if (d) return V_func_(func_new(d, NULL));
    gml_curline = n->line;
    gml_warn("variavel '%s' nao definida", sym_name(sym));
    return V_undef();
}

static Value bin_op(int op, Value a, Value b) {
    switch (op) {
    case O_ADD:
        if (a.t == T_STR || b.t == T_STR) {
            char b1[64], b2[64]; const char *s1 = V_cstr_of(a, b1, 64), *s2 = V_cstr_of(b, b2, 64);
            int l1 = (int)strlen(s1), l2 = (int)strlen(s2);
            Str *r = str_new(NULL, l1 + l2); memcpy(r->d, s1, l1); memcpy(r->d + l1, s2, l2); r->d[l1 + l2] = 0;
            return V_str_(r);
        }
        return V_real(V_toreal(a) + V_toreal(b));
    case O_SUB: return V_real(V_toreal(a) - V_toreal(b));
    case O_MUL: return V_real(V_toreal(a) * V_toreal(b));
    case O_DIV: { real d = V_toreal(b); return V_real(d == 0 ? 0 : V_toreal(a) / d); }
    case O_MOD: { real d = V_toreal(b); return V_real(d == 0 ? 0 : fmodf(V_toreal(a), d)); }
    case O_IDIV: { real d = V_toreal(b); return V_real(d == 0 ? 0 : truncf(V_toreal(a) / d)); }
    case O_EQ: case O_NE: {
        int eq;
        if (a.t == T_REAL && b.t == T_REAL) eq = a.u.r == b.u.r; else eq = V_equal(a, b);
        return V_bool(op == O_EQ ? eq : !eq);
    }
    case O_LT: case O_LE: case O_GT: case O_GE: {
        real x, y;
        if (a.t == T_STR && b.t == T_STR) { int cmp = strcmp(a.u.s->d, b.u.s->d); x = (real)cmp; y = 0; }
        else { x = V_toreal(a); y = V_toreal(b); }
        return V_bool(op == O_LT ? x < y : op == O_LE ? x <= y : op == O_GT ? x > y : x >= y);
    }
    case O_BAND: return V_real((real)((int)V_toreal(a) & (int)V_toreal(b)));
    case O_BOR: return V_real((real)((int)V_toreal(a) | (int)V_toreal(b)));
    case O_BXOR: return V_real((real)((int)V_toreal(a) ^ (int)V_toreal(b)));
    case O_SHL: return V_real((real)((int)V_toreal(a) << (int)V_toreal(b)));
    case O_SHR: return V_real((real)((int)V_toreal(a) >> (int)V_toreal(b)));
    }
    return V_undef();
}

/* ---------- lvalues ---------- */
static Value *lv_ptr(Node *n, Ctx *c);

static Value *arr_elem_ptr(Value *basep, Value idx, int create) {
    if (basep->t == T_UNDEF && create) *basep = V_arr_(arr_new(0));
    if (basep->t != T_ARR) { gml_warn("indexacao de nao-array"); return NULL; }
    Arr *a = basep->u.a; int i = (int)V_toreal(idx);
    if (i < 0) { gml_warn("indice negativo %d", i); return NULL; }
    if (i >= a->n) { if (!create) return NULL; while (a->n <= i) arr_push(a, V_real(0)); }
    return &a->v[i];
}

static Value *lv_ptr(Node *n, Ctx *c) {
    switch (n->k) {
    case N_LOCAL: return &c->loc[n->sym];
    case N_VAR: {
        if (!c->self) return NULL;
        if (n->sym <= NBV && c->self->inst) return NULL;
        return map_set(&c->self->m, n->sym);
    }
    case N_GVAR: return map_set(&g_global->m, n->sym);
    case N_MEMBER: {
        Value ov = eval(n->a, c); Struct *s = to_struct(ov);
        if (!s) { gml_curline = n->line; gml_warn("atribuicao em membro '%s' de alvo invalido", sym_name(n->sym)); return NULL; }
        if (n->sym <= NBV && s->inst) return NULL;
        return map_set(&s->m, n->sym);
    }
    case N_INDEX: {
        Value idx = eval(n->b, c);
        Value *bp = lv_ptr(n->a, c);
        if (!bp) return NULL;
        return arr_elem_ptr(bp, idx, 1);
    }
    case N_INDEXS: {
        Value key = eval(n->b, c);
        Value *bp = lv_ptr(n->a, c);
        if (!bp) return NULL;
        if (bp->t == T_UNDEF) *bp = V_struct_(struct_new());
        if (bp->t != T_STRUCT) return NULL;
        char b[64]; return map_set(&bp->u.o->m, sym_intern(V_cstr_of(key, b, 64)));
    }
    }
    return NULL;
}

/* escreve (e, se op, combina) no alvo; retorna 1 se ok */
static void assign(Node *t, Ctx *c, Value rhs, int op) {
    /* casos especiais: variaveis embutidas e arrays embutidos */
    if (t->k == N_VAR && t->sym <= NBV && c->self && c->self->inst) {
        if (op) { Value cur = builtin_var_get(c->self->inst, t->sym); rhs = (op == 255) ? (cur.t == T_UNDEF ? rhs : cur) : bin_op(op, cur, rhs); }
        builtin_var_set(c->self->inst, t->sym, rhs); return;
    }
    if (t->k == N_MEMBER) {
        Value ov = eval(t->a, c); Struct *s = to_struct(ov);
        if (s && t->sym <= NBV && s->inst) {
            if (op) { Value cur = builtin_var_get(s->inst, t->sym); rhs = (op == 255) ? (cur.t == T_UNDEF ? rhs : cur) : bin_op(op, cur, rhs); }
            builtin_var_set(s->inst, t->sym, rhs); return;
        }
        if (!s) { gml_curline = t->line; gml_warn("atribuicao em '%s' de alvo invalido", sym_name(t->sym)); return; }
        Value *p = map_set(&s->m, t->sym);
        if (op) { rhs = (op == 255) ? (p->t == T_UNDEF ? rhs : *p) : bin_op(op, *p, rhs); }
        *p = rhs; return;
    }
    if (t->k == N_INDEX && t->op == 1) {
        Value lv = eval(t->a, c); int i = (int)V_toreal(eval(t->b, c));
        if (op) { Value cur = dslist_get(lv, i); rhs = bin_op(op, cur, rhs); }
        dslist_set(lv, i, rhs); return;
    }
    if (t->k == N_INDEX) {
        Node *bn = t->a;
        if (bn->k == N_VAR || bn->k == N_MEMBER) {
            Value idx = eval(t->b, c);
            if (eng_special_index_set(bn, c, idx, rhs)) {
                if (op) { Value cur; eng_special_index_get(bn, c, idx, &cur); rhs = bin_op(op, cur, rhs); eng_special_index_set(bn, c, idx, rhs); }
                return;
            }
        }
    }
    if (t->k == N_GVAR) {
        int f; global_builtin_set(t->sym, rhs, &f); /* nao usado */
    }
    Value *p = lv_ptr(t, c);
    if (!p) { gml_curline = t->line; gml_warn("atribuicao invalida (alvo %d)", t->k); return; }
    if (op) { rhs = (op == 255) ? (p->t == T_UNDEF ? rhs : *p) : bin_op(op, *p, rhs); }
    *p = rhs;
}

/* ---------- chamadas ---------- */
#define MAXARGS 24

static Value call_def(FuncDef *d, Struct *self, Struct *other, int argc, Value *argv, Ctx *parent) {
    return gml_call(d, self, other, argc, argv, parent);
}

static Value eval_call(Node *n, Ctx *c) {
    Value argv[MAXARGS]; int argc = n->n > MAXARGS ? MAXARGS : n->n;
    Node *cal = n->a;
    /* avaliar argumentos primeiro (exceto se callee for MEMBER cujo alvo avaliamos antes) */
    Struct *target = NULL; Value fv = V_undef();
    if (cal->k == N_MEMBER) {
        Value ov = eval(cal->a, c); target = to_struct(ov);
        if (target) { Value *p = map_get(&target->m, cal->sym); if (p) fv = *p; }
        else { gml_curline = n->line; gml_warn("chamada de metodo '%s' em alvo invalido", sym_name(cal->sym)); }
    }
    for (int i = 0; i < argc; i++) argv[i] = eval(n->list[i], c);
    gml_curline = n->line;
    if (cal->k == N_VAR) {
        int sym = cal->sym;
        if (c->self) { Value *p = map_get(&c->self->m, sym); if (p && p->t == T_FUNC) return gml_call_value(*p, NULL, c->other, argc, argv); }
        FuncDef *d = script_lookup(sym);
        if (d) return call_def(d, c->self, c->other, argc, argv, c);
        BuiltinFn bf = builtin_lookup(sym);
        if (bf) return bf(c, argc, argv);
        gml_warn("funcao '%s' desconhecida", sym_name(sym));
        return V_undef();
    }
    if (cal->k == N_MEMBER) {
        if (fv.t == T_FUNC) return gml_call_value(fv, target, c->self, argc, argv);
        if (target) {
            /* talvez seja funcao embutida chamada como metodo? */
            gml_warn("metodo '%s' nao encontrado", sym_name(cal->sym));
        }
        return V_undef();
    }
    fv = eval(cal, c);
    if (fv.t == T_FUNC) return gml_call_value(fv, NULL, c->other, argc, argv);
    gml_warn("chamada de valor nao-funcao");
    return V_undef();
}

Value gml_call_value(Value f, Struct *self_override, Struct *other, int argc, Value *argv) {
    if (f.t != T_FUNC) return V_undef();
    Struct *self = f.u.f->self ? f.u.f->self : self_override;
    return gml_call(f.u.f->def, self, other, argc, argv, NULL);
}

Value gml_call(FuncDef *d, Struct *self, Struct *other, int argc, Value *argv, Ctx *parent) {
    if (depth_guard > 120) { gml_warn("recursao demais em %s", d->name); return V_undef(); }
    depth_guard++;
    Ctx c; memset(&c, 0, sizeof c);
    int nl = d->nlocals ? d->nlocals : 1;
    Value loc[nl]; for (int i = 0; i < nl; i++) loc[i] = V_undef();
    for (int i = 0; i < d->nparams && i < argc; i++) loc[i] = argv[i];
    c.self = self; c.other = other; c.loc = loc; c.nloc = nl; c.args = argv; c.argc = argc; c.ret = V_undef(); c.fn = d;
    if (parent) { c.ev_obj = parent->ev_obj; c.ev_type = parent->ev_type; c.ev_num = parent->ev_num; c.ev_coll = parent->ev_coll; }
    for (int i = argc; i < d->nparams; i++) if (d->param_defaults && d->param_defaults[i]) loc[i] = eval(d->param_defaults[i], &c);
    const char *ssrc = gml_cursrc; int sl = gml_curline;
    gml_cursrc = d->src;
    exec(d->body, &c);
    gml_cursrc = ssrc; gml_curline = sl;
    depth_guard--;
    return c.ret;
}

void gml_run_event_code(FuncDef *d, Struct *self, Struct *other, int ev_obj, int ev_type, int ev_num, int ev_coll) {
    Ctx c; memset(&c, 0, sizeof c);
    int nl = d->nlocals ? d->nlocals : 1;
    Value loc[nl]; for (int i = 0; i < nl; i++) loc[i] = V_undef();
    c.self = self; c.other = other; c.loc = loc; c.nloc = nl; c.fn = d; c.ret = V_undef();
    c.ev_obj = ev_obj; c.ev_type = ev_type; c.ev_num = ev_num; c.ev_coll = ev_coll;
    const char *ssrc = gml_cursrc; int sl = gml_curline;
    gml_cursrc = d->src;
    int sd = depth_guard; depth_guard = 0;
    exec(d->body, &c);
    depth_guard = sd;
    gml_cursrc = ssrc; gml_curline = sl;
}

/* ---------- expressoes ---------- */
static Value eval(Node *n, Ctx *c) {
    switch (n->k) {
    case N_NUM: case N_STR: case N_UNDEF: return n->cv;
    case N_LOCAL: return c->loc[n->sym];
    case N_VAR: {
        if (n->sym == NBV + 1) {} /* reservado */
        return read_var(c, n);
    }
    case N_GVAR: { Value *p = map_get(&g_global->m, n->sym); if (p) return *p; int f; Value g = global_builtin_get(n->sym, &f); if (f) return g; gml_curline = n->line; gml_warn("global.%s nao definida", sym_name(n->sym)); return V_undef(); }
    case N_SELF: return eng_self_value(c->self);
    case N_OTHER: return eng_self_value(c->other);
    case N_MEMBER: { Value ov = eval(n->a, c); return member_get(to_struct(ov), n->sym); }
    case N_INDEX: {
        Node *bn = n->a;
        if (n->op == 1) { Value lv = eval(bn, c); return dslist_get(lv, (int)V_toreal(eval(n->b, c))); }
        if (bn->k == N_VAR || bn->k == N_MEMBER) {
            Value idx = eval(n->b, c), out;
            if (eng_special_index_get(bn, c, idx, &out)) return out;
            Value bv = eval(bn, c);
            if (bv.t == T_ARR) { int i = (int)V_toreal(idx); if (i >= 0 && i < bv.u.a->n) return bv.u.a->v[i]; gml_curline = n->line; gml_warn("indice %d fora do array (%d)", i, bv.u.a->n); return V_undef(); }
            if (bv.t == T_STR) { int i = (int)V_toreal(idx) - 1; if (i >= 0 && i < bv.u.s->len) return V_str_(str_new(bv.u.s->d + i, 1)); }
            return V_undef();
        }
        Value bv = eval(bn, c), idx = eval(n->b, c);
        if (bv.t == T_ARR) { int i = (int)V_toreal(idx); if (i >= 0 && i < bv.u.a->n) return bv.u.a->v[i]; gml_curline = n->line; gml_warn("indice %d fora do array (%d)", i, bv.u.a->n); return V_undef(); }
        if (bv.t == T_STR) { int i = (int)V_toreal(idx) - 1; if (i >= 0 && i < bv.u.s->len) return V_str_(str_new(bv.u.s->d + i, 1)); }
        return V_undef();
    }
    case N_INDEXS: {
        Value bv = eval(n->a, c), key = eval(n->b, c);
        if (bv.t != T_STRUCT) return V_undef();
        char b[64]; int sym = sym_find(V_cstr_of(key, b, 64)); if (!sym) return V_undef();
        Value *p = map_get(&bv.u.o->m, sym); return p ? *p : V_undef();
    }
    case N_CALL: return eval_call(n, c);
    case N_FUNC: return V_func_(func_new(n->fn, c->self));
    case N_BIN: { Value a = eval(n->a, c), b = eval(n->b, c); return bin_op(n->op, a, b); }
    case N_AND: { Value a = eval(n->a, c); if (!V_truth(a)) return V_bool(0); return V_bool(V_truth(eval(n->b, c))); }
    case N_OR: { Value a = eval(n->a, c); if (V_truth(a)) return V_bool(1); return V_bool(V_truth(eval(n->b, c))); }
    case N_XOR: { int a = V_truth(eval(n->a, c)), b = V_truth(eval(n->b, c)); return V_bool(a != b); }
    case N_UN: {
        Value a = eval(n->a, c);
        switch (n->op) { case O_NEG: return V_real(-V_toreal(a)); case O_NOT: return V_bool(!V_truth(a)); case O_BNOT: return V_real((real)(~(int)V_toreal(a))); }
        return a;
    }
    case N_TERN: return V_truth(eval(n->a, c)) ? eval(n->b, c) : eval(n->c, c);
    case N_COAL: { Value a = eval(n->a, c); return a.t == T_UNDEF ? eval(n->b, c) : a; }
    case N_ARRAY: { Arr *a = arr_new(0); for (int i = 0; i < n->n; i++) arr_push(a, copy_if_array(n->list[i], eval(n->list[i], c))); return V_arr_(a); }
    case N_STRUCT: {
        Struct *o = struct_new(); Value ov = V_struct_(o);
        for (int i = 0; i < n->n; i++) { Value v = eval(n->list[i], c); *map_set(&o->m, n->syms[i]) = v; }
        return ov;
    }
    case N_INCDEC: {
        Value cur = eval(n->a, c);
        real d = (n->op == 1) ? 1.0f : -1.0f, nv = V_toreal(cur) + d;
        assign(n->a, c, V_real(nv), 0);
        return n->num != 0 ? V_real(V_toreal(cur)) : V_real(nv);
    }
    }
    gml_warn("no desconhecido %d", n->k);
    return V_undef();
}

/* ---------- comandos ---------- */
static int exec_list(Node **l, int n, Ctx *c) {
    for (int i = 0; i < n; i++) { int s = exec(l[i], c); if (s) return s; }
    return ST_NORMAL;
}

static int exec(Node *n, Ctx *c) {
    switch (n->k) {
    case S_NOP: return ST_NORMAL;
    case S_BLOCK: return exec_list(n->list, n->n, c);
    case S_VAR:
        gml_curline = n->line;
        for (int i = 0; i < n->n; i++) {
            Value v = n->list[i] ? copy_if_array(n->list[i], eval(n->list[i], c)) : V_undef();
            if (n->syms[i] >= 0) { if (n->list[i] || c->loc[n->syms[i]].t == T_UNDEF) c->loc[n->syms[i]] = v; }
        }
        return ST_NORMAL;
    case S_ASSIGN: {
        gml_curline = n->line;
        Value v = copy_if_array(n->b, eval(n->b, c));
        assign(n->a, c, v, n->op);
        return ST_NORMAL;
    }
    case S_EXPR: gml_curline = n->line; eval(n->a, c); return ST_NORMAL;
    case S_IF:
        gml_curline = n->line;
        if (V_truth(eval(n->a, c))) return exec(n->b, c);
        if (n->c) return exec(n->c, c);
        return ST_NORMAL;
    case S_FOR: {
        gml_curline = n->line;
        if (n->a) { int s = exec(n->a, c); if (s) return s; }
        int guard = 0;
        for (;;) {
            if (n->b && !V_truth(eval(n->b, c))) break;
            int s = exec(n->d, c);
            if (s == ST_BREAK) break;
            if (s == ST_RETURN || s == ST_EXIT) return s;
            if (n->c) exec(n->c, c);
            if (++guard > 1000000) { gml_warn("loop for infinito?"); break; }
        }
        return ST_NORMAL;
    }
    case S_WHILE: {
        int guard = 0;
        while (V_truth(eval(n->a, c))) {
            int s = exec(n->b, c);
            if (s == ST_BREAK) break;
            if (s == ST_RETURN || s == ST_EXIT) return s;
            if (++guard > 1000000) { gml_curline = n->line; gml_warn("loop while infinito?"); break; }
        }
        return ST_NORMAL;
    }
    case S_DO: {
        int guard = 0;
        do {
            int s = exec(n->b, c);
            if (s == ST_BREAK) break;
            if (s == ST_RETURN || s == ST_EXIT) return s;
            if (++guard > 1000000) { gml_warn("loop do infinito?"); break; }
        } while (!V_truth(eval(n->a, c)));
        return ST_NORMAL;
    }
    case S_REPEAT: {
        int cnt = (int)V_toreal(eval(n->a, c));
        for (int i = 0; i < cnt; i++) {
            int s = exec(n->b, c);
            if (s == ST_BREAK) break;
            if (s == ST_RETURN || s == ST_EXIT) return s;
        }
        return ST_NORMAL;
    }
    case S_SWITCH: {
        gml_curline = n->line;
        Value v = eval(n->a, c); int start = -1;
        for (int i = 0; i < n->n; i++) if (n->list[i * 2] && V_equal(v, eval(n->list[i * 2], c))) { start = i; break; }
        if (start < 0) for (int i = 0; i < n->n; i++) if (!n->list[i * 2]) { start = i; break; }
        if (start < 0) return ST_NORMAL;
        for (int i = start; i < n->n; i++) {
            int s = exec_list(n->list[i * 2 + 1]->list, n->list[i * 2 + 1]->n, c);
            if (s == ST_BREAK) return ST_NORMAL;
            if (s) return s;
        }
        return ST_NORMAL;
    }
    case S_WITH: {
        gml_curline = n->line;
        Value tv = eval(n->a, c);
        Struct *targets[512]; int nt = eng_collect_with(tv, c, targets, 512);
        Struct *sself = c->self, *sother = c->other;
        int result = ST_NORMAL;
        for (int i = 0; i < nt; i++) {
            c->other = sself; c->self = targets[i];
            if (targets[i]->inst && targets[i]->inst->dead) continue;
            int s = exec(n->b, c);
            if (s == ST_BREAK) break;
            if (s == ST_RETURN || s == ST_EXIT) { result = s; break; }
        }
        c->self = sself; c->other = sother;
        return result;
    }
    case S_RETURN: gml_curline = n->line; c->ret = n->a ? eval(n->a, c) : V_undef(); return ST_RETURN;
    case S_EXIT: return ST_EXIT;
    case S_BREAK: return ST_BREAK;
    case S_CONT: return ST_CONT;
    case S_TRY: { int s = exec(n->a, c); if (n->c) { int s2 = exec(n->c, c); if (s2) return s2; } return s; }
    }
    gml_warn("comando desconhecido %d", n->k);
    return ST_NORMAL;
}

Value eng_member_base(Node *n, Ctx *c) { return eval(n->a, c); }
