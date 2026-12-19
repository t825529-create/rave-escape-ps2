/* gml.h - nucleo do interpretador GML */
#ifndef GML_H
#define GML_H
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <math.h>
#include "data.h"

typedef float real;

enum { T_UNDEF = 0, T_REAL, T_STR, T_ARR, T_STRUCT, T_FUNC };
enum { K_STR = 1, K_ARR, K_STRUCT, K_FUNC, K_INST };

typedef struct Hdr { struct Hdr *next; uint8_t kind, mark; } Hdr;
struct Str; struct Arr; struct Struct; struct Func; struct Inst;

typedef struct Value {
    uint8_t t;
    union { real r; struct Str *s; struct Arr *a; struct Struct *o; struct Func *f; } u;
} Value;

typedef struct Str { Hdr h; int len; char d[1]; } Str;
typedef struct Arr { Hdr h; int n, cap; Value *v; } Arr;
typedef struct MapEnt { int key; Value v; } MapEnt;
typedef struct Map { int n, cap; MapEnt *e; } Map;
typedef struct Struct { Hdr h; Map m; struct Inst *inst; } Struct;

struct FuncDef; struct Node;
typedef struct Func { Hdr h; struct FuncDef *def; Struct *self; } Func;

/* ---- valores ---- */
static inline Value V_undef(void) { Value v; v.t = T_UNDEF; v.u.r = 0; return v; }
static inline Value V_real(real r) { Value v; v.t = T_REAL; v.u.r = r; return v; }
static inline Value V_bool(int b) { return V_real(b ? 1.0f : 0.0f); }
static inline Value V_str_(Str *s) { Value v; v.t = T_STR; v.u.s = s; return v; }
static inline Value V_arr_(Arr *a) { Value v; v.t = T_ARR; v.u.a = a; return v; }
static inline Value V_struct_(Struct *o) { Value v; v.t = T_STRUCT; v.u.o = o; return v; }
static inline Value V_func_(Func *f) { Value v; v.t = T_FUNC; v.u.f = f; return v; }

/* ---- simbolos ---- */
int sym_intern(const char *s);
const char *sym_name(int id);
int sym_find(const char *s);   /* 0 se nao existe */

/* ---- heap/GC ---- */
Str *str_new(const char *s, int len);
Str *str_perm(const char *s, int len);   /* fora do GC (para o AST) */
Value V_cstr(const char *s);
Arr *arr_new(int n);
void arr_push(Arr *a, Value v);
Struct *struct_new(void);
Func *func_new(struct FuncDef *d, Struct *self);
void gc_collect(void);
extern size_t gc_alloc_since;
void gc_add_root_fn(void (*fn)(void));
void gc_mark_value(Value v);
void gc_mark_struct(Struct *o);

/* ---- map ---- */
Value *map_get(Map *m, int key);          /* NULL se nao existe */
Value *map_set(Map *m, int key);          /* cria se nao existe, devolve slot */

/* ---- AST ---- */
enum {
    N_NUM, N_STR, N_UNDEF, N_LOCAL, N_VAR, N_GVAR, N_SELF, N_OTHER, N_MEMBER, N_INDEX, N_INDEXS, N_CALL, N_FUNC,
    N_BIN, N_AND, N_OR, N_XOR, N_UN, N_TERN, N_COAL, N_ARRAY, N_STRUCT, N_INCDEC, N_ASSIGNX,
    S_BLOCK, S_VAR, S_ASSIGN, S_EXPR, S_IF, S_FOR, S_WHILE, S_DO, S_REPEAT, S_SWITCH, S_WITH,
    S_RETURN, S_EXIT, S_BREAK, S_CONT, S_NOP, S_TRY
};
enum { O_ADD = 1, O_SUB, O_MUL, O_DIV, O_MOD, O_IDIV, O_EQ, O_NE, O_LT, O_LE, O_GT, O_GE,
       O_BAND, O_BOR, O_BXOR, O_SHL, O_SHR, O_NEG, O_NOT, O_BNOT, O_POS };

typedef struct Node {
    uint8_t k, op;
    int16_t line;
    int sym;             /* N_VAR/N_MEMBER/N_CALL: simbolo; N_LOCAL: slot */
    real num;
    Value cv;            /* constante (N_STR / N_CONST cache) */
    struct Node *a, *b, *c, *d;
    struct Node **list; int n;
    struct FuncDef *fn;
    int *syms;           /* N_STRUCT: chaves; S_VAR: slots */
} Node;

typedef struct FuncDef {
    const char *name;
    const char *src;
    Node *body;
    int nparams, nlocals;
    int *param_default_set;
    Node **param_defaults;
} FuncDef;

FuncDef *gml_compile(const char *code, const char *srcname, int is_script);

/* ---- contexto ---- */
typedef struct Ctx {
    struct Struct *self, *other;
    Value *loc; int nloc;
    Value *args; int argc;
    Value ret;
    int ev_obj, ev_type, ev_num, ev_coll;   /* evento atual (p/ event_inherited) */
    FuncDef *fn;
} Ctx;

Value gml_call(FuncDef *d, Struct *self, Struct *other, int argc, Value *argv, Ctx *parent);
Value gml_call_value(Value f, Struct *self_override, Struct *other, int argc, Value *argv);
void gml_run_event_code(FuncDef *d, Struct *self, Struct *other, int ev_obj, int ev_type, int ev_num, int ev_coll);

/* conversao */
real V_toreal(Value v);
int V_truth(Value v);
Value V_tostring(Value v);
const char *V_cstr_of(Value v, char *buf, int bufsz);   /* string em buf se nao for T_STR */
int V_equal(Value a, Value b);

/* ---- builtins registrados ---- */
typedef Value (*BuiltinFn)(Ctx *c, int argc, Value *argv);
typedef struct BuiltinDef { const char *name; BuiltinFn fn; } BuiltinDef;
void builtin_register(const char *name, BuiltinFn fn);
BuiltinFn builtin_lookup(int sym);
void script_define(int sym, FuncDef *d);
FuncDef *script_lookup(int sym);

/* constantes globais (c_white, etc. e nomes de recursos) */
void const_define(const char *name, real v);
int const_lookup(int sym, Value *out);

/* variaveis embutidas de instancia: indices <= NBV sao simbolos pre-internados */
Value builtin_var_get(struct Inst *in, int id);
void builtin_var_set(struct Inst *in, int id, Value v);
extern int NBV;
Value global_builtin_get(int sym, int *found);
void global_builtin_set(int sym, Value v, int *found);

extern Struct *g_global;
void gml_warn(const char *fmt, ...);
extern int gml_curline;
extern const char *gml_cursrc;
#endif
