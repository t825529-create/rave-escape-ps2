/* gml_parse.c - lexer + parser GML -> AST */
#include "gml.h"
#include <ctype.h>

enum { TK_EOF = 256, TK_NUM, TK_STR, TK_ID, TK_EQ, TK_NE, TK_LE, TK_GE, TK_ANDAND, TK_OROR, TK_XORXOR, TK_INC, TK_DEC,
       TK_PLUSEQ, TK_MINUSEQ, TK_MULEQ, TK_DIVEQ, TK_MODEQ, TK_ANDEQ, TK_OREQ, TK_XOREQ, TK_SHL, TK_SHR,
       TK_COAL, TK_COALEQ, TK_BRK_S, TK_BRK_Q, TK_BRK_P, TK_BRK_H, TK_BRK_A };

typedef struct Tok { int t; int line; real num; char *s; int slen; } Tok;

typedef struct EnumEnt { char name[64]; real val; } EnumEnt;
static EnumEnt *enums; static int nenums, capenums;
void gml_enum_add(const char *name, real v) {
    if (nenums >= capenums) { capenums = capenums ? capenums * 2 : 64; enums = (EnumEnt *)realloc(enums, capenums * sizeof(EnumEnt)); }
    snprintf(enums[nenums].name, 64, "%s", name); enums[nenums].val = v; nenums++;
}
static int enum_find(const char *name, real *v) {
    for (int i = 0; i < nenums; i++) if (strcmp(enums[i].name, name) == 0) { *v = enums[i].val; return 1; }
    return 0;
}
static int enum_name_known(const char *e) {
    size_t n = strlen(e);
    for (int i = 0; i < nenums; i++) if (strncmp(enums[i].name, e, n) == 0 && enums[i].name[n] == '.') return 1;
    return 0;
}

