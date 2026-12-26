/* AGA display: 320x256, 7 interleaved bitplanes, 4x fetch mode, 24-bit palette.
 * Colours 0-63 are the art, 64-127 the same ones in shadow (the top bitplane).
 * In rooms an eighth bitplane from a buffer of its own marks what no torch reaches:
 * 128-255 are the dark version of 0-127.
 * Copper list: bitplane pointers, display setup, 256-colour palette, then a
 * per-scanline gradient for the panel colour and a bitplane-pointer reload at the
 * HUD line (so the playfield can shake while the HUD stays put). */
#include <exec/memory.h>
#include <proto/exec.h>
#include "hw.h"
#include "sys.h"
#include "gfx.h"
#include "assets.h"

#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))

UBYTE *bgbuf, *backbuf, *frontbuf;
static UBYTE *screens[SCREENS];
static UBYTE *chipmem;
static ULONG chipsize;
static UWORD *copper;
static UWORD cop_bplptr;       /* top-of-frame BPLxPT moves                  */
static UWORD cop_hudptr;       /* BPLxPT reload at the HUD line              */
static UWORD cop_pal;          /* palette                                    */
static UWORD cop_grad;         /* first gradient line                        */
static UWORD cop_con0;         /* BPLCON0: 7 or 8 planes                     */
static UWORD cop_skip;         /* COPJMP2 here skips most of the gradient     */
static volatile UBYTE swap_pending;
static UWORD cur;              /* index of back buffer                       */
static volatile WORD shake_t, shake_amp;

#define COP_WORDS 4200
#define BANKS (NUM_COLS * 4 / 32)
#define PTR_WORDS ((PLANES + 1) * 4)         /* pointers of all planes and the light */
#define COP_NOP 0x01fe         /* a register that does nothing               */
#define GRAD_WORDS 10          /* words per gradient line: WAIT + 4 MOVEs    */
#define CON0_MENU ((PLANES << 12) | 0x0201)  /* 7 planes, colour, ECSENA          */
#define CON0_ROOM 0x0211                     /* 8 planes: the count's top bit is bit 4 */
#ifndef DDFSTOP_VAL
#define DDFSTOP_VAL 0x00b8     /* 4x fetch lores: 5 blocks of 64px           */
#endif

#define SHAKE_MAX 8                          /* lines the playfield can move */
#define LIGHT_LINES (SCR_H + SHAKE_MAX)      /* the last ones stay clear, for the HUD */
/* moving lights: radius, lines, words including one for the shift; LIGHT_ order */
static const struct { WORD r, h, w; } mlight[MOVING_LIGHTS] = { { 46, 108, 8 }, { 30, 62, 5 }, { 20, 42, 4 } };
#define MLIGHT_WORDS (16 * (108 * 8 + 62 * 5 + 42 * 4))

static ULONG cur_pal[NUM_COLS];
static volatile UBYTE flow;             /* cycle the scenery colours of this theme  */
static BOOL lights_on;

static UBYTE *lightbuf, *backlight, *frontlight;     /* see "torchlight" below */

/* ------------------------------------------------------------------ copper */
static void set_ptrs(UWORD at, UBYTE *buf)
{
    UWORD i, *c = copper + at;
    for (i = 0; i < PLANES; i++) {
        ULONG p = (ULONG)(buf + i * ROWB);
        c[i * 4 + 1] = (UWORD)(p >> 16);
        c[i * 4 + 3] = (UWORD)p;
    }
}

static void set_light_ptr(UWORD at, UBYTE *p)
{
    copper[at + PLANES * 4 + 1] = (UWORD)((ULONG)p >> 16);
    copper[at + PLANES * 4 + 3] = (UWORD)(ULONG)p;
}

static UBYTE faded[256];                      /* v * level / 16: a fade writes 256 colours */
static void set_fade(WORD level)
{
    UWORD i, v = 0;
    for (i = 0; i < 256; i++, v += level) faded[i] = (UBYTE)(v >> 4);
}

static inline void split_rgb(ULONG rgb, UWORD *hi, UWORD *lo)
{
    UWORD r = faded[(rgb >> 16) & 0xff], g = faded[(rgb >> 8) & 0xff], b = faded[rgb & 0xff];
    *hi = ((r << 4) & 0xf00) | (g & 0xf0) | (b >> 4);
    *lo = ((r & 15) << 8) | ((g & 15) << 4) | (b & 15);
}

/* shadow bank: darker, slightly cooler */
static ULONG shade(ULONG rgb)
{
    UWORD r = (UWORD)((rgb >> 16) & 0xff), g = (UWORD)((rgb >> 8) & 0xff), b = (UWORD)(rgb & 0xff);
    r = r * 9 / 20; g = g * 9 / 20; b = b * 11 / 20 + 4;
    return ((ULONG)r << 16) | ((ULONG)g << 8) | b;
}

/* a colour by torchlight, which warms the walls and the floor */
static ULONG lit(UWORD i)
{
    ULONG rgb = cur_pal[i];
    UWORD r, g, b;
    if (!lights_on || i < ENV_START) return rgb;
    r = (UWORD)((rgb >> 16) & 0xff); g = (UWORD)((rgb >> 8) & 0xff); b = (UWORD)(rgb & 0xff);
    r += r >> 4; g += g >> 6; b -= b >> 4;
    if (r > 255) r = 255;
    if (g > 255) g = 255;
    return ((ULONG)r << 16) | ((ULONG)g << 8) | b;
}

/* ... and where no light falls: dim and bluish. Characters and items stay easier to see
 * than the room; flames and whatever glows in this theme keep their full colour. */
static ULONG dark(UWORD i)
{
    ULONG rgb = cur_pal[i];
    UWORD r, g, b;
    if ((i >= COL_FLAME0 && i < COL_FLAME0 + 3) || (flow && i > COL_SCENE0)) return rgb;
    r = (UWORD)((rgb >> 16) & 0xff); g = (UWORD)((rgb >> 8) & 0xff); b = (UWORD)(rgb & 0xff);
    if (i < ENV_START) { r = r * 11 >> 4; g = g * 11 >> 4; b = b * 13 >> 4; }
    else { r = r * 9 >> 4; g = g * 9 >> 4; b = (b * 10 >> 4) + 3; }
    return ((ULONG)r << 16) | ((ULONG)g << 8) | b;
}

