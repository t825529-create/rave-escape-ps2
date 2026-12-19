/* data.h - estruturas de dados do jogo convertido (gerado por tools/convert.py, lido por data.c) */
#ifndef DATA_H
#define DATA_H
#include <stdint.h>
#include <stddef.h>

/* Um frame de sprite: imagem 8bpp indexada, recortada (trim) ao retangulo nao-transparente.
   O frame completo tem tamanho Sprite.w x Sprite.h; os pixels guardados cobrem o retangulo
   [tx,ty,tx+tw,ty+th) dentro dele. tw==0 => frame totalmente transparente (nao desenhar). */
typedef struct Frame {
    int16_t tx, ty, tw, th;
    const uint8_t *pix;   /* tw*th bytes de indices (aponta para dentro do blob tex.bin carregado em RAM) */
    const uint8_t *pal;   /* ncol*4 bytes RGBA (R,G,B,A) */
    uint16_t ncol;
    void *gfx;            /* cache do backend (textura) - preenchido pelo backend, comeca NULL */
} Frame;

typedef struct Sprite {
    const char *name;
    int w, h;             /* tamanho original do frame (NAO o trimado) */
    int xo, yo;           /* origem */
    int bl, bt, br, bb;   /* bbox de colisao em coords do sprite (inclusivo, como no GameMaker) */
    int nframes;
    float speed;          /* playbackSpeed */
    int speed_type;       /* 0 = frames por segundo, 1 = frames por game-frame */
    Frame *frames;
    /* sprite "layout": so os pixels centrais de cada celula sao guardados (grade) */
    int grid_cell;        /* 0 se o sprite nao e' de grade; senao tamanho da celula (32) */
    int grid_w, grid_h;   /* nr de celulas (w/cell, h/cell, arredondado p/ cima) */
    const uint8_t *grid;  /* nframes*grid_h*grid_w*4 bytes RGBA: cor do pixel (cx,cy)=(c*cell+cell/2, r*cell+cell/2) */
} Sprite;

/* eventType do GameMaker: 0 Create,1 Destroy,2 Alarm(num),3 Step(num 0 normal,1 begin,2 end),
   4 Collision(coll_obj),5 Keyboard,6 Mouse,7 Other(num),8 Draw(num 0 normal,64 gui,72 begin,73 end,74 gui begin,75 gui end,76 pre,77 post),
   9 KeyPress,10 KeyRelease */
typedef struct EventDef {
    int type, num;
    int coll_obj;         /* indice de objeto para type 4, senao -1 */
    const char *code;     /* fonte GML (UTF-8, terminado em NUL) */
    const char *src;      /* nome tipo "obj_player/Step_0" p/ mensagens de erro */
} EventDef;

typedef struct Object {
    const char *name;
    int sprite, mask, parent;   /* indices ou -1 */
    int depth;
    uint8_t visible, solid, persistent;
    int nevents;
    EventDef *events;
} Object;

typedef struct RoomLayer {
    const char *name;
    int depth;
    int kind;             /* 0 instancias, 1 assets (sprites), 2 background */
    int visible;
} RoomLayer;

typedef struct RoomInst {
    int obj;
    float x, y, sx, sy, rot;
    int img_index; float img_speed;
    uint32_t blend;       /* 0xBBGGRR (cor GameMaker) */
    float alpha;
    int layer;            /* indice em Room.layers */
    const char *ccode;    /* codigo de criacao da instancia ou NULL */
} RoomInst;

typedef struct RoomAsset {      /* sprite colocado direto numa camada de assets */
    int sprite; float x, y, sx, sy, rot; int img_index; float img_speed; uint32_t blend; float alpha; int layer;
} RoomAsset;

typedef struct RoomBG {
    int layer; int sprite; uint32_t colour; int show_colour;
    int htiled, vtiled, stretch; float x, y, hspeed, vspeed; float alpha;
} RoomBG;

typedef struct Room {
    const char *name;
    int w, h, speed;
    int persistent;
    int view_enabled;
    int view_x, view_y, view_w, view_h, port_w, port_h;
    int nlayers; RoomLayer *layers;
    int ninst; RoomInst *inst;       /* na ordem de criacao */
    int nassets; RoomAsset *assets;
    int nbgs; RoomBG *bgs;
    const char *ccode;               /* codigo de criacao da sala ou NULL */
} Room;

typedef struct Glyph { uint16_t ch; int16_t x, y, w, h, shift, offset; } Glyph;
typedef struct Font {
    const char *name;
    int size, lineh, ascender;
    int nglyphs; Glyph *glyphs;      /* ordenados por ch */
    int atlas;                       /* indice em G.sprites: sprite de 1 frame com o atlas da fonte */
} Font;

typedef struct Script { const char *name; const char *code; } Script;

typedef struct GameData {
    int nsprites, nobjects, nrooms, nfonts, nscripts, nsounds;
    Sprite *sprites; Object *objects; Room *rooms; Font *fonts; Script *scripts;
    const char **sounds;             /* so nomes */
    int start_room;                  /* indice da primeira sala */
    int room_w, room_h;              /* nao usado: ver Room */
    int gui_w, gui_h;                /* tamanho da GUI (1024x768, = port da view) */
    int game_speed;                  /* 60 */
} GameData;

extern GameData G;

/* carrega dir/game.bin e dir/tex.bin. retorna 0 se ok */
int data_load(const char *dir);
int data_load_mem(const uint8_t *game, size_t gsize, const uint8_t *tex, size_t tsize);   /* dados embutidos na memoria */
int res_find_sprite(const char *n);   /* -1 se nao existe */
int res_find_object(const char *n);
int res_find_room(const char *n);
int res_find_font(const char *n);
int res_find_script(const char *n);
int res_find_sound(const char *n);
#endif