/* ----- lexer ----- */
static Tok *lex(const char *src, int *ntok) {
    int cap = 256, n = 0; Tok *t = (Tok *)malloc(cap * sizeof(Tok));
    const char *p = src; int line = 1;
#define PUSH(tt) do { if (n >= cap) { cap *= 2; t = (Tok *)realloc(t, cap * sizeof(Tok)); } t[n].t = (tt); t[n].line = line; t[n].s = NULL; t[n].slen = 0; t[n].num = 0; n++; } while (0)
    while (*p) {
        char c = *p;
        if (c == '\n') { line++; p++; continue; }
        if (c == ' ' || c == '\t' || c == '\r') { p++; continue; }
        if (c == '/' && p[1] == '/') { while (*p && *p != '\n') p++; continue; }
        if (c == '/' && p[1] == '*') { p += 2; while (*p && !(p[0] == '*' && p[1] == '/')) { if (*p == '\n') line++; p++; } if (*p) p += 2; continue; }
        if (c == '#') { /* #region etc */ while (*p && *p != '\n') p++; continue; }
        if (isdigit((unsigned char)c) || (c == '.' && isdigit((unsigned char)p[1]))) {
            real v;
            if (c == '0' && (p[1] == 'x' || p[1] == 'X')) { v = (real)strtoul(p + 2, (char **)&p, 16); }
            else { char *e; v = (real)strtod(p, &e); p = e; }
            PUSH(TK_NUM); t[n - 1].num = v; continue;
        }
        if (c == '$' && isxdigit((unsigned char)p[1])) { char *e; real v = (real)strtoul(p + 1, &e, 16); p = e; PUSH(TK_NUM); t[n - 1].num = v; continue; }
        if (isalpha((unsigned char)c) || c == '_' || (unsigned char)c >= 0x80) {
            const char *s = p; while (isalnum((unsigned char)*p) || *p == '_' || (unsigned char)*p >= 0x80) p++;
            PUSH(TK_ID); t[n - 1].slen = (int)(p - s); t[n - 1].s = (char *)malloc(p - s + 1); memcpy(t[n - 1].s, s, p - s); t[n - 1].s[p - s] = 0; continue;
        }
        if (c == '"' || c == '\'') {
            char q = c; p++; char *buf = (char *)malloc(64); int bl = 0, bc = 64;
            while (*p && *p != q) {
                char ch = *p++;
                if (ch == '\\' && *p) { char e = *p++; ch = e == 'n' ? '\n' : e == 't' ? '\t' : e == 'r' ? '\r' : e; }
                if (ch == '\n') line++;
                if (bl + 2 > bc) { bc *= 2; buf = (char *)realloc(buf, bc); }
                buf[bl++] = ch;
            }
            if (*p) p++;
            buf[bl] = 0; PUSH(TK_STR); t[n - 1].s = buf; t[n - 1].slen = bl; continue;
        }
        /* operadores */
        int tt = c; int adv = 1;
        #define OP2(a, b, k) if (c == a && p[1] == b) { tt = k; adv = 2; goto got; }
        if (c == '?' && p[1] == '?' && p[2] == '=') { tt = TK_COALEQ; adv = 3; goto got; }
        OP2('?', '?', TK_COAL) OP2('=', '=', TK_EQ) OP2('!', '=', TK_NE) OP2('<', '=', TK_LE) OP2('>', '=', TK_GE)
        OP2('&', '&', TK_ANDAND) OP2('|', '|', TK_OROR) OP2('^', '^', TK_XORXOR) OP2('+', '+', TK_INC) OP2('-', '-', TK_DEC)
        OP2('+', '=', TK_PLUSEQ) OP2('-', '=', TK_MINUSEQ) OP2('*', '=', TK_MULEQ) OP2('/', '=', TK_DIVEQ) OP2('%', '=', TK_MODEQ)
        OP2('&', '=', TK_ANDEQ) OP2('|', '=', TK_OREQ) OP2('^', '=', TK_XOREQ) OP2('<', '<', TK_SHL) OP2('>', '>', TK_SHR)
        OP2('<', '>', TK_NE)
        OP2('[', '$', TK_BRK_S) OP2('[', '?', TK_BRK_Q) OP2('[', '|', TK_BRK_P) OP2('[', '#', TK_BRK_H) OP2('[', '@', TK_BRK_A)
    got:
        PUSH(tt); p += adv;
    }
    PUSH(TK_EOF);
    *ntok = n; return t;
}

/* ----- parser ----- */
typedef struct Parser {
    Tok *t; int pos; int n;
    FuncDef *fn;
    int *locals; int nloc, caploc;
    const char *srcname;
    int err;
    int noeq;
} Parser;

static Node *nn(int k) { Node *n = (Node *)calloc(1, sizeof(Node)); n->k = (uint8_t)k; return n; }
static Tok *cur(Parser *P) { return &P->t[P->pos]; }
static int tk(Parser *P) { return P->t[P->pos].t; }
static void adv(Parser *P) { if (P->t[P->pos].t != TK_EOF) P->pos++; }
static void perr(Parser *P, const char *msg) {
    if (!P->err) fprintf(stderr, "[parse %s:%d] %s (token %d '%s')\n", P->srcname, cur(P)->line, msg, tk(P), cur(P)->s ? cur(P)->s : "");
    P->err = 1;
}
static int is_id(Parser *P, const char *w) { return tk(P) == TK_ID && strcmp(cur(P)->s, w) == 0; }
static int accept(Parser *P, int t) { if (tk(P) == t) { adv(P); return 1; } return 0; }
static void expect(Parser *P, int t) { if (!accept(P, t)) perr(P, "token inesperado"); }
static int accept_id(Parser *P, const char *w) { if (is_id(P, w)) { adv(P); return 1; } return 0; }