/* All versions of a colour: lit, lit in shadow, dark, dark in shadow. They are worked out
 * when the colour changes, as a fade step has to write 256 of them. */
static ULONG full_pal[NUM_COLS * 4];

static void mix_color(UWORD i)
{
    full_pal[i] = lit(i);
    full_pal[i + NUM_COLS] = shade(full_pal[i]);
    full_pal[i + NUM_COLS * 2] = dark(i);
    full_pal[i + NUM_COLS * 3] = shade(full_pal[i + NUM_COLS * 2]);
}

static void mix_palette(void)
{
    UWORD i;
    for (i = 0; i < NUM_COLS; i++) mix_color(i);
}

/* change one colour on screen */
static void write_colors(UWORD i)
{
    UWORD k;
    mix_color(i);
    for (k = i; k < NUM_COLS * 4; k += NUM_COLS) {
        UWORD *c = copper + cop_pal + (k >> 5) * 132 + 3 + (k & 31) * 2;
        split_rgb(full_pal[k], c, c + 66);
    }
}

/* the dark half isn't on screen in menus */
static void write_palette(void)
{
    const ULONG *q = full_pal;
    UWORD *c = copper + cop_pal + 3;
    WORD bank, i, n = lights_on ? BANKS : BANKS / 2;
    for (bank = 0; bank < n; bank++, c += 68)
        for (i = 0; i < 32; i++, c += 2) split_rgb(*q++, c, c + 66);
}

/* panel colour gradient, one entry per scanline */
static ULONG grad_rgb(WORD y)
{
    WORD r, g, b, t;
    if (y >= PLAY_H) {                  /* HUD: lighter top edge fading down */
        t = y - PLAY_H;
        r = 58 - t; g = 50 - t; b = 92 - t;
    } else {                            /* menus: deep blue -> purple -> dark */
        t = y;
        r = 34 + t / 6; g = 26 + t / 16; b = 70 - t / 10;
        if (y > 160) { r -= (y - 160) / 3; g -= (y - 160) / 5; b -= (y - 160) / 4; }
    }
    if (r < 0) r = 0;
    if (g < 0) g = 0;
    if (b < 0) b = 0;
    return ((ULONG)r << 16) | ((ULONG)g << 8) | b;
}

static void write_gradient(void)
{
    WORD y;
    for (y = 0; y < SCR_H; y++) {
        UWORD *c = copper + cop_grad + y * GRAD_WORDS + (y >= 256 - 0x2c ? 2 : 0) + (y >= PLAY_H ? PTR_WORDS + 2 : 0);
        split_rgb(grad_rgb(y), &c[5], &c[9]);
    }
}

static void build_copper(void)
{
    UWORD *c = copper, i, bank;
    WORD y;
    UWORD gb = COL_HUDBG >> 5, gi = COL_HUDBG & 31;
#define MOVE(reg, val) do { *c++ = (reg); *c++ = (val); } while (0)
    cop_bplptr = (UWORD)(c - copper);
    for (i = 0; i <= PLANES; i++) {
        MOVE(BPL1PTH + i * 4, 0);
        MOVE(BPL1PTH + i * 4 + 2, 0);
    }
    MOVE(FMODE, 0x0003);
    cop_con0 = (UWORD)(c - copper) + 1;
    MOVE(BPLCON0, CON0_MENU);
    MOVE(BPLCON1, 0x0000);
    MOVE(BPLCON2, 0x0000);
    MOVE(BPLCON4, 0x0011);
    MOVE(DIWSTRT, 0x2c81);
    MOVE(DIWSTOP, 0x2cc1);
    MOVE(DDFSTRT, 0x0038);
    MOVE(DDFSTOP, DDFSTOP_VAL);
    MOVE(BPL1MOD, LINEB - ROWB);
    MOVE(BPL2MOD, LINEB - ROWB);
    for (i = 0; i < 8; i++) {     /* disarm all sprites */
        MOVE(0x142 + i * 8, 0);
        MOVE(0x144 + i * 8, 0);
        MOVE(0x146 + i * 8, 0);
    }
    cop_pal = (UWORD)(c - copper);
    for (bank = 0; bank < BANKS; bank++) {
        MOVE(BPLCON3, (bank << 13) | 0x0c00);
        for (i = 0; i < 32; i++) MOVE(COLOR00 + i * 2, 0);
        MOVE(BPLCON3, (bank << 13) | 0x0e00);   /* LOCT: low nibbles */
        for (i = 0; i < 32; i++) MOVE(COLOR00 + i * 2, 0);
    }
    MOVE(COP2LC, 0);              /* -> line 256, set below */
    MOVE(COP2LC + 2, 0);
    cop_skip = (UWORD)(c - copper);
    MOVE(COP_NOP, 0);
    cop_grad = (UWORD)(c - copper);
    for (y = 0; y < SCR_H; y++) {
        WORD line = 0x2c + y;
        if (line == 256) {
            ULONG at = (ULONG)c;
            copper[cop_skip - 3] = (UWORD)(at >> 16);
            copper[cop_skip - 1] = (UWORD)at;
            *c++ = 0xffdf; *c++ = 0xfffe;                    /* past line 255 */
        }
        if (y == PLAY_H) {
            /* end of the previous line, after its last bitplane fetch */
            *c++ = (UWORD)((((line - 1) & 0xff) << 8) | 0xdf);
            *c++ = 0xfffe;
            cop_hudptr = (UWORD)(c - copper);
            for (i = 0; i <= PLANES; i++) {
                MOVE(BPL1PTH + i * 4, 0);
                MOVE(BPL1PTH + i * 4 + 2, 0);
            }
        }
        *c++ = (UWORD)(((line & 0xff) << 8) | 0x07);
        *c++ = 0xfffe;
        MOVE(BPLCON3, (gb << 13) | 0x0c00);
        MOVE(COLOR00 + gi * 2, 0);
        MOVE(BPLCON3, (gb << 13) | 0x0e00);
        MOVE(COLOR00 + gi * 2, 0);
    }
    MOVE(BPLCON3, 0x0c00);
    *c++ = 0xffff;
    *c++ = 0xfffe;
#undef MOVE
}

