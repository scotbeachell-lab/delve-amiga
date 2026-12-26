#ifndef GFX_H
#define GFX_H
#include <exec/types.h>

#define SCR_W   320
#define SCR_H   256
#define ROWB    40                  /* bytes per plane row          */
#define PLANES  7                   /* 6 for the art, the top one is shadow */
#define LINEB   (ROWB * PLANES)     /* bytes per interleaved line   */
#define BUFSIZE (LINEB * SCR_H)
#define PLAY_H  224                 /* playfield height (14 tiles)  */

/* bob variants */
#define VAR_NORMAL 0
#define VAR_WHITE  1
#define VAR_RED    2

extern UBYTE *bgbuf;       /* clean background (tiles + floor items)   */
extern UBYTE *backbuf;     /* buffer being drawn this frame            */
extern UBYTE *frontbuf;    /* newest finished buffer (on screen)       */
#define SCREENS 3          /* the third is for frames that take too long */

int  gfx_init(void);
void gfx_free(void);
void gfx_start_display(void);

/* opaque 16x16 tile at pixel position (x multiple of 16) */
void gfx_tile(UBYTE *buf, WORD x, WORD y, UWORD tile);
/* transparent 16x16 tile at any pixel position, no dirty tracking */
void gfx_stamp(UBYTE *buf, WORD x, WORD y, UWORD tile, UWORD variant);

/* playfield moving objects, clipped to the playfield by moving them inside it */
typedef struct {
    WORD x, y;
    UWORD tile;
    UBYTE var, shadow;         /* shadow: also cast a drop shadow */
    WORD key;                  /* for the caller to sort by */
} Bob;
#define MAXBOBS 64
/* erase the last bobs in backbuf and draw these, in this order */
void bobs_draw(Bob **v, WORD n);

void gfx_copy_area(UBYTE *src, UBYTE *dst, WORD y0, WORD h);   /* whole lines */
void gfx_clear_area(UBYTE *dst, WORD y0, WORD h);
void gfx_show_bg(WORD y0, WORD h);     /* copy bgbuf to all screens */
void gfx_rect(UBYTE *buf, WORD x, WORD y, WORD w, WORD h, UWORD col);
void gfx_text(UBYTE *buf, WORD x, WORD y, const char *s, UWORD fg, WORD bg);
void gfx_text_all(WORD x, WORD y, const char *s, UWORD fg, WORD bg);   /* all screens */
void gfx_rect_all(WORD x, WORD y, WORD w, WORD h, UWORD col);

void gfx_copy_cell(WORD x, WORD y);
void gfx_stamp_both(WORD x, WORD y, UWORD tile, UWORD variant);
void gfx_text2x_all(WORD x, WORD y, const char *s, UWORD col);

void gfx_swap(void);                /* show backbuf at the next VBL */
void gfx_fade(WORD level);           /* 0 = black .. 16 = full */
void gfx_menu_mode(BOOL on);         /* on: panel gradient above the HUD (it costs time) and no
                                        torchlight. Only while the screen is black */
void gfx_set_biome(WORD b);          /* re-tint walls/floors */
void gfx_shake(WORD frames, WORD amp);
void gfx_shadow(UBYTE *buf, WORD x, WORD y, UWORD sh);
void gfx_reset_dirty(void);

/* torchlight: an eighth bitplane of its own that marks the dark parts of the room */
enum { LIGHT_TORCH, LIGHT_GLOW };
void gfx_lights_clear(void);                    /* new room, all dark ... */
void gfx_lights_add(WORD x, WORD y, WORD kind); /* ... with these lights (x multiple of 8) */
void gfx_lights_done(void);
/* moving lights in backbuf, every frame; the hero's comes first */
enum { LIGHT_HERO, LIGHT_FLASH, LIGHT_MAGIC, MOVING_LIGHTS };
typedef struct { WORD x, y, kind; } Light;
#define MAX_LIGHTS 3
void gfx_light(const Light *l, WORD n);

/* text helpers */
char *fmt_int(char *dst, LONG v);
WORD str_len(const char *s);
#endif