static int local_find(Parser *P, int sym) { for (int i = 0; i < P->nloc; i++) if (P->locals[i] == sym) return i; return -1; }
static int local_add(Parser *P, int sym) {
    int f = local_find(P, sym); if (f >= 0) return f;
    if (P->nloc >= P->caploc) { P->caploc = P->caploc ? P->caploc * 2 : 16; P->locals = (int *)realloc(P->locals, P->caploc * sizeof(int)); }
    P->locals[P->nloc] = sym; return P->nloc++;
}

static Node *parse_expr(Parser *P);
static Node *parse_stmt(Parser *P);
static Node *parse_block_or_stmt(Parser *P) { return parse_stmt(P); }
static FuncDef *parse_function_rest(Parser *P, const char *name);

static int const_prefix_ok(const char *s) {
    static const char *pre[] = { "c_", "bm_", "fa_", "vk_", "mb_", "ef_", "spr_", "obj_", "rm_", "fnt_", "shd_", "scr_", "buffer_", "gp_", "cr_", "ev_", NULL };
    for (int i = 0; pre[i]; i++) if (strncmp(s, pre[i], strlen(pre[i])) == 0) return 1;
    return 0;
}

static Node *parse_primary(Parser *P) {
    Tok *t = cur(P); Node *n;
    int line = t->line;
    switch (t->t) {
    case TK_NUM: n = nn(N_NUM); n->num = t->num; n->cv = V_real(t->num); adv(P); n->line = (int16_t)line; return n;
    case TK_STR: n = nn(N_STR); n->cv = V_str_(str_perm(t->s, t->slen)); adv(P); return n;
    case '(': { adv(P); int sv = P->noeq; P->noeq = 0; n = parse_expr(P); P->noeq = sv; expect(P, ')'); return n; }
    case '[': {
        adv(P); n = nn(N_ARRAY); P->noeq = 0; int cap = 4; n->list = (Node **)malloc(cap * sizeof(Node *));
        while (tk(P) != ']' && tk(P) != TK_EOF) { if (n->n >= cap) { cap *= 2; n->list = (Node **)realloc(n->list, cap * sizeof(Node *)); } n->list[n->n++] = parse_expr(P); if (!accept(P, ',')) break; }
        expect(P, ']'); return n;
    }
    case '{': {
        adv(P); n = nn(N_STRUCT); P->noeq = 0; int cap = 4; n->list = (Node **)malloc(cap * sizeof(Node *)); n->syms = (int *)malloc(cap * sizeof(int));
        while (tk(P) != '}' && tk(P) != TK_EOF) {
            if (n->n >= cap) { cap *= 2; n->list = (Node **)realloc(n->list, cap * sizeof(Node *)); n->syms = (int *)realloc(n->syms, cap * sizeof(int)); }
            if (tk(P) != TK_ID && tk(P) != TK_STR) { perr(P, "chave de struct"); break; }
            n->syms[n->n] = sym_intern(cur(P)->s); adv(P);
            expect(P, ':'); n->list[n->n++] = parse_expr(P);
            if (!accept(P, ',')) break;
        }
        expect(P, '}'); return n;
    }
    case TK_ID: {
        const char *s = t->s;
        if (strcmp(s, "function") == 0) {
            adv(P); n = nn(N_FUNC);
            if (tk(P) == TK_ID) adv(P); /* nome opcional */
            n->fn = parse_function_rest(P, "anon"); return n;
        }
        if (strcmp(s, "true") == 0) { adv(P); n = nn(N_NUM); n->num = 1; n->cv = V_real(1); return n; }
        if (strcmp(s, "false") == 0) { adv(P); n = nn(N_NUM); n->num = 0; n->cv = V_real(0); return n; }
        if (strcmp(s, "undefined") == 0) { adv(P); n = nn(N_UNDEF); n->cv = V_undef(); return n; }
        if (strcmp(s, "noone") == 0) { adv(P); n = nn(N_NUM); n->num = -4; n->cv = V_real(-4); return n; }
        if (strcmp(s, "all") == 0) { adv(P); n = nn(N_NUM); n->num = -3; n->cv = V_real(-3); return n; }
        if (strcmp(s, "pi") == 0) { adv(P); n = nn(N_NUM); n->num = 3.14159265f; n->cv = V_real(3.14159265f); return n; }
        if (strcmp(s, "self") == 0) { adv(P); return nn(N_SELF); }
        if (strcmp(s, "other") == 0) { adv(P); return nn(N_OTHER); }
        if (strcmp(s, "global") == 0) {
            adv(P);
            if (tk(P) == '.') { adv(P); n = nn(N_GVAR); n->sym = sym_intern(cur(P)->s); adv(P); return n; }
            perr(P, "global sem ."); return nn(N_UNDEF);
        }
        /* enum? */
        if (enum_name_known(s) && P->t[P->pos + 1].t == '.') {
            char full[128]; snprintf(full, sizeof full, "%s.%s", s, P->t[P->pos + 2].s ? P->t[P->pos + 2].s : "");
            real v; if (enum_find(full, &v)) { P->pos += 3; n = nn(N_NUM); n->num = v; n->cv = V_real(v); return n; }
        }
        int sym = sym_intern(s); adv(P);
        int li = local_find(P, sym);
        if (li >= 0) { n = nn(N_LOCAL); n->sym = li; n->line = (int16_t)line; return n; }
        n = nn(N_VAR); n->sym = sym; n->line = (int16_t)line;
        { Value cv; if (const_prefix_ok(s) && const_lookup(sym, &cv)) { n->k = N_NUM; n->cv = cv; n->num = cv.u.r; } }
        return n;
    }
    }
    perr(P, "expressao inesperada"); adv(P);
    return nn(N_UNDEF);
}