static void show_buffer(UBYTE *buf, WORD dy)
{
    UWORD i;
    set_ptrs(cop_bplptr, buf + (LONG)dy * LINEB);
    set_ptrs(cop_hudptr, buf + (LONG)PLAY_H * LINEB);
    for (i = 0; i < PLANES; i++)
        REG32(BPL1PTH + i * 4) = (ULONG)(buf + (LONG)dy * LINEB + i * ROWB);
    set_light_ptr(cop_bplptr, frontlight + (LONG)dy * LINEB);
    REG32(BPL8PTH) = (ULONG)(frontlight + (LONG)dy * LINEB);
}

static void init_bobs(void);
static void init_lights(UBYTE *p);
#define LIGHT_MEM (LIGHT_LINES * LINEB + 2 * PLAY_H * ROWB + MLIGHT_WORDS * 2)

int gfx_init(void)
{
    UWORD i;
    init_bobs();
    chipsize = (ULONG)BUFSIZE * (SCREENS + 1) + 16 + LIGHT_MEM + COP_WORDS * 2;
    chipmem = AllocMem(chipsize, MEMF_CHIP | MEMF_CLEAR);
    if (!chipmem)
        return 0;
    {
        UBYTE *p = (UBYTE *)(((ULONG)chipmem + 7) & ~7UL);   /* 64-bit align */
        for (i = 0; i < SCREENS; i++, p += BUFSIZE) screens[i] = p;
        bgbuf = p;
        init_lights(p + BUFSIZE);
        copper = (UWORD *)(p + BUFSIZE + LIGHT_MEM);
    }
    for (i = 0; i < NUM_COLS; i++) cur_pal[i] = pal_rgb[i];
    cur = 1;
    frontbuf = screens[0];
    backbuf = screens[1];
    build_copper();
    set_fade(16);
    mix_palette();
    write_palette();
    write_gradient();
    set_ptrs(cop_bplptr, frontbuf);
    set_ptrs(cop_hudptr, frontbuf + (LONG)PLAY_H * LINEB);
    set_light_ptr(cop_bplptr, frontlight);
    set_light_ptr(cop_hudptr, lightbuf + (LONG)(LIGHT_LINES - (SCR_H - PLAY_H)) * LINEB);
    return 1;
}

void gfx_free(void)
{
    if (chipmem)
        FreeMem(chipmem, chipsize);
    chipmem = 0;
}

void gfx_start_display(void)
{
    REG32(COP1LC) = (ULONG)copper;
    REG16(COPJMP1) = 0;
    REG16(DMACON) = DMAF_SETCLR | DMAF_MASTER | DMAF_RASTER | DMAF_COPPER | DMAF_BLITTER;
}

/* called from VBL interrupt */
void gfx_vbl(void)
{
    static UWORD flame_t, flow_t;
    WORD dy = 0;
    if (shake_t > 0) {
        shake_t--;
        dy = (shake_t & 1) ? shake_amp : 0;
        if (shake_t == 0) dy = 0;
        swap_pending |= 2;               /* force pointer refresh */
    }
    if (swap_pending) {
        show_buffer(frontbuf, dy);
        swap_pending = 0;
    }
    /* water, slime, lava and runes: move three colours along */
    if (flow && ++flow_t >= 12) {
        ULONG t = cur_pal[COL_SCENE0 + 1];
        WORD i;
        flow_t = 0;
        cur_pal[COL_SCENE0 + 1] = cur_pal[COL_SCENE0 + 2];
        cur_pal[COL_SCENE0 + 2] = cur_pal[COL_SCENE0 + 3];
        cur_pal[COL_SCENE0 + 3] = t;
        for (i = 1; i < 4; i++) write_colors(COL_SCENE0 + i);
    }
    /* torch flicker: rotate the three flame colours */
    if (++flame_t >= 5) {
        ULONG t = cur_pal[COL_FLAME0];
        flame_t = 0;
        if (frame_count & 32) {
            cur_pal[COL_FLAME0] = cur_pal[COL_FLAME0 + 1];
            cur_pal[COL_FLAME0 + 1] = cur_pal[COL_FLAME0 + 2];
            cur_pal[COL_FLAME0 + 2] = t;
        } else {
            cur_pal[COL_FLAME0] = cur_pal[COL_FLAME0 + 2];
            cur_pal[COL_FLAME0 + 2] = cur_pal[COL_FLAME0 + 1];
            cur_pal[COL_FLAME0 + 1] = t;
        }
        write_colors(COL_FLAME0); write_colors(COL_FLAME0 + 1); write_colors(COL_FLAME0 + 2);
    }
}

void gfx_shake(WORD frames, WORD amp)
{
    if (frames > shake_t) shake_t = frames;
    shake_amp = amp;
}

void gfx_swap(void)
{
    static ULONG started;               /* when this frame's work began */
    wait_blit();
    while (swap_pending & 1) ;          /* the frame before is still waiting its turn */
    frontlight = backlight;
    frontbuf = backbuf;
    if (++cur == SCREENS) cur = 0;
    backbuf = screens[cur];
    swap_pending = 1;
    /* In time: wait, so input is read as late as possible. Late: start on the next frame
     * at once in the free buffer, instead of losing the rest of this refresh. */
    if (frame_count == started)
        while (swap_pending & 1) ;
    started = frame_count;
}

void gfx_fade(WORD level)
{
    set_fade(level);
    write_palette();
    write_gradient();
}

