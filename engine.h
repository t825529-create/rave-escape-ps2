/* engine.h - instancias, salas, eventos, entrada, desenho */
#ifndef ENGINE_H
#define ENGINE_H
#include "gml.h"

#define NALARM 12
typedef struct Inst {
    Struct s;                 /* DEVE ser o primeiro */
    int id, obj;
    real x, y, xprev, yprev, xstart, ystart;
    real hspd, vspd, friction, gravity, gravdir, dir, spd;
    struct Inst *hnext;
    int sprite, mask;
    real image_index, image_speed, xscale, yscale, angle, alpha;
    uint32_t blend;
    int depth;
    int layer;
    uint8_t visible, solid, persistent, dead, active, created;
    int alarm[NALARM];
    int bk_si; real bk_xs, bk_ys, bk_l, bk_t, bk_r, bk_b;   /* cache da bbox relativa */
} Inst;

void *gc_alloc_inst(size_t sz);

/* ---- entrada (preenchida pelo main/plataforma) ---- */
enum { KEY_UP, KEY_DOWN, KEY_LEFT, KEY_RIGHT, KEY_SPACE, KEY_SHIFT, KEY_R, KEY_P, KEY_F, KEY_F3, KEY_F4,
       KEY_W, KEY_A, KEY_S, KEY_D, KEY_ENTER, KEY_ESC, KEY_ANY, KEY__N };
typedef struct Input {
    uint8_t key[KEY__N];      /* 1 = pressionada neste frame */
    uint8_t mb[3];            /* esquerdo, direito, meio */
    float mouse_x, mouse_y;   /* em coordenadas GUI (1024x768) */
} Input;
extern Input g_in;

/* ---- engine ---- */
void engine_init(const char *datadir, const uint8_t *gbin, size_t gn, const uint8_t *tbin, size_t tn);   /* gbin!=NULL: dados embutidos */
void engine_start(void);
int  engine_frame(int draw);     /* um passo completo; retorna 0 para encerrar */
void engine_goto_room(int r);
extern int g_room, g_frame;
extern int g_pending_room;

Inst *inst_by_id(int id);
Inst *inst_create(real x, real y, int depth, int obj);
void inst_destroy(Inst *in);
int obj_is_a(int obj, int ancestor);
int engine_inst_count(void);
Inst *engine_inst_at(int i);

/* colisao */
int inst_bbox_at(Inst *in, real x, real y, real *l, real *t, real *r, real *b);  /* 0 se sem mascara */
int match_obj(Inst *i, int spec);
int gather_objs(int spec, Inst **out, int cap);     /* instancias ativas que casam com spec (objeto, id ou all) */
extern Inst **g_inst; extern int g_ninst;
extern Inst **g_deact; extern int g_ndeact;
Inst *coll_place(Inst *self, real x, real y, int spec);
int coll_list(Inst *self, real x, real y, int spec, Inst **out, int cap);
Inst *coll_rect(real x1, real y1, real x2, real y2, int spec, Inst *notme);
Inst *coll_point(real x, real y, int spec, Inst *notme);
Inst *coll_line(real x1, real y1, real x2, real y2, int spec, Inst *notme);
Inst *coll_circle(real x, real y, real r, int spec, Inst *notme);
void inst_set_speed(Inst *in, real spd);
void inst_set_dir(Inst *in, real dir);
void inst_set_hv(Inst *in, real h, real v);
void inst_deactivate(Inst *in); void inst_activate_all(void); void inst_deactivate_all(Inst *except);
int layer_find(const char *name);
int layer_depth(int idx);
void eng_run_event(Inst *in, int type, int num, Inst *other);
int eng_event_inherited(Ctx *c);
int engine_wants_quit(void); void engine_quit(void); void engine_restart(void);
extern real g_sc, g_ox, g_oy;       /* transformacao mundo->GUI atual */
void eng_draw_sprite(Sprite *sp, int frame, real x, real y, real xs, real ys, real rot, uint32_t col, real alpha);
void eng_draw_self(Inst *in);
void eng_effect(int kind, real x, real y, real size, uint32_t col);
extern uint8_t g_kdown[KEY__N], g_kpress[KEY__N], g_krel[KEY__N];
extern uint8_t g_mdown[3], g_mpress[3], g_mrel[3];
extern real g_mouse_x, g_mouse_y;
extern uint32_t g_time_ms; extern int g_fps;
extern int g_zoom_reset;


/* camera */
extern real cam_x, cam_y, cam_w, cam_h;

/* desenho de alto nivel exposto aos builtins */
extern uint32_t d_color; extern real d_alpha; extern int d_font, d_halign, d_valign;
void draw_set_state_reset(void);

/* ---- gfx (implementado por gfx_soft.c ou gfx_ps2.c) ---- */
void gfx_init(void);
void gfx_frame_begin(uint32_t clear_bgr);
void gfx_frame_end(void);
void gfx_sprite(Sprite *s, int frame, float x, float y, float xs, float ys, float rot, uint32_t blend, float alpha);
void gfx_sprite_part(Sprite *s, int frame, float sx, float sy, float sw, float sh, float x, float y, float xs, float ys, float rot, uint32_t blend, float alpha);
void gfx_rect(float x1, float y1, float x2, float y2, uint32_t col, float alpha, int outline);
void gfx_line(float x1, float y1, float x2, float y2, float w, uint32_t c1, uint32_t c2, float alpha);
void gfx_circle(float x, float y, float r, uint32_t cin, uint32_t cout, int outline, float alpha);
void gfx_ellipse(float x1, float y1, float x2, float y2, uint32_t cin, uint32_t cout, int outline, float alpha);
void gfx_set_blend(int add);
void gfx_set_fog(int on, uint32_t col);

Struct *eng_value_to_struct(Value v);
void inst_run_create(Inst *in);
void gfx_set_clear_color(uint32_t c);
void builtins_frame_begin(void);
void builtins_init(void);
void builtins_gc_roots(void);
#endif