static Node *mk_incdec(Node *target, int op, int post) { Node *n = nn(N_INCDEC); n->a = target; n->op = (uint8_t)op; n->num = (real)post; return n; }

static Node *parse_postfix(Parser *P) {
    Node *e = parse_primary(P);
    for (;;) {
        int t = tk(P);
        if (t == '.') {
            adv(P); if (tk(P) != TK_ID) { perr(P, "membro"); break; }
            Node *n = nn(N_MEMBER); n->a = e; n->sym = sym_intern(cur(P)->s); n->line = (int16_t)cur(P)->line; adv(P); e = n;
        } else if (t == '[' || t == TK_BRK_S || t == TK_BRK_Q || t == TK_BRK_P || t == TK_BRK_H || t == TK_BRK_A) {
            adv(P); Node *n = nn(t == TK_BRK_S ? N_INDEXS : N_INDEX); n->op = (uint8_t)(t == TK_BRK_P ? 1 : t == TK_BRK_Q ? 2 : t == TK_BRK_H ? 3 : 0); n->a = e; int sv = P->noeq; P->noeq = 0; n->b = parse_expr(P);
            if (accept(P, ',')) { n->c = parse_expr(P); }
            P->noeq = sv; expect(P, ']'); e = n;
        } else if (t == '(') {
            adv(P); Node *n = nn(N_CALL); n->a = e; n->line = (int16_t)cur(P)->line; int sv = P->noeq; P->noeq = 0;
            int cap = 4; n->list = (Node **)malloc(cap * sizeof(Node *));
            while (tk(P) != ')' && tk(P) != TK_EOF) { if (n->n >= cap) { cap *= 2; n->list = (Node **)realloc(n->list, cap * sizeof(Node *)); } n->list[n->n++] = parse_expr(P); if (!accept(P, ',')) break; }
            P->noeq = sv; expect(P, ')'); e = n;
        } else if (t == TK_INC || t == TK_DEC) {
            adv(P); e = mk_incdec(e, t == TK_INC ? 1 : -1, 1);
        } else break;
    }
    return e;
}