void gfx_menu_mode(BOOL on)
{
    copper[cop_skip] = on ? COP_NOP : COPJMP2;
    copper[cop_con0] = on ? CON0_MENU : CON0_ROOM;
    lights_on = !on;
    mix_palette();                   /* the next gfx_fade() writes them */
}

void gfx_set_biome(WORD b)
{
    WORD i;
    flow = 0;                        /* keep the interrupt away while they change */
    for (i = 0; i < ENV_COLS; i++) cur_pal[ENV_START + i] = biome_pal[b][i];
    flow = biome_flow[b];
    mix_palette();
    write_palette();
}

/* single-plane shadow: sets the top bitplane under a 16x16 1-plane mask (darkens) */
void gfx_shadow(UBYTE *buf, WORD x, WORD y, UWORD sh)
{
    UWORD shift = x & 15;
    UBYTE *d = buf + (LONG)y * LINEB + (PLANES - 1) * ROWB + ((x >> 4) << 1);
    WORD h = 16;
    if (y + h > PLAY_H) h = PLAY_H - y;
    if (h <= 0) return;
    wait_blit();
    REG16(BLTCON0) = (shift << 12) | 0x0bfa;      /* A,C,D : D = A | C */
    REG16(BLTCON1) = 0;
    REG16(BLTAFWM) = 0xffff;
    REG16(BLTALWM) = 0x0000;
    REG16(BLTAMOD) = (UWORD)-2;
    REG16(BLTCMOD) = LINEB - 4;
    REG16(BLTDMOD) = LINEB - 4;
    REG32(BLTAPT) = (ULONG)(shadow_masks + sh * 16);
    REG32(BLTCPT) = (ULONG)d;
    REG32(BLTDPT) = (ULONG)d;
    REG16(BLTSIZE) = (h << 6) | 2;
}

/* ------------------------------------------------------------------ blits */
void gfx_tile(UBYTE *buf, WORD x, WORD y, UWORD tile)
{
    wait_blit();
    REG16(BLTCON0) = 0x09f0;
    REG16(BLTCON1) = 0;
    REG16(BLTAFWM) = 0xffff;
    REG16(BLTALWM) = 0xffff;
    REG16(BLTAMOD) = 0;
    REG16(BLTDMOD) = ROWB - 2;
    REG32(BLTAPT) = (ULONG)(tile_gfx + tile * TILE_WORDS);
    REG32(BLTDPT) = (ULONG)(buf + y * LINEB + (x >> 3));
    REG16(BLTSIZE) = ((16 * PLANES) << 6) | 1;
}

static const UWORD *variant_gfx(UWORD v)
{
    return v == VAR_WHITE ? tile_gfx_white : v == VAR_RED ? tile_gfx_red : tile_gfx;
}

void gfx_stamp(UBYTE *buf, WORD x, WORD y, UWORD tile, UWORD variant)
{
    UWORD shift = x & 15;
    wait_blit();
    REG16(BLTCON0) = (shift << 12) | 0x0fca;
    REG16(BLTCON1) = shift << 12;
    REG16(BLTAFWM) = 0xffff;
    REG16(BLTALWM) = 0x0000;
    REG16(BLTAMOD) = (UWORD)-2;
    REG16(BLTBMOD) = (UWORD)-2;
    REG16(BLTCMOD) = ROWB - 4;
    REG16(BLTDMOD) = ROWB - 4;
    REG32(BLTAPT) = (ULONG)(tile_mask + tile * TILE_WORDS);
    REG32(BLTBPT) = (ULONG)(variant_gfx(variant) + tile * TILE_WORDS);
    {
        UBYTE *d = buf + y * LINEB + ((x >> 4) << 1);
        REG32(BLTCPT) = (ULONG)d;
        REG32(BLTDPT) = (ULONG)d;
    }
    REG16(BLTSIZE) = ((16 * PLANES) << 6) | 2;
}

/* ------------------------------------------------------------- bobs
 * The A1200's code sits in chip RAM, where every fetch competes with the display and the
 * blitter, so the main loop below must stay small enough for the 68020's 256-byte
 * instruction cache. Everything that depends only on the tile is worked out at startup.
 * Only the rows (and words) of a tile that have pixels are blitted. */
typedef struct {
    ULONG src;                 /* first row with pixels, bytes from the start of the sheet */
    UWORD top, rows;           /* the same row in a screen buffer; height for BLTSIZE */
    UWORD sh_top, sh_rows;     /* ... of the area including a drop shadow */
    UBYTE right, sh_right;     /* rightmost pixel column */
    UWORD pad;                 /* 16 bytes: cheap to index */
} TileBlit;
static TileBlit tile_blit[NUM_TILES];
static ULONG line_off[PLAY_H];             /* y * LINEB */

typedef struct { ULONG off; UWORD size, mod; } Dirty;
static Dirty dirty[SCREENS][MAXBOBS + 1];        /* areas to put back, ends with size 0 */

/* the blitter registers, from BLTCON0 */
typedef volatile struct {
    ULONG con;                 /* BLTCON0, BLTCON1 */
    UWORD afwm, alwm;
    ULONG c, b, a, d;
    UWORD size, pad[3];
    UWORD cmod, bmod, amod, dmod;
} BltRegs;
/* p in an address register the compiler can't see through: it would otherwise spell out
 * the full address in every instruction, and the loops outgrow the cache */
#define IN_REG(p, addr) __asm__("" : "=a" (p) : "0" (addr))
#define BLT_BUSY(r) (*(volatile UBYTE *)((ULONG)(r) + DMACONR - BLTCON0) & (DMAF_BBUSY >> 8))
/* the first read may come too early to see a blit that has only just been started */
#define BLT_WAIT(r) do { (void)BLT_BUSY(r); while (BLT_BUSY(r)) ; } while (0)

/* first and last row and the last column with pixels; 0 = empty */
static BOOL find_box(const UWORD *mask, WORD step, WORD *first, WORD *last, WORD *right)
{
    UWORD all = 0;
    WORD r;
    for (r = 0; r < 16; r++, mask += step)
        if (*mask) { if (!all) *first = r; *last = r; all |= *mask; }
    if (!all) return 0;
    for (*right = 15; !(all & (0x8000 >> *right)); (*right)--) ;
    return 1;
}