static Node *parse_unary(Parser *P) {
    int t = tk(P);
    if (t == '!' || is_id(P, "not")) { adv(P); Node *n = nn(N_UN); n->op = O_NOT; n->a = parse_unary(P); return n; }
    if (t == '-') { adv(P); Node *a = parse_unary(P); if (a->k == N_NUM) { a->num = -a->num; a->cv = V_real(a->num); return a; } Node *n = nn(N_UN); n->op = O_NEG; n->a = a; return n; }
    if (t == '+') { adv(P); return parse_unary(P); }
    if (t == '~') { adv(P); Node *n = nn(N_UN); n->op = O_BNOT; n->a = parse_unary(P); return n; }
    if (t == TK_INC || t == TK_DEC) { adv(P); Node *a = parse_unary(P); return mk_incdec(a, t == TK_INC ? 1 : -1, 0); }
    return parse_postfix(P);
}

static int binop_of(Parser *P, int *prec) {
    int t = tk(P);
    switch (t) {
    case '*': *prec = 10; return O_MUL; case '/': *prec = 10; return O_DIV; case '%': *prec = 10; return O_MOD;
    case '+': *prec = 9; return O_ADD; case '-': *prec = 9; return O_SUB;
    case TK_SHL: *prec = 8; return O_SHL; case TK_SHR: *prec = 8; return O_SHR;
    case '&': *prec = 7; return O_BAND; case '^': *prec = 6; return O_BXOR; case '|': *prec = 5; return O_BOR;
    case '<': *prec = 4; return O_LT; case TK_LE: *prec = 4; return O_LE; case '>': *prec = 4; return O_GT; case TK_GE: *prec = 4; return O_GE;
    case '=': if (P->noeq) return 0; *prec = 4; return O_EQ;
    case TK_EQ: *prec = 4; return O_EQ; case TK_NE: *prec = 4; return O_NE;
    case TK_ANDAND: *prec = 3; return -1; case TK_XORXOR: *prec = 3; return -3;
    case TK_OROR: *prec = 2; return -2;
    case TK_COAL: *prec = 1; return -4;
    case TK_ID:
        if (strcmp(cur(P)->s, "mod") == 0) { *prec = 10; return O_MOD; }
        if (strcmp(cur(P)->s, "div") == 0) { *prec = 10; return O_IDIV; }
        if (strcmp(cur(P)->s, "and") == 0) { *prec = 3; return -1; }
        if (strcmp(cur(P)->s, "or") == 0) { *prec = 2; return -2; }
        if (strcmp(cur(P)->s, "xor") == 0) { *prec = 3; return -3; }
    }
    return 0;
}
static Node *parse_bin(Parser *P, int minprec) {
    Node *l = parse_unary(P);
    for (;;) {
        int prec, op = binop_of(P, &prec);
        if (!op || prec < minprec) break;
        adv(P);
        Node *r = parse_bin(P, prec + 1);
        Node *n;
        if (op == -1) n = nn(N_AND); else if (op == -2) n = nn(N_OR); else if (op == -3) n = nn(N_XOR); else if (op == -4) n = nn(N_COAL);
        else { n = nn(N_BIN); n->op = (uint8_t)op; }
        n->a = l; n->b = r; l = n;
    }
    return l;
}
static Node *parse_expr(Parser *P) {
    Node *c = parse_bin(P, 1);
    if (tk(P) == '?') {
        adv(P); Node *n = nn(N_TERN); n->a = c; n->b = parse_expr(P); expect(P, ':'); n->c = parse_expr(P); return n;
    }
    return c;
}

static FuncDef *parse_function_rest(Parser *P, const char *name) {
    /* novo escopo de locais */
    int *sl = P->locals, sn = P->nloc, sc = P->caploc; FuncDef *sf = P->fn;
    P->locals = NULL; P->nloc = 0; P->caploc = 0;
    FuncDef *d = (FuncDef *)calloc(1, sizeof(FuncDef)); d->name = name; d->src = P->srcname; P->fn = d;
    expect(P, '(');
    int cap = 4; d->param_defaults = (Node **)calloc(cap, sizeof(Node *));
    while (tk(P) != ')' && tk(P) != TK_EOF) {
        if (tk(P) != TK_ID) { perr(P, "parametro"); break; }
        int s = sym_intern(cur(P)->s); adv(P);
        int slot = local_add(P, s);
        if (d->nparams >= cap) { cap *= 2; d->param_defaults = (Node **)realloc(d->param_defaults, cap * sizeof(Node *)); }
        d->param_defaults[slot] = NULL;
        if (accept(P, '=')) d->param_defaults[slot] = parse_expr(P);
        d->nparams++;
        if (!accept(P, ',')) break;
    }
    expect(P, ')');
    accept_id(P, "constructor");
    d->body = parse_stmt(P);
    d->nlocals = P->nloc;
    free(P->locals); P->locals = sl; P->nloc = sn; P->caploc = sc; P->fn = sf;
    return d;
}

static Node *parse_block(Parser *P) {
    expect(P, '{');
    Node *n = nn(S_BLOCK); int cap = 8; n->list = (Node **)malloc(cap * sizeof(Node *));
    while (tk(P) != '}' && tk(P) != TK_EOF) {
        if (n->n >= cap) { cap *= 2; n->list = (Node **)realloc(n->list, cap * sizeof(Node *)); }
        Node *s = parse_stmt(P); if (P->err) break;
        n->list[n->n++] = s;
    }
    expect(P, '}'); return n;
}

static int assign_op(int t) {
    switch (t) {
    case '=': return -1; case TK_PLUSEQ: return O_ADD; case TK_MINUSEQ: return O_SUB; case TK_MULEQ: return O_MUL;
    case TK_DIVEQ: return O_DIV; case TK_MODEQ: return O_MOD; case TK_ANDEQ: return O_BAND; case TK_OREQ: return O_BOR;
    case TK_XOREQ: return O_BXOR; case TK_COALEQ: return -2;
    }
    return 0;
}

static Node *parse_simple(Parser *P) { /* atribuicao ou expressao (sem ;) */
    P->noeq = 1; Node *e = parse_expr(P); P->noeq = 0;
    int op = assign_op(tk(P));
    if (op) {
        adv(P); Node *rhs = parse_expr(P);
        Node *n = nn(S_ASSIGN); n->a = e; n->b = rhs; n->op = (uint8_t)(op == -1 ? 0 : op == -2 ? 255 : op); return n;
    }
    Node *n = nn(S_EXPR); n->a = e; return n;
}