static WORD drop_first, drop_last, drop_right;

static void init_bobs(void)
{
    WORD t, first, last, right;
    for (t = 0; t < PLAY_H; t++) line_off[t] = (ULONG)t * LINEB;
    find_box(shadow_masks + SH_DROP * 16, 1, &drop_first, &drop_last, &drop_right);
    for (t = 0; t < NUM_TILES; t++) {
        TileBlit *b = &tile_blit[t];
        first = 0; last = 0; right = 0;    /* an empty tile blits one blank row */
        find_box(tile_mask + (LONG)t * TILE_WORDS, PLANES, &first, &last, &right);
        b->src = (ULONG)t * (TILE_WORDS * 2) + first * (PLANES * 2);
        b->top = first * LINEB;
        b->rows = ((last - first + 1) * PLANES) << 6;
        b->right = (UBYTE)right;
        first = MIN(first, drop_first); last = MAX(last, drop_last);
        b->sh_top = first * LINEB;
        b->sh_rows = ((last - first + 1) * PLANES) << 6;
        b->sh_right = (UBYTE)MAX(right, drop_right);
    }
}

void gfx_reset_dirty(void)
{
    WORD i;
    for (i = 0; i < SCREENS; i++) dirty[i][0].size = 0;
}

static void restore_all(const Dirty *r)
{
    ULONG bg = (ULONG)bgbuf, back = (ULONG)backbuf;
    UWORD size;
    BltRegs *blt;
    IN_REG(blt, 0xdff000 + BLTCON0);
    wait_blit();
    blt->con = 0x09f00000;
    blt->afwm = 0xffff;
    blt->alwm = 0xffff;
    while ((size = r->size)) {
        ULONG off = r->off;
        UWORD mod = r->mod;
        r++;
        BLT_WAIT(blt);
        blt->amod = mod; blt->dmod = mod;
        blt->a = bg + off;
        blt->d = back + off;
        blt->size = size;
    }
}

static void __attribute__((noinline)) bob_clamp(Bob *b)
{
    b->x = b->x < 0 ? 0 : MIN(b->x, SCR_W - 16);
    b->y = b->y < 0 ? 0 : MIN(b->y, PLAY_H - 16);
}

void bobs_draw(Bob **v, WORD n)
{
    static const UWORD *const sheet[3] = { tile_gfx, tile_gfx_white, tile_gfx_red };
    const ULONG back = (ULONG)backbuf;
    const ULONG drop_src = (ULONG)(shadow_masks + SH_DROP * 16 + drop_first);
    const ULONG drop_dst = drop_first * LINEB + (PLANES - 1) * ROWB;
    const UWORD drop_size = ((drop_last - drop_first + 1) << 6) | 2;
    const ULONG masks = (ULONG)tile_mask;
    const TileBlit *tiles;
    const ULONG *lines;
    BltRegs *blt;
    Dirty *r = dirty[cur];
    IN_REG(blt, 0xdff000 + BLTCON0);
    IN_REG(tiles, tile_blit);
    IN_REG(lines, line_off);
    restore_all(r);
    if (n > MAXBOBS) n = MAXBOBS;
    for (; n > 0; n--) {
        Bob *b = *v++;
        const TileBlit *t = &tiles[b->tile];
        ULONG off, src;
        UWORD shift, right, rows, top;
        if ((UWORD)b->x > SCR_W - 16 || (UWORD)b->y > PLAY_H - 16) bob_clamp(b);
        shift = b->x & 15;
        off = lines[b->y] + ((b->x >> 3) & ~1);
        right = t->right; rows = t->rows; top = t->top;
        if (b->shadow) {       /* darken: set the top bitplane under the shadow mask (D = A | C) */
            ULONG d = back + off + drop_dst;
            BLT_WAIT(blt);
            blt->con = (ULONG)(((UWORD)(shift << 12)) | 0x0bfa) << 16;
            blt->alwm = 0;
            blt->a = drop_src;
            blt->c = d; blt->d = d;
            blt->cmod = LINEB - 4; blt->dmod = LINEB - 4;
            blt->amod = (UWORD)-2;
            blt->size = drop_size;
            right = t->sh_right; rows = t->sh_rows; top = t->sh_top;
        }
        r->off = off + top;
        if (shift + right > 15) { r->size = rows | 2; r->mod = ROWB - 4; }
        else { r->size = rows | 1; r->mod = ROWB - 2; }
        r++;

        off += back + t->top;
        src = t->src;
        rows = t->rows;
        right = shift + t->right;
        shift <<= 12;
        BLT_WAIT(blt);
        blt->con = (ULONG)(UWORD)(shift | 0x0fca) << 16 | shift;
        /* One word is enough if nothing is shifted past it. The bits shifted in on the
         * left come from the end of the previous row, which is then empty. */
        if (right > 15) {
            blt->alwm = 0;
            blt->cmod = ROWB - 4; blt->bmod = (UWORD)-2; blt->amod = (UWORD)-2; blt->dmod = ROWB - 4;
            rows |= 2;
        } else {
            blt->alwm = 0xffff;
            blt->cmod = ROWB - 2; blt->bmod = 0; blt->amod = 0; blt->dmod = ROWB - 2;
            rows |= 1;
        }
        blt->c = off; blt->d = off;
        blt->a = masks + src;
        blt->b = (ULONG)sheet[b->var] + src;
        blt->size = rows;
    }
    r->size = 0;
}

/* ------------------------------------------------------------ torchlight
 * The light plane is not part of the screens, so drawing doesn't get any slower: whatever
 * moves through the light is lit or dark by itself. The even bitplanes share a modulo, so
 * its lines are as far apart as those of a screen, and seven pictures fit side by side.
 * Six are used: one per screen, for each of the two states the torches flicker between.
 * Only the hero's light and a few small ones move, with one-plane blits. */