static Node *parse_stmt(Parser *P) {
    int line = cur(P)->line; Node *n = NULL;
    int t = tk(P);
    if (t == ';') { adv(P); return nn(S_NOP); }
    if (t == '{') return parse_block(P);
    if (t == TK_ID) {
        const char *s = cur(P)->s;
        if (strcmp(s, "var") == 0 || strcmp(s, "globalvar") == 0) {
            int isglobal = s[0] == 'g'; adv(P);
            n = nn(S_VAR); int cap = 4; n->list = (Node **)malloc(cap * sizeof(Node *)); n->syms = (int *)malloc(cap * sizeof(int));
            do {
                if (tk(P) != TK_ID) { perr(P, "var"); break; }
                int sym = sym_intern(cur(P)->s); adv(P);
                int slot = isglobal ? -1 : local_add(P, sym);
                Node *init = NULL;
                if (accept(P, '=')) init = parse_expr(P);
                if (n->n >= cap) { cap *= 2; n->list = (Node **)realloc(n->list, cap * sizeof(Node *)); n->syms = (int *)realloc(n->syms, cap * sizeof(int)); }
                n->syms[n->n] = slot; n->list[n->n++] = init;
            } while (accept(P, ','));
            accept(P, ';'); n->line = (int16_t)line; return n;
        }
        if (strcmp(s, "if") == 0) {
            adv(P); n = nn(S_IF); n->a = parse_expr(P); accept_id(P, "then"); n->b = parse_block_or_stmt(P);
            if (accept_id(P, "else")) n->c = parse_block_or_stmt(P);
            n->line = (int16_t)line; return n;
        }
        if (strcmp(s, "for") == 0) {
            adv(P); n = nn(S_FOR); expect(P, '(');
            if (tk(P) != ';') n->a = parse_stmt(P); else adv(P);   /* parse_stmt consome ; */
            if (tk(P) != ';') n->b = parse_expr(P); expect(P, ';');
            if (tk(P) != ')') n->c = parse_simple(P);
            expect(P, ')'); n->d = parse_block_or_stmt(P); n->line = (int16_t)line; return n;
        }
        if (strcmp(s, "while") == 0) { adv(P); n = nn(S_WHILE); n->a = parse_expr(P); accept_id(P, "do"); n->b = parse_block_or_stmt(P); n->line = (int16_t)line; return n; }
        if (strcmp(s, "do") == 0) {
            adv(P); n = nn(S_DO); n->b = parse_block_or_stmt(P);
            if (!accept_id(P, "until")) perr(P, "until");
            n->a = parse_expr(P); accept(P, ';'); n->line = (int16_t)line; return n;
        }
        if (strcmp(s, "repeat") == 0) { adv(P); n = nn(S_REPEAT); n->a = parse_expr(P); n->b = parse_block_or_stmt(P); n->line = (int16_t)line; return n; }
        if (strcmp(s, "with") == 0) { adv(P); n = nn(S_WITH); n->a = parse_expr(P); n->b = parse_block_or_stmt(P); n->line = (int16_t)line; return n; }
        if (strcmp(s, "return") == 0) {
            adv(P); n = nn(S_RETURN);
            if (tk(P) != ';' && tk(P) != '}' && tk(P) != TK_EOF) n->a = parse_expr(P);
            accept(P, ';'); n->line = (int16_t)line; return n;
        }
        if (strcmp(s, "exit") == 0) { adv(P); accept(P, ';'); return nn(S_EXIT); }
        if (strcmp(s, "break") == 0) { adv(P); accept(P, ';'); return nn(S_BREAK); }
        if (strcmp(s, "continue") == 0) { adv(P); accept(P, ';'); return nn(S_CONT); }
        if (strcmp(s, "switch") == 0) {
            adv(P); n = nn(S_SWITCH); n->a = parse_expr(P); expect(P, '{');
            /* list = [case-expr or NULL(default), S_BLOCK] alternados */
            int cap = 8; n->list = (Node **)malloc(cap * 2 * sizeof(Node *));
            while (tk(P) != '}' && tk(P) != TK_EOF) {
                Node *ce = NULL;
                if (accept_id(P, "case")) { ce = parse_expr(P); expect(P, ':'); }
                else if (accept_id(P, "default")) { expect(P, ':'); }
                else { perr(P, "case"); break; }
                Node *blk = nn(S_BLOCK); int bc = 4; blk->list = (Node **)malloc(bc * sizeof(Node *));
                while (tk(P) != '}' && !is_id(P, "case") && !is_id(P, "default") && tk(P) != TK_EOF) {
                    if (blk->n >= bc) { bc *= 2; blk->list = (Node **)realloc(blk->list, bc * sizeof(Node *)); }
                    blk->list[blk->n++] = parse_stmt(P); if (P->err) break;
                }
                if (n->n >= cap) { cap *= 2; n->list = (Node **)realloc(n->list, cap * 2 * sizeof(Node *)); }
                n->list[n->n * 2] = ce; n->list[n->n * 2 + 1] = blk; n->n++;
                if (P->err) break;
            }
            expect(P, '}'); n->line = (int16_t)line; return n;
        }
        if (strcmp(s, "try") == 0) {
            adv(P); n = nn(S_TRY); n->a = parse_block(P);
            if (accept_id(P, "catch")) { expect(P, '('); if (tk(P) == TK_ID) { n->sym = local_add(P, sym_intern(cur(P)->s)); adv(P); } expect(P, ')'); n->b = parse_block(P); }
            if (accept_id(P, "finally")) n->c = parse_block(P);
            return n;
        }
        if (strcmp(s, "enum") == 0) {
            adv(P); char ename[64]; snprintf(ename, sizeof ename, "%s", cur(P)->s); adv(P); expect(P, '{');
            real v = 0;
            while (tk(P) != '}' && tk(P) != TK_EOF) {
                char full[128]; snprintf(full, sizeof full, "%s.%s", ename, cur(P)->s); adv(P);
                if (accept(P, '=')) { Node *e = parse_expr(P); if (e->k == N_NUM) v = e->num; }
                gml_enum_add(full, v); v += 1;
                if (!accept(P, ',')) break;
            }
            expect(P, '}'); return nn(S_NOP);
        }
        if (strcmp(s, "function") == 0 && P->t[P->pos + 1].t == TK_ID) { /* declaracao de funcao nomeada */
            adv(P); const char *nm = cur(P)->s; int sym = sym_intern(nm); adv(P);
            FuncDef *d = parse_function_rest(P, nm);
            script_define(sym, d);
            return nn(S_NOP);
        }
    }
    n = parse_simple(P);
    accept(P, ';');
    n->line = (int16_t)line;
    return n;
}

/* pre-varre enums de todo o codigo antes de compilar */
void gml_prescan_enums(const char *code) {
    const char *p = code;
    while ((p = strstr(p, "enum ")) != NULL) {
        if (p > code && (isalnum((unsigned char)p[-1]) || p[-1] == '_')) { p += 5; continue; }
        const char *q = p + 5; while (*q == ' ') q++;
        char ename[64]; int n = 0; while ((isalnum((unsigned char)*q) || *q == '_') && n < 63) ename[n++] = *q++; ename[n] = 0;
        while (*q == ' ' || *q == '\n' || *q == '\r' || *q == '\t') q++;
        if (*q != '{' || !n) { p += 5; continue; }
        q++; real v = 0;
        for (;;) {
            while (isspace((unsigned char)*q) || *q == ',') q++;
            if (*q == '}' || !*q) break;
            char mn[64]; int m = 0; while ((isalnum((unsigned char)*q) || *q == '_') && m < 63) mn[m++] = *q++; mn[m] = 0;
            if (!m) break;
            while (*q == ' ') q++;
            if (*q == '=') { q++; v = (real)strtod(q, (char **)&q); }
            char full[128]; snprintf(full, sizeof full, "%s.%s", ename, mn);
            real tmp; if (!enum_find(full, &tmp)) gml_enum_add(full, v);
            v += 1;
        }
        p = q;
    }
}

FuncDef *gml_compile(const char *code, const char *srcname, int is_script) {
    int nt; Tok *toks = lex(code, &nt);
    Parser P; memset(&P, 0, sizeof P); P.t = toks; P.n = nt; P.srcname = srcname;
    FuncDef *d = (FuncDef *)calloc(1, sizeof(FuncDef)); d->name = srcname; d->src = srcname; P.fn = d;
    Node *blk = nn(S_BLOCK); int cap = 16; blk->list = (Node **)malloc(cap * sizeof(Node *));
    while (tk(&P) != TK_EOF && !P.err) {
        if (blk->n >= cap) { cap *= 2; blk->list = (Node **)realloc(blk->list, cap * sizeof(Node *)); }
        Node *s = parse_stmt(&P);
        if (P.err) break;
        blk->list[blk->n++] = s;
    }
    (void)is_script;
    d->body = blk; d->nlocals = P.nloc;
    free(P.locals);
    for (int i = 0; i < nt; i++) free(toks[i].s);
    free(toks);
    if (P.err) { d->body = nn(S_NOP); d->nlocals = 0; }
    return d;
}