static UBYTE *room_light[2];                  /* the torches alone, set = dark, ROWB per line */
static UWORD *mlight_mask[MOVING_LIGHTS];     /* 16 of each, already shifted, set = lit */
static Light light_was[SCREENS * 2][MAX_LIGHTS];             /* what is in each picture ... */
static WORD lights_were[SCREENS * 2];                        /* ... and how many */
#define SLOT(n) (lightbuf + (n) * ROWB)

#define LMASK_WORDS 7
#define LMASK_R 54
static UWORD light_mask[2][2][LMASK_R * 2 * LMASK_WORDS];    /* kind, size */
static const UBYTE light_r[2][2] = { { 54, 49 }, { 31, 27 } };

/* a disc of light around column mx, solid up to 0.4 r and thinning out from there */
static void make_light(UWORD *m, WORD words, WORD r, WORD mx, WORD mid, WORD rows)
{
    static const UBYTE bayer[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
    LONG r2 = r * r, lim[4];
    WORD x, y, i;
    for (y = 0; y < rows; y++, m += words) {
        LONG dy2 = (LONG)(y - mid) * (y - mid);
        for (i = 0; i < 4; i++) lim[i] = r2 - dy2 - ((bayer[y & 3][i] * r2 * 7) >> 7);
        for (x = mx - r; x < mx + r; x++)
            if ((LONG)(x - mx) * (x - mx) < lim[x & 3]) m[x >> 4] |= 0x8000 >> (x & 15);
    }
}

static void init_lights(UBYTE *p)
{
    static UWORD m[108 * 7];
    UWORD *d;
    WORD s, y, i, k;
    lightbuf = frontlight = backlight = p;
    p += (LONG)LIGHT_LINES * LINEB;
    room_light[0] = p; p += PLAY_H * ROWB;
    room_light[1] = p; p += PLAY_H * ROWB;
    d = (UWORD *)p;
    for (i = 0; i < 4; i++)
        make_light(light_mask[i >> 1][i & 1], LMASK_WORDS, light_r[i >> 1][i & 1], 56, LMASK_R, LMASK_R * 2);
    for (k = 0; k < MOVING_LIGHTS; k++) {
        WORD w = mlight[k].w - 1, h = mlight[k].h;
        for (i = 0; i < 108 * 7; i++) m[i] = 0;
        make_light(m, w, mlight[k].r, w * 8, h / 2, h);
        mlight_mask[k] = d;
        for (s = 0; s < 16; s++)
            for (y = 0; y < h; y++) {
                const UWORD *q = m + y * w;
                UWORD last = 0;
                for (i = 0; i <= w; i++) {
                    UWORD v = i < w ? q[i] : 0;
                    *d++ = (UWORD)((((ULONG)last << 16) | v) >> s);
                    last = v;
                }
            }
    }
}

void gfx_lights_clear(void)
{
    ULONG *p = (ULONG *)room_light[0];
    WORD i;
    wait_blit();
    for (i = 0; i < 2 * PLAY_H * ROWB / 4; i++) *p++ = 0xffffffff;
}

void gfx_lights_add(WORD x, WORD y, WORD kind)
{
    static UWORD count;
    WORD phase, row, i, bx = (x >> 3) - LMASK_WORDS, i0 = 0, i1 = LMASK_WORDS;
    count++;                         /* neighbours don't flicker in step */
    while (bx + i0 * 2 < 0) i0++;
    while (bx + i1 * 2 > ROWB) i1--;
    y -= LMASK_R;
    for (phase = 0; phase < 2; phase++) {
        const UWORD *m = light_mask[kind][(count + phase) & 1];
        for (row = y; row < y + LMASK_R * 2; row++, m += LMASK_WORDS)
            if (row >= 0 && row < PLAY_H) {
                UBYTE *d = room_light[phase] + row * ROWB + bx;
                for (i = i0; i < i1; i++) *(UWORD *)(d + i * 2) &= ~m[i];   /* odd addresses are fine on a 68020 */
            }
    }
}

/* put back part of the room's own light */
static void light_restore(WORD slot, WORD w0, WORD w1, WORD y0, WORD y1)
{
    if (w0 < 0) w0 = 0;
    if (w1 > ROWB / 2) w1 = ROWB / 2;
    if (y0 < 0) y0 = 0;
    if (y1 > PLAY_H) y1 = PLAY_H;
    if (w0 >= w1 || y0 >= y1) return;
    wait_blit();
    REG16(BLTCON0) = 0x09f0;
    REG16(BLTCON1) = 0;
    REG16(BLTAFWM) = 0xffff;
    REG16(BLTALWM) = 0xffff;
    REG16(BLTAMOD) = ROWB - (w1 - w0) * 2;
    REG16(BLTDMOD) = LINEB - (w1 - w0) * 2;
    REG32(BLTAPT) = (ULONG)(room_light[slot & 1] + y0 * ROWB + w0 * 2);
    REG32(BLTDPT) = (ULONG)(SLOT(slot) + (LONG)y0 * LINEB + w0 * 2);
    REG16(BLTSIZE) = ((y1 - y0) << 6) | (w1 - w0);
}

void gfx_lights_done(void)
{
    WORD i, y;
    for (i = 0; i < SCREENS * 2; i++) {
        light_restore(i, 0, ROWB / 2, 0, PLAY_H);
        lights_were[i] = 0;
        /* seen below the room for a moment when the screen shakes */
        for (y = 0; y < SHAKE_MAX * ROWB / 4; y++)
            ((ULONG *)(SLOT(i) + (LONG)(PLAY_H + y / (ROWB / 4)) * LINEB))[y % (ROWB / 4)] = 0xffffffff;
    }
}

/* the hero's light replaces what was in its window, the others are added to the picture */
static void light_blit(const Light *l, WORD slot)
{
    WORD k = l->kind, w = mlight[k].w, h = mlight[k].h, x = l->x - (w - 1) * 8;
    WORD w0 = x >> 4, w1 = w0 + w, y0 = l->y - h / 2, y1 = y0 + h;
    const UWORD *m = mlight_mask[k] + (LONG)(x & 15) * (w * h);
    ULONG d;
    if (w0 < 0) { m -= w0; w0 = 0; }
    if (w1 > ROWB / 2) w1 = ROWB / 2;
    if (y0 < 0) { m -= y0 * w; y0 = 0; }
    if (y1 > PLAY_H) y1 = PLAY_H;
    if (w0 >= w1 || y0 >= y1) return;
    d = (ULONG)(SLOT(slot) + (LONG)y0 * LINEB + w0 * 2);
    wait_blit();
    REG16(BLTCON1) = 0;
    REG16(BLTAFWM) = 0xffff;
    REG16(BLTALWM) = 0xffff;
    REG16(BLTAMOD) = (w - (w1 - w0)) * 2;
    if (k == LIGHT_HERO) {
        REG16(BLTCON0) = 0x0d0c;              /* A,B,D : D = B & ~A */
        REG16(BLTBMOD) = ROWB - (w1 - w0) * 2;
        REG32(BLTBPT) = (ULONG)(room_light[slot & 1] + y0 * ROWB + w0 * 2);
    } else {
        REG16(BLTCON0) = 0x0b0a;              /* A,C,D : D = C & ~A */
        REG16(BLTCMOD) = LINEB - (w1 - w0) * 2;
        REG32(BLTCPT) = d;
    }
    REG16(BLTDMOD) = LINEB - (w1 - w0) * 2;
    REG32(BLTAPT) = (ULONG)m;
    REG32(BLTDPT) = d;
    REG16(BLTSIZE) = ((y1 - y0) << 6) | (w1 - w0);
}

void gfx_light(const Light *l, WORD n)
{
    /* the torches change state at uneven intervals, about 6 times a second */
    WORD phase = (0x9d2b64a7UL >> ((frame_count >> 2) & 31)) & 1, slot = cur * 2 + phase, i;
    WORD were = lights_were[slot];
    Light *old = light_was[slot];
    backlight = SLOT(slot);
    if (were != 1 || n != 1 || old->x != l->x || old->y != l->y) {
        for (i = 0; i < were; i++) {
            WORD r = mlight[old[i].kind].r;
            if (i == 0) {     /* drawing the hero's light wipes the old one, unless they have gone far */
                WORD w0 = (l->x - 56) >> 4, dy = old->y - l->y;
                if (old->x - r >= w0 * 16 && old->x + r <= (w0 + 8) * 16 && dy >= r - 54 && dy <= 54 - r) continue;
            }
            light_restore(slot, (old[i].x - r) >> 4, ((old[i].x + r) >> 4) + 1, old[i].y - r, old[i].y + r);
        }
        for (i = 0; i < n; i++) { light_blit(&l[i], slot); old[i] = l[i]; }
        lights_were[slot] = n;
    }
}

/* ------------------------------------------------------------ area blits */
void gfx_copy_area(UBYTE *src, UBYTE *dst, WORD y0, WORD h)
{
    while (h > 0) {
        WORD n = h > 128 ? 128 : h;          /* 1024 rows at most per blit */
        ULONG off = (ULONG)y0 * LINEB;
        wait_blit();
        REG16(BLTCON0) = 0x09f0;
        REG16(BLTCON1) = 0;
        REG16(BLTAFWM) = 0xffff;
        REG16(BLTALWM) = 0xffff;
        REG16(BLTAMOD) = 0;
        REG16(BLTDMOD) = 0;
        REG32(BLTAPT) = (ULONG)(src + off);
        REG32(BLTDPT) = (ULONG)(dst + off);
        REG16(BLTSIZE) = (((n * PLANES) & 1023) << 6) | (ROWB / 2);
        y0 += n;
        h -= n;
    }
    wait_blit();
}

void gfx_show_bg(WORD y0, WORD h)
{
    WORD i;
    for (i = 0; i < SCREENS; i++) gfx_copy_area(bgbuf, screens[i], y0, h);
}

void gfx_clear_area(UBYTE *dst, WORD y0, WORD h)
{
    while (h > 0) {
        WORD n = h > 128 ? 128 : h;
        wait_blit();
        REG16(BLTCON0) = 0x0100;
        REG16(BLTCON1) = 0;
        REG16(BLTDMOD) = 0;
        REG32(BLTDPT) = (ULONG)(dst + (ULONG)y0 * LINEB);
        REG16(BLTSIZE) = (((n * PLANES) & 1023) << 6) | (ROWB / 2);
        y0 += n;
        h -= n;
    }
    wait_blit();
}

/* ------------------------------------------------------------ CPU drawing */
/* solid rectangle via blitter: per plane, D = A(mask) ? value : C */
void gfx_rect(UBYTE *buf, WORD x, WORD y, WORD w, WORD h, UWORD col)
{
    WORD w0, w1, words, p;
    UWORD fwm, lwm;
    UBYTE *base;
    if (w <= 0 || h <= 0) return;
    w0 = x >> 4;
    w1 = (x + w - 1) >> 4;
    words = w1 - w0 + 1;
    fwm = 0xffff >> (x & 15);
    lwm = 0xffff << (15 - ((x + w - 1) & 15));
    base = buf + (ULONG)y * LINEB + w0 * 2;
    for (p = 0; p < PLANES; p++) {
        wait_blit();
        REG16(BLTCON0) = 0x0300 | ((col & (1 << p)) ? 0xfa : 0x0a);   /* C,D: A|C or !A&C */
        REG16(BLTCON1) = 0;
        REG16(BLTAFWM) = fwm;
        REG16(BLTALWM) = lwm;
        REG16(BLTADAT) = 0xffff;
        REG16(BLTCMOD) = LINEB - words * 2;
        REG16(BLTDMOD) = LINEB - words * 2;
        REG32(BLTCPT) = (ULONG)(base + p * ROWB);
        REG32(BLTDPT) = (ULONG)(base + p * ROWB);
        REG16(BLTSIZE) = (h << 6) | words;
    }
    wait_blit();
}

/* text: x must be a multiple of 8. bg < 0 = transparent */
void gfx_text(UBYTE *buf, WORD x, WORD y, const char *s, UWORD fg, WORD bg)
{
    UBYTE *base = buf + (ULONG)y * LINEB + (x >> 3);
    WORD room = ROWB - (x >> 3);
    wait_blit();
    for (; *s && room > 0; s++, room--, base++) {
        UBYTE ch = (UBYTE)*s;
        const UBYTE *g;
        UWORD p;
        if (ch >= 'a' && ch <= 'z') ch -= 32;
        if (ch < 32 || ch > 127) ch = '?';
        g = font8 + (ch - 32) * 8;
        for (p = 0; p < PLANES; p++) {
            UBYTE *d = base + p * ROWB;
            const UBYTE *q = g;
            BOOL f = (fg >> p) & 1;
            WORD r;
            if (bg >= 0) {
                UBYTE b = (bg >> p) & 1 ? 0xff : 0;
                for (r = 8; r; r--, d += LINEB) { UBYTE m = *q++; *d = (UBYTE)((b & ~m) | (f ? m : 0)); }
            } else if (f)
                for (r = 8; r; r--, d += LINEB) *d |= *q++;
            else
                for (r = 8; r; r--, d += LINEB) *d &= (UBYTE)~*q++;
        }
    }
}

/* copy an area from the first screen to the others, which show the same thing there */
static void share(WORD x, WORD y, WORD w, WORD h)
{
    WORD w0, words, i;
    if (x < 0) { w += x; x = 0; }
    if (x + w > SCR_W) w = SCR_W - x;
    if (w <= 0) return;
    w0 = x >> 4;
    words = ((x + w - 1) >> 4) - w0 + 1;
    while (h > 0) {
        WORD n = MIN(h, 128);                /* 1024 rows at most per blit */
        ULONG off = (ULONG)y * LINEB + w0 * 2;
        for (i = 1; i < SCREENS; i++) {
            wait_blit();
            REG16(BLTCON0) = 0x09f0;
            REG16(BLTCON1) = 0;
            REG16(BLTAFWM) = 0xffff;
            REG16(BLTALWM) = 0xffff;
            REG16(BLTAMOD) = ROWB - words * 2;
            REG16(BLTDMOD) = ROWB - words * 2;
            REG32(BLTAPT) = (ULONG)(screens[0] + off);
            REG32(BLTDPT) = (ULONG)(screens[i] + off);
            REG16(BLTSIZE) = ((n * PLANES) << 6) | words;
        }
        y += n;
        h -= n;
    }
}

void gfx_text_all(WORD x, WORD y, const char *s, UWORD fg, WORD bg)
{
    gfx_text(screens[0], x, y, s, fg, bg);
    share(x, y, str_len(s) * 8, 8);
}

void gfx_rect_all(WORD x, WORD y, WORD w, WORD h, UWORD col)
{
    gfx_rect(screens[0], x, y, w, h, col);
    share(x, y, w, h);
}

/* copy one 16x16 cell (x multiple of 16) from background to all screens */
void gfx_copy_cell(WORD x, WORD y)
{
    UWORD s;
    ULONG off = (ULONG)y * LINEB + (x >> 3);
    for (s = 0; s < SCREENS; s++) {
        wait_blit();
        REG16(BLTCON0) = 0x09f0;
        REG16(BLTCON1) = 0;
        REG16(BLTAFWM) = 0xffff;
        REG16(BLTALWM) = 0xffff;
        REG16(BLTAMOD) = ROWB - 2;
        REG16(BLTDMOD) = ROWB - 2;
        REG32(BLTAPT) = (ULONG)(bgbuf + off);
        REG32(BLTDPT) = (ULONG)(screens[s] + off);
        REG16(BLTSIZE) = ((16 * PLANES) << 6) | 1;
    }
}

void gfx_stamp_both(WORD x, WORD y, UWORD tile, UWORD variant)
{
    WORD i;
    for (i = 0; i < SCREENS; i++) gfx_stamp(screens[i], x, y, tile, variant);
    wait_blit();
}

/* double size text, x multiple of 8, into all screens (transparent bg) */
void gfx_text2x_all(WORD x, WORD y, const char *s, UWORD col)
{
    WORD scr;
    wait_blit();
    for (scr = 0; scr < SCREENS; scr++) {
        const char *q = s;
        WORD cx = x;
        while (*q && cx <= SCR_W - 16) {
            UBYTE ch = (UBYTE)*q++;
            const UBYTE *g;
            WORD r, p, b;
            if (ch >= 'a' && ch <= 'z') ch -= 32;
            if (ch < 32 || ch > 127) ch = '?';
            g = font8 + (ch - 32) * 8;
            for (r = 0; r < 16; r++) {
                UBYTE bits = g[r >> 1];
                UWORD w = 0;
                UBYTE *d = screens[scr] + (ULONG)(y + r) * LINEB + (cx >> 3);
                for (b = 0; b < 8; b++)
                    if (bits & (0x80 >> b)) w |= 0xc000 >> (b * 2);
                for (p = 0; p < PLANES; p++) {
                    UBYTE hi = (UBYTE)(w >> 8), lo = (UBYTE)w;
                    if (col & (1 << p)) { d[p * ROWB] |= hi; d[p * ROWB + 1] |= lo; }
                    else { d[p * ROWB] &= ~hi; d[p * ROWB + 1] &= ~lo; }
                }
            }
            cx += 16;
        }
    }
}

/* ------------------------------------------------------------ strings */
char *fmt_int(char *dst, LONG v)
{
    char tmp[12];
    WORD n = 0;
    char *d = dst;
    if (v < 0) { *d++ = '-'; v = -v; }
    do { tmp[n++] = (char)('0' + v % 10); v /= 10; } while (v);
    while (n) *d++ = tmp[--n];
    *d = 0;
    return d;
}

WORD str_len(const char *s)
{
    WORD n = 0;
    while (*s++) n++;
    return n;
}
