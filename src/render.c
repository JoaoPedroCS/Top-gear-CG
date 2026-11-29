/* Smaller code: the 32 KiB program RAM is the tightest budget of this game */
#pragma GCC optimize ("no-tree-loop-im", "no-move-loop-invariants", "no-caller-saves", "no-tree-pre", "no-tree-forwprop")
#include "game.h"
#include "track.h"
#include "track_maps.h"
#include "console.h"
#include "generated_assets.h"
#include "atlas.h"      /* small sprites packed into atlases (scripts/gen_atlas.py) */

/* Double buffering in SDRAM (320x180 = 0xE100 words per framebuffer) */
static const uint32_t FB_ADDR[2] = { 0x00A080u, 0x018180u };

/*
 * Perspective tables (see PROJ_K in game.h). ROW_Z[r] = PROJ_K / r is the world
 * distance shown on screen row (horizon + r). Filled once at start-up so the
 * per-frame loop never divides (the DRV32 has no hardware divider).
 */
#define MAX_ROWS   120
#define RBOT       (179 - BASE_HORIZON)
#define ROW_MIN    3        /* rows closer to the horizon than this are plain grass */
#define PROP_FAR   1150     /* draw distance for roadside props (world units) */
#define RIVAL_FAR  1700     /* draw distance for rival cars (world units) */
#define CAR_WORLD_W  55     /* car width in world units (48 px at the player's row) */
#define TREE_WORLD_W 40
#define SIGN_WORLD_W 34
#define GRASS_BLOCK_MAX 4  /* keep PPU buffers small (timing model charges stale lengths) */

/*
 * Per-row road data of the current frame, indexed by r = screen row below the
 * horizon (one row = one road line, so y = horizon + r and the half width is
 * r * 9 / 8: nothing else needs to be stored).
 */
static uint16_t ROW_Z[MAX_ROWS + 1];
static int16_t  ROW_CX[RBOT + 1];       /* road centre X */
static uint8_t  ROW_FL[RBOT + 1];       /* FL_* bits */
static uint8_t  ROW_Y[RBOT + 1];        /* projected screen Y of slice r */
static uint8_t  ROW_H[RBOT + 1];        /* visible height to draw (0 = occluded behind crest) */
static uint8_t  ROW_CLIP[RBOT + 1];     /* crest occlusion ceiling Y for props/rivals at slice r */
#define FL_STRIPE      1u               /* dark stripe phase */
#define FL_START       2u               /* start/finish line */
#define FL_PIT         4u               /* pit lane beside the road */
#define FL_PIT_SHIFT   4                /* bits 4..6: pit ramp 1..4 (5 = ramp 4 + wall); start bit 4 = checker */
#define FL_CHECK_START (1u << FL_PIT_SHIFT)
static uint8_t  g_tables_ready = 0;

/* Row whose distance best matches dz (binary search on the decreasing ROW_Z
   table: ~7 steps instead of a software division). Returns 0 if too far. */
static int32_t row_for_dz(int32_t dz) {
    if (dz > (int32_t)ROW_Z[ROW_MIN]) return 0;
    int32_t lo = ROW_MIN, hi = MAX_ROWS;      /* ROW_Z[lo] >= dz */
    if (dz <= (int32_t)ROW_Z[hi]) return hi;
    while (hi - lo > 1) {
        int32_t mid = (lo + hi) >> 1;
        if ((int32_t)ROW_Z[mid] >= dz) lo = mid; else hi = mid;
    }
    return lo;
}

static void build_tables(void) {
    ROW_Z[0] = 0xFFFFu;
    for (int r = 1; r <= MAX_ROWS; r++) {
        ROW_Z[r] = (uint16_t)(PROJ_K / r);
    }
    g_tables_ready = 1;
}

typedef struct {
    uint32_t ap;   /* bits 0..19: addr - 0x100000; bits 20..31: addr - palette_addr */
    uint16_t n;    /* w * h, precomputed */
    uint8_t  w;
    uint8_t  h;
} Sprite;

#define SP_ADDR(s) (0x100000u + ((s)->ap & 0xFFFFFu))
#define SP_PAL(s)  (SP_ADDR(s) - ((s)->ap >> 20))
#define SPR(NAME) { ((uint32_t)(NAME##_ADDR) - 0x100000u) | \
                    (((uint32_t)(NAME##_ADDR) - (uint32_t)(NAME##_PALETTE_ADDR)) << 20), \
                    (uint16_t)(NAME##_WIDTH * NAME##_HEIGHT), NAME##_WIDTH, NAME##_HEIGHT }

/*
 * Car sprite pose indices:
 *   0 = STRAIGHT, 1 = LEFT_1, 2 = RIGHT_1, 3 = LEFT_2, 4 = RIGHT_2,
 *   5 = SIDE (MID and FAR live only in CAR_TIER)
 *
 * NOTE: The original PNGs named R1/R2 show the left flank (car turning LEFT)
 * and L1/L2 show the right flank (car turning RIGHT). Mapping them cleanly
 * here fixes the inverted steering visual bug for all 4 cars.
 */
enum {
    POSE_STRAIGHT = 0,
    POSE_LEFT_1   = 1,
    POSE_RIGHT_1  = 2,
    POSE_LEFT_2   = 3,
    POSE_RIGHT_2  = 4
};
#define TIER_FAR 4

/* Turn atlas base (L1, R1, L2, R2 stacked at stride s->n / 4) and title side view */
static const Sprite CAR_TURN[NUM_CARS] = {
    SPR(CAR_RED_L1), SPR(CAR_WHITE_L1), SPR(CAR_PURPLE_L1), SPR(CAR_BLUE_L1)
};
static const Sprite CAR_SIDE[NUM_CARS] = {
    SPR(CAR_RED_SIDE), SPR(CAR_WHITE_SIDE), SPR(CAR_PURPLE_SIDE), SPR(CAR_BLUE_SIDE)
};
_Static_assert(CAR_RED_R1_ADDR == CAR_RED_L1_ADDR + (CAR_RED_L1_WIDTH * CAR_RED_L1_HEIGHT) / 4 &&
               CAR_RED_L2_ADDR == CAR_RED_L1_ADDR + 2 * (CAR_RED_L1_WIDTH * CAR_RED_L1_HEIGHT) / 4 &&
               CAR_RED_R2_ADDR == CAR_RED_L1_ADDR + 3 * (CAR_RED_L1_WIDTH * CAR_RED_L1_HEIGHT) / 4 &&
               CAR_BLUE_R2_ADDR == CAR_BLUE_L1_ADDR + 3 * (CAR_BLUE_L1_WIDTH * CAR_BLUE_L1_HEIGHT) / 4,
               "car turn atlas layout");

/* Rival size ladder (pre-scaled PNGs, widest first) for smooth distance scaling */
#define NUM_CAR_TIERS 8
static const Sprite CAR_TIER[NUM_CARS][NUM_CAR_TIERS] = {
    { SPR(CAR_RED_S), SPR(CAR_RED_W41), SPR(CAR_RED_MID), SPR(CAR_RED_W28),
      SPR(CAR_RED_FAR), SPR(CAR_RED_W15), SPR(CAR_RED_W11), SPR(CAR_RED_W7) },
    { SPR(CAR_WHITE_S), SPR(CAR_WHITE_W41), SPR(CAR_WHITE_MID), SPR(CAR_WHITE_W28),
      SPR(CAR_WHITE_FAR), SPR(CAR_WHITE_W15), SPR(CAR_WHITE_W11), SPR(CAR_WHITE_W7) },
    { SPR(CAR_PURPLE_S), SPR(CAR_PURPLE_W41), SPR(CAR_PURPLE_MID), SPR(CAR_PURPLE_W28),
      SPR(CAR_PURPLE_FAR), SPR(CAR_PURPLE_W15), SPR(CAR_PURPLE_W11), SPR(CAR_PURPLE_W7) },
    { SPR(CAR_BLUE_S), SPR(CAR_BLUE_W41), SPR(CAR_BLUE_MID), SPR(CAR_BLUE_W28),
      SPR(CAR_BLUE_FAR), SPR(CAR_BLUE_W15), SPR(CAR_BLUE_W11), SPR(CAR_BLUE_W7) }
};

#define NUM_TREE_TIERS 5
static Sprite TREE_TIER[NUM_TREE_TIERS] = {     /* moved to the track's country */
    SPR(TREE_NEAR), SPR(TREE_W20), SPR(TREE_FAR), SPR(TREE_W10), SPR(TREE_W6)
};

#define NUM_SIGN_TIERS 4
static const Sprite SIGN_TIER[NUM_SIGN_TIERS] = {
    SPR(SIGN_NEAR), SPR(SIGN_W17), SPR(SIGN_FAR), SPR(SIGN_W8)
};

/* Visible width of each tier (Sprite.w is the padded atlas width) */
static const uint8_t CAR_TIER_W[NUM_CAR_TIERS]   = { 48, 41, 34, 28, 20, 15, 11, 7 };

/* Pick the widest tier that is not wider than the projected width (+1 px slack) */
static const Sprite *pick_tier(const Sprite *tiers, const uint8_t *widths, int n, int32_t want_w) {
    for (int i = 0; i < n - 1; i++) {
        if ((int32_t)widths[i] <= want_w + 1) return &tiers[i];
    }
    return &tiers[n - 1];
}

/* Visible width of the player poses (indices POSE_STRAIGHT..POSE_RIGHT_2) */
#define POSE_W(C) { CAR_##C##_S_WIDTH, CAR_##C##_R1_VIS_WIDTH, CAR_##C##_L1_VIS_WIDTH, \
                    CAR_##C##_R2_VIS_WIDTH, CAR_##C##_L2_VIS_WIDTH }
static const uint8_t CAR_POSE_W[NUM_CARS][5] = {
    POSE_W(RED), POSE_W(WHITE), POSE_W(PURPLE), POSE_W(BLUE)
};

/*
 * Per-country art is stored as identical blocks, in track order, one after the
 * other in assets/manifest.json: an address is the first block + n * stride, so
 * no tables are needed. Adding the stride to Sprite.ap moves pixels and palette
 * together. The asserts catch a manifest that no longer follows this layout.
 */
#define HZ_STRIDE    (HZ_USA_1_ADDR - HZ_USA_0_ADDR)
#define THEME_STRIDE (ROADLINE_LIGHT_BRA_ADDR - ROADLINE_LIGHT_ADDR)
#define TREE_STRIDE  (TREE_NEAR_BRA_ADDR - TREE_NEAR_ADDR)
_Static_assert(HZ_ITA_7_ADDR == HZ_USA_0_ADDR + 31 * HZ_STRIDE, "horizon layout");
_Static_assert(ROADLINE_LIGHT_ITA_ADDR == ROADLINE_LIGHT_ADDR + 3 * THEME_STRIDE &&
               GRASS_FOG_ITA_ADDR == GRASS_FOG_ADDR + 3 * THEME_STRIDE &&
               GRASS_DARK_JPN_ADDR == GRASS_DARK_ADDR + 2 * THEME_STRIDE &&
               ROADLINE_DARK_BRA_ADDR == ROADLINE_DARK_ADDR + THEME_STRIDE, "theme layout");
_Static_assert(TREE_NEAR_ITA_ADDR == TREE_NEAR_ADDR + 3 * TREE_STRIDE &&
               TREE_W6_ITA_ADDR == TREE_W6_ADDR + 3 * TREE_STRIDE, "tree layout");

static const Sprite HZ_FIRST = SPR(HZ_USA_0);

/*
 * Members of one atlas are equally spaced and SHARE the atlas palette: moving
 * `step` words must also grow the pixel-to-palette distance (bits 20..31).
 */
#define SUB_SPR(NAME, W, H) { ((uint32_t)(NAME##_ADDR) - 0x100000u) | \
                              (((uint32_t)(NAME##_ADDR) - (uint32_t)(NAME##_PALETTE_ADDR)) << 20), \
                              (uint16_t)((W) * (H)), (W), (H) }
#define SPEEDO_STRIDE (HUD_SPEEDO_1_ADDR - HUD_SPEEDO_0_ADDR)
enum {
    HS_DIG = 0, HS_BIGDIG, HS_LBL, HS_MAP, HS_FLAG, HS_BUBBLE,
    HS_SPEEDO, HS_GEAR, HS_FUEL, HS_DOT, HS_ACC4, HS_ACC9,
    HS_SMOKE, HS_NITRO
};
static const Sprite HUD_SPR[] = {
    SPR(DIG_0),
    SPR(BIGDIG_0),
    SPR(LBL_KMH),
    SPR(MAP_USA),
    SPR(FLAG_USA),
    SPR(BUBBLE_GO),
    SUB_SPR(HUD_SPEEDO_0, 64, 15),
    SUB_SPR(HUD_GEARS,    64, 10),
    SUB_SPR(HUD_FUEL,     64,  9),
    SUB_SPR(HUD_DOTS,      8,  5),
    SUB_SPR(FONT_ACCENTS,  8,  4),
    SUB_SPR(FONT_ACCENTS,  8,  9),
    SPR(SMOKE_1),
    SPR(NITRO_1),
};
_Static_assert(DIG_9_ADDR == DIG_0_ADDR + 9 * (DIG_1_ADDR - DIG_0_ADDR) &&
               BIGDIG_9_ADDR == BIGDIG_0_ADDR + 9 * (BIGDIG_1_ADDR - BIGDIG_0_ADDR) &&
               MAP_ITA_ADDR == MAP_USA_ADDR + 3 * (MAP_BRA_ADDR - MAP_USA_ADDR) &&
               FLAG_ITA_ADDR == FLAG_USA_ADDR + 3 * (FLAG_BRA_ADDR - FLAG_USA_ADDR) &&
               BUBBLE_FASTER_ADDR == BUBBLE_GO_ADDR + 3 * (BUBBLE_WAY_ADDR - BUBBLE_GO_ADDR) &&
               FLAG_BRA_HEIGHT == FLAG_USA_HEIGHT && BUBBLE_WAY_HEIGHT == BUBBLE_GO_HEIGHT &&
               LBL_LAP_HEIGHT == LBL_KMH_HEIGHT && LBL_POS_HEIGHT == LBL_KMH_HEIGHT &&
               LBL_NITRO_HEIGHT == LBL_KMH_HEIGHT &&
               HUD_SPEEDO_0_WIDTH == 64u && HUD_SPEEDO_0_HEIGHT == 120u &&
               HUD_SPEEDO_1_WIDTH == 64u && HUD_SPEEDO_1_HEIGHT == 120u &&
               (HUD_SPEEDO_1_ADDR - HUD_SPEEDO_1_PALETTE_ADDR) ==
               (HUD_SPEEDO_0_ADDR - HUD_SPEEDO_0_PALETTE_ADDR),
               "atlas layout");

/* PPU state caches and active framebuffer for the current frame */
static uint32_t g_fb;
static uint32_t g_last_pal = 0xFFFFFFFFu;
static uint32_t g_last_buf_addr = 0xFFFFFFFFu;
static uint32_t g_last_buf_len  = 0u;

uint32_t hw_read_buttons(void) {
    return get_ps2_controller_state();
}

uint32_t hw_read_time_cs(void) {
    return get_time();
}

void hw_present_frame(uint32_t fb) {
    ppu_finished_all_operations();
    set_frame_buffer(fb, 0);
}

uint32_t render_fb_addr(uint32_t frame_idx) {
    return FB_ADDR[frame_idx & 1u];
}

/*
 * Clears the framebuffer to the sky colour of a track (same PPU command as
 * set_backgound() in console.h, which stays untouched). Passing the colour
 * directly keeps the SDK's 248-byte nes_palette() table out of the program.
 * The native Linux shim has no PPU, so it still goes through the NES index.
 */
#define MENU_SKY 2u     /* menus use the night blue of the Japan track */
static void fill_sky(uint32_t fb, uint32_t track) {
#ifdef __riscv
    static const uint32_t SKY_RGB[NUM_TRACKS] = {     /* TRACK_SKY in track.c */
        0xFF3CBCFCu, 0xFF0078F8u, 0xFF0000BCu, 0xFF6888FCu
    };
    uint32_t rs1 = UINT32_C(0x30000000) | (fb << 7);
    uint32_t rs2 = SKY_RGB[track & 3u];
    asm volatile (".insn r 0x2B, 0x0, 0x00, x0, %0, %1" : : "r"(rs1), "r"(rs2) : "memory");
#else
    set_backgound(fb, track_sky_color((uint8_t)track));
#endif
}

static void ppu_set_pal(uint32_t pal_addr) {
    if (g_last_pal != pal_addr) {
        load_pallet_from_sdram(pal_addr);
        g_last_pal = pal_addr;
    }
}

static void ppu_load_buf(uint32_t addr, uint32_t n_pixels) {
    if (g_last_buf_addr != addr || g_last_buf_len != n_pixels) {
        copy_sprite_from_sdram_to_buffer(addr, n_pixels, 0);
        g_last_buf_addr = addr;
        g_last_buf_len  = n_pixels;
    }
}

static __attribute__((noinline))
void draw_sprite(const Sprite *s, int32_t x, int32_t y) {
    if (x >= 320 || y >= 180 || x + (int32_t)s->w <= 0 || y + (int32_t)s->h <= 0) return;
    ppu_set_pal(SP_PAL(s));
    ppu_load_buf(SP_ADDR(s), s->n);
    render_sprite(NO_COLLISION, g_fb, s->w, s->h, x, y, 0, 0);
}

static __attribute__((noinline))
void draw_member(const Sprite *first, uint32_t offset, int32_t x, int32_t y) {
    Sprite s = *first;
    s.ap += offset;
    draw_sprite(&s, x, y);
}

/* Shared-palette atlas member at `word_off` words past `HUD_SPR[id]` */
static __attribute__((noinline))
void draw_atlas(uint32_t id, uint32_t word_off, int32_t x, int32_t y) {
    draw_member(&HUD_SPR[id], word_off + (word_off << 20), x, y);
}

static void draw_sprite_clipped(const Sprite *s, int32_t x, int32_t y,
                                int32_t clip_y, uint32_t flip_x) {
    int32_t h = (int32_t)s->h;
    if (y >= clip_y) return;
    if (y + h > clip_y) h = clip_y - y;
    if (h <= 0 || x >= 320 || y >= 180 || x + (int32_t)s->w <= 0 || y + h <= 0) return;
    ppu_set_pal(SP_PAL(s));
    uint32_t n = (h == (int32_t)s->h) ? (uint32_t)s->n : (uint32_t)mul_small((int32_t)s->w, (uint32_t)h);
    ppu_load_buf(SP_ADDR(s), n);
    render_sprite(NO_COLLISION, g_fb, s->w, (uint32_t)h, x, y, flip_x, 0);
}

static void draw_solid(uint32_t addr, uint32_t pal,
                       int32_t x, int32_t y, int32_t w, int32_t h) {
    if (y < 0) { h += y; y = 0; }
    if (y + h > 180) h = 180 - y;
    if (x < 0) { w += x; x = 0; }
    if (x + w > 320) w = 320 - x;
    if (w <= 0 || h <= 0) return;

    ppu_set_pal(pal);
    uint32_t fb = g_fb;
    while (w > 0) {
        int32_t chunk = (w > 127) ? 127 : w;
        ppu_load_buf(addr, (uint32_t)mul_small(chunk, (uint32_t)h));
        render_sprite(NO_COLLISION, fb, (uint32_t)chunk, (uint32_t)h, x, y, 0, 0);
        x += chunk;
        w -= chunk;
    }
}

static void fill_rows(uint32_t addr, uint32_t pal,
                      int32_t x, int32_t y, int32_t w, int32_t h) {
    while (h > 0) {
        int32_t ch = (h > 4) ? 4 : h;
        draw_solid(addr, pal, x, y, w, ch);
        y += ch;
        h -= ch;
    }
}

static __attribute__((noinline))
void draw_red(int32_t x, int32_t y, int32_t w, int32_t h) {
    draw_solid(BAR_RED_ADDR, BAR_RED_PALETTE_ADDR, x, y, w, h);
}

static __attribute__((noinline))
void draw_green(int32_t x, int32_t y, int32_t w, int32_t h) {
    draw_solid(BAR_GREEN_ADDR, BAR_GREEN_PALETTE_ADDR, x, y, w, h);
}

static void draw_panel(int32_t x, int32_t y, int32_t w, int32_t h) {
    while (h > 0) {
        int32_t ch = (h > 22) ? 22 : h;
        draw_solid(HUD_PANEL_ADDR, HUD_PANEL_PALETTE_ADDR, x, y, w, ch);
        y += ch;
        h -= ch;
    }
}

static __attribute__((noinline))
void draw_digit(uint32_t d, int32_t x, int32_t y) {
    draw_atlas(HS_DIG, d * (DIG_1_ADDR - DIG_0_ADDR), x, y);
}

static __attribute__((noinline))
void draw_big_digit(uint32_t d, int32_t x, int32_t y) {
    draw_atlas(HS_BIGDIG, d * (BIGDIG_1_ADDR - BIGDIG_0_ADDR), x, y);
}

static void draw_number(int32_t val, int32_t x, int32_t y, int digits) {
    if (val < 0) val = 0;
    int32_t buf[5];
    for (int i = digits - 1; i >= 0; i--) {
        buf[i] = val % 10;
        val /= 10;
    }
    for (int i = 0; i < digits; i++) {
        draw_digit((uint32_t)buf[i], x + i * 7, y);
    }
}

/* Original A-Z font (two 8x126 sheets, 14 glyphs each). Draws upper-case text,
   '.', '!' and spaces; used by menus and overlays. 7 px advance, like digits.
   Accents are written before their letter: '\'' acute, '~' tilde, '^' circumflex. */
#define FONT_ADV 7
static void draw_text(const char *txt, int32_t x, int32_t y) {
    for (; *txt; txt++, x += FONT_ADV) {
        char c = *txt;
        int32_t idx;
        if (c >= 'A' && c <= 'Z')      idx = c - 'A';
        else if (c >= '0' && c <= '9') { draw_digit((uint32_t)(c - '0'), x, y); continue; }
        else if (c == '.')             idx = 26;
        else if (c == '!')             idx = 27;
        else {
            if (c == '\'' || c == '~' || c == '^') {
                /* 8x4 mark above the next letter; no advance */
                uint32_t off = (c == '\'') ? 0u : (c == '~') ? 8u : 16u;
                draw_atlas(HS_ACC4, off, x, y - 2);
                x -= FONT_ADV;
            }
            continue;
        }
        uint32_t base = FONT_A_ADDR, pal = FONT_A_PALETTE_ADDR;
        if (idx >= 14) { idx -= 14; base = FONT_B_ADDR; pal = FONT_B_PALETTE_ADDR; }
        /* each glyph is 8x9 = 72 px = 18 SDRAM words */
        uint32_t off = (uint32_t)((idx << 4) + (idx << 1));
        Sprite gl = { (base + off - 0x100000u) | ((base + off - pal) << 20), 72, 8, 9 };
        draw_sprite(&gl, x, y);
    }
}

static void render_fps(int32_t x, int32_t y) {
    draw_panel(x, y, 22, 13);
    draw_number((int32_t)g.fps, x + 4, y + 2, 2);
    if (g.fps >= 25) {
        draw_green(x + 2, y + 11, 18, 2);
    } else {
        draw_red(x + 2, y + 11, 18, 2);
    }
}

static const char *const CAR_NAMES[NUM_CARS] = { "CANIBAL", "CASCAVEL", "NAVALHA", "DONINHA" };
static const char *const TRACK_NAMES[NUM_TRACKS] = { "EUA", "BRASIL", "JAP~AO", "IT'ALIA" };

/* ===== Title screen ===== */
static void render_title(void) {
    fill_sky(g_fb, MENU_SKY);

    static const Sprite s_logo_l = SPR(LOGO_LEFT);
    static const Sprite s_logo_r = SPR(LOGO_RIGHT);
    draw_sprite(&s_logo_l, 58, 4);
    draw_sprite(&s_logo_r, 160, 4);

    /* Selected car side view (centered above stats, shared wheel baseline) */
    const Sprite *car_spr = &CAR_SIDE[g.sel_car];
    draw_sprite(car_spr, 69 - ((int32_t)car_spr->w >> 1), 127 - (int32_t)car_spr->h);

    /* Selected car stat bars (Speed / Accel / Grip / Fuel Economy) */
    const CarSpec *sp = &CAR_SPECS[g.sel_car];
    int32_t stats[4] = {
        ((sp->max_speed - 420) * 37) >> 6,
        (sp->accel - 5) * 9,
        (sp->grip  - 6) * 9,
        (8 - sp->fuel_burn) * 12
    };
    static const char *const STAT_NAMES[4] = { "VELOC", "ACEL.", "ADER.", "COMB." };

    draw_panel(14, 128, 110, 38);
    for (int i = 0; i < 4; i++) {
        int32_t w = stats[i];
        if (w < 0)  w = 0;
        if (w > 60) w = 60;
        int32_t y = 129 + i * 9;
        draw_text(STAT_NAMES[i], 18, y);
        draw_solid(ROAD_DARK_ADDR, ROAD_DARK_PALETTE_ADDR, 58, y + 3, 60, 3);
        draw_green(58, y + 3, w,  3);
    }

    /* Race setup: one row per option, the selected one is marked */
    draw_panel(132, 97, 174, 69);
    static const char *const MENU_NAMES[MENU_ROWS] = { "CARRO", "PISTA", "VOLTAS", "RIVAIS", "FREIO" };
    for (int i = 0; i < MENU_ROWS; i++) {
        int32_t y = 103 + i * 12;
        if (i == g.menu_row)
            draw_red(136, y + 2, 4, 5);
        draw_text(MENU_NAMES[i], 144, y);
    }
    draw_text(CAR_NAMES[g.sel_car], 200, 103);
    draw_atlas(HS_FLAG, g.sel_track * (FLAG_BRA_ADDR - FLAG_USA_ADDR), 200, 115);
    draw_text(TRACK_NAMES[g.sel_track], 224, 115);
    draw_digit(g.total_laps, 200, 127);
    draw_digit(g.num_rivals, 200, 139);
    draw_text(g.assist ? "AUTO" : "MANUAL", 200, 151);

    /* Blinking START prompt */
    if ((g.frame & 31u) < 22u) {
        draw_text("APERTE X PARA CORRER", 90, 169);
    }

    render_fps(294, 4);
}

/* ===== Horizon skyline ===== */
/* Palette/pixel offset of the current country's terrain; also moves the trees */
static uint32_t g_theme;

static void select_country(uint32_t track) {
    static uint32_t tree_off;
    g_theme = track * THEME_STRIDE;
    uint32_t want = track * TREE_STRIDE;
    for (int i = 0; i < NUM_TREE_TIERS; i++) TREE_TIER[i].ap += want - tree_off;
    tree_off = want;
}

static void render_horizon(int32_t hy) {
    int32_t hoff = g.horizon_fp >> 4;
    int32_t start_x = -(hoff % 126);
    int32_t tile = (hoff / 126) & 7;
    uint32_t fb = g_fb;
    for (int i = 0; i < 4; i++) {
        int32_t tx = start_x + i * 126;
        if (tx >= 320) break;
        uint32_t n = (uint32_t)((g.sel_track << 3) + ((tile + i) & 7));
        Sprite s = HZ_FIRST;
        s.ap += n * HZ_STRIDE;
        ppu_set_pal(SP_PAL(&s));
        uint32_t addr = SP_ADDR(&s);
        /* 4-row strips (504 px = 126 words): keeps PPU spriteLength <= 504 before grass */
        for (int32_t sy = 0; sy < 32; sy += 4, addr += 126u) {
            ppu_load_buf(addr, 504u);
            render_sprite(NO_COLLISION, fb, 126u, 4u, tx, hy - 32 + sy, 0, 0);
        }
    }
}

/* ===== Race HUD (Top Gear 2 style, directly over sky & scenery) ===== */
#define HUD_MAP_X 259
#define HUD_MAP_Y 15

static __attribute__((noinline))
void draw_map_dot(int32_t z_fp, uint32_t dot_idx) {
    int32_t u = z_fp >> 4;
    if (u < 0) u = 0;
    while (u >= TRACK_LEN_UNITS) u -= TRACK_LEN_UNITS;
    int32_t t = (u * 1747) >> 16;          /* 0..255 along the closed loop */
    int32_t i0 = (t >> 4) & (MAP_PTS - 1);
    int32_t i1 = (i0 + 1) & (MAP_PTS - 1);
    int32_t frac = t & 15;
    const uint8_t (*pts)[2] = TRACK_MAP_XY[g.sel_track];
    int32_t mx = HUD_MAP_X + pts[i0][0] + (((int32_t)(pts[i1][0] - pts[i0][0]) * frac) >> 4);
    int32_t my = HUD_MAP_Y + pts[i0][1] + (((int32_t)(pts[i1][1] - pts[i0][1]) * frac) >> 4);
    draw_atlas(HS_DOT, dot_idx * 10u, mx - 2, my - 2);
}

/* Top sky HUD (y <= 43): drawn right after render_horizon() so its final tiny
   digit copy resets the PPU spriteLength from 4032 -> 72 before road/grass. */
static void render_hud_top(void) {
    /* --- Top-left: rising speedometer bars + large KMH + AUTO gears --- */
    int32_t spd = g.speed;
    int32_t slvl = (spd <= 0) ? 0 : ((spd * 15 + 480) >> 9);
    if (slvl > 15) slvl = 15;
    uint32_t sw = (uint32_t)(slvl & 7) * 240u;
    draw_member(&HUD_SPR[HS_SPEEDO], sw + (sw << 20) + ((slvl >= 8) ? SPEEDO_STRIDE : 0u), 4, 3);

    int32_t kmh = (spd * 5) >> 3;
    int32_t d0 = 0, d1 = 0;
    while (kmh >= 100) { d0++; kmh -= 100; }
    while (kmh >= 10)  { d1++; kmh -= 10; }
    if (d0)       draw_big_digit((uint32_t)d0, 5,  19);
    if (d0 || d1) draw_big_digit((uint32_t)d1, 16, 19);
    draw_big_digit((uint32_t)kmh, 27, 19);
    draw_atlas(HS_LBL, 0u, 40, 22);                          /* KMH */

    uint32_t gi = (g.gear >= 1 && g.gear <= 5) ? (uint32_t)(g.gear - 1) : 0u;
    draw_atlas(HS_GEAR, gi * 160u, 4, 33);

    /* --- Top-right: race time M'SS"CC (ends on 72-px digit!) --- */
    uint32_t cs = g.race_time_cs;
    uint32_t sec = cs / 100u;
    uint32_t csec = cs - sec * 100u;
    uint32_t min = sec / 60u;
    sec -= min * 60u;
    if (min > 9u) min = 9u;
    draw_digit(min, 264, 4);
    draw_atlas(HS_ACC4, 0u, 269, 3);
    draw_number((int32_t)sec, 276, 4, 2);
    draw_atlas(HS_ACC4, 24u, 291, 3);
    draw_number((int32_t)csec, 298, 4, 2);
}

/* Lower/overlay HUD: drawn after the road/props/rivals so it never clips behind hills */
static void render_hud_bottom(void) {
    /* --- Left: horizontal fuel bar E..F, BOX!, N2O --- */
    int32_t fuel = g.fuel;
    int32_t flvl = (fuel <= 0) ? 0 : (1 + ((fuel * 12) >> 10));
    if (flvl > 12) flvl = 12;
    draw_atlas(HS_FUEL, (uint32_t)flvl * 144u, 4, 45);

    if ((fuel < FUEL_WARN || g.in_pit) && (g.frame & 15u) < 10u) {
        draw_text("BOX!", 71, 45);
    }

    draw_atlas(HS_LBL, LBL_NITRO_ADDR - LBL_KMH_ADDR, 4, 56);
    draw_digit(g.nitros, 26, 56);
    if (g.nitro_timer > 0) {
        int32_t nw = (int32_t)(g.nitro_timer >> 2);
        if (nw > 0) {
            draw_panel(35, 57, nw + 2, 7);
            draw_red(36, 58, nw, 5);
        }
    }

    /* --- Right: track minimap + rivals & player dots, VOLTA 1/3, placement (4o) --- */
    draw_atlas(HS_MAP, (uint32_t)g.sel_track * (MAP_BRA_ADDR - MAP_USA_ADDR),
               HUD_MAP_X, HUD_MAP_Y);
    for (int i = 0; i < g.num_rivals; i++) {
        draw_map_dot(g.rivals[i].z, g.rivals[i].car_id);
    }
    draw_map_dot(g.player_z, 4u + ((g.frame >> 3) & 1u));

    draw_atlas(HS_LBL, LBL_LAP_ADDR - LBL_KMH_ADDR, 252, 47);
    draw_digit(g.lap, 291, 47);
    draw_atlas(HS_ACC9, 32u, 298, 47);
    draw_digit(g.total_laps, 306, 47);

    draw_big_digit(g.pos, 294, 58);
    draw_atlas(HS_ACC9, 50u, 305, 58);

    render_fps(294, 164);
}

/* Corner warning: the sign points the way and the digit is the sharpness (3..6).
   When braking must start, a red bar and a blinking BRAKE appear. */
static void render_warning(void) {
    if (!g.warn_level) return;
    const Sprite *s = &SIGN_TIER[1];
    draw_panel(132, 8, 36, 22);
    draw_sprite_clipped(s, 144 - ((int32_t)s->w >> 1), 29 - (int32_t)s->h, 180,
                        g.warn_dir < 0);
    draw_digit(g.warn_sharp, 158, 15);
    if (g.warn_level == 2 && (g.frame & 4u) == 0) {
        draw_red(126, 32, 48, 6);
        draw_red(126, 38, 48, 6);
        draw_text("FREIE!", 129, 33);
    }
}

/* ===== Starting countdown lights ===== */
static void render_countdown(void) {
    draw_panel(124, 34, 72, 26);

    int lit = 1;
    int digit = 3;
    if (g.count_timer <= 30)      { lit = 3; digit = 1; }
    else if (g.count_timer <= 60) { lit = 2; digit = 2; }

    for (int i = 0; i < lit; i++) {
        draw_red(130 + i * 14, 42, 10, 10);
    }
    draw_digit((uint32_t)digit, 178, 42);
}

/* ===== Finish overlay ===== */
static void render_finish_overlay(void) {
    draw_panel(94, 46, 132, 48);
    if (g.finish_pos == 1) {
        draw_text("VIT'ORIA!", 132, 54);
    } else {
        draw_atlas(HS_LBL, LBL_POS_ADDR - LBL_KMH_ADDR, 136, 54);
        draw_digit(g.finish_pos, 162, 54);
    }

    /* Race time in seconds (hardware 100Hz clock) */
    int32_t secs = (int32_t)(g.race_time_cs / 100u);
    draw_number(secs, 149, 72, 3);
}

/* mm:ss would need a ':' glyph: times are shown as seconds, "SSS.T" */
static void draw_time(uint32_t cs, int32_t x, int32_t y) {
    uint32_t tenths = cs / 10u;
    draw_number((int32_t)(tenths / 10u), x, y, 3);
    draw_text(".", x + 3 * FONT_ADV, y);
    draw_digit(tenths % 10u, x + 4 * FONT_ADV, y);
}

/* Vertical list of options with a marker on the selected one */
static void draw_options(const char *const *names, int n, int sel,
                         int32_t x, int32_t y) {
    for (int i = 0; i < n; i++, y += 12) {
        if (i == sel)
            draw_red(x - 8, y + 2, 4, 5);
        draw_text(names[i], x, y);
    }
}

/* ===== Result table (full screen: no road to draw behind it) ===== */
static void render_results(void) {
    static const char *const OPTIONS[2] = { "REINICIAR", "MENU" };
    fill_sky(g_fb, MENU_SKY);
    draw_text("RESULTADO", 128, 6);

    int n = g.num_rivals + 1;
    int32_t y = 20;
    draw_panel(48, y - 3, 224, mul_small(18, (uint32_t)n) + 4);
    for (int i = 0; i < n; i++, y += 18) {
        uint32_t id = g.result_order[i];
        bool you = (id == RESULT_PLAYER);
        uint32_t car = you ? g.sel_car : g.rivals[id].car_id;
        if (you)
            draw_red(52, y + 3, 4, 9);
        draw_digit((uint32_t)(i + 1), 62, y + 3);
        draw_sprite(&CAR_TIER[car][TIER_FAR], 78, y);
        draw_text(you ? "VOC^E" : CAR_NAMES[car], 112, y + 3);
        draw_time(you ? g.race_time_cs : g.rivals[id].finish_cs, 226, y + 3);
    }

    draw_text("MELHOR VOLTA", 90, 134);
    draw_time(g.best_lap_cs, 194, 134);
    draw_options(OPTIONS, 2, g.menu_sel, 136, 152);

    render_fps(294, 4);
}

/* Pause menu over the frozen scene */
static void render_pause_overlay(void) {
    static const char *const OPTIONS[PAUSE_ROWS] = { "CONTINUAR", "REINICIAR", "MENU" };
    draw_panel(104, 40, 112, 60);
    draw_text("PAUSA", 142, 46);
    draw_options(OPTIONS, PAUSE_ROWS, g.menu_sel, 134, 62);
}

/* ===== Main pseudo-3D race renderer ===== */

/* Grass blocks of one shade. A block holds at least one line of its shade and
   is either 4 lines tall or followed by the other shade, so <= 57 blocks exist. */
#define MAX_GRASS_BLOCKS 58
static int16_t  G_L[MAX_GRASS_BLOCKS];     /* grass needed left of this x */
static int16_t  G_R[MAX_GRASS_BLOCKS];     /* ... and right of this x */
static uint8_t  G_Y[MAX_GRASS_BLOCKS];
static uint8_t  G_H[MAX_GRASS_BLOCKS];

/*
 * Inline PPU render command for the hot road/grass loops: same encoding as
 * render_sprite() in console.h (which stays untouched), without the two nested
 * calls. fb_row = framebuffer address + y * 320.
 */
static inline __attribute__((always_inline))
void ppu_span(uint32_t fb_row, uint32_t w, uint32_t h, int32_t x, int32_t y, uint32_t flip_x) {
#ifdef __riscv
    uint32_t rs1 = UINT32_C(0x20000000) | ((fb_row + (uint32_t)x) << 7) |
                   ((uint32_t)NO_COLLISION << 3) | ((w & 0x70u) >> 4);
    uint32_t rs2 = ((w & 0xFu) << 28) | (h << 21) | (((uint32_t)x & 0x3FFu) << 11) |
                   (((uint32_t)y & 0x1FFu) << 2) | (flip_x << 1);
    asm volatile (".insn r 0x2B, 0x0, 0x00, x0, %0, %1" : : "r"(rs1), "r"(rs2) : "memory");
#else
    render_sprite(NO_COLLISION, fb_row - (((uint32_t)y << 8) + ((uint32_t)y << 6)),
                  w, h, x, y, flip_x, 0);
#endif
}

static inline uint32_t fb_row_addr(uint32_t fb, int32_t y) {
    return fb + ((uint32_t)y << 8) + ((uint32_t)y << 6);   /* y * 320 */
}

/* Visits the road rows bottom-up (r = rbot .. ROW_MIN) */
#define FOR_ROAD_ROWS(r) for (int32_t r = rbot; r >= ROW_MIN; r--)
#define ROW_HALF_W(r)    ((r) + ((r) >> 3))                /* == r * 9 / 8 */

static void draw_rival(const Rival *rv, int32_t cam_z, int32_t rbot) {
    int32_t dz = (rv->z >> 4) - cam_z;
    if (dz <= 0 || dz > RIVAL_FAR) return;
    if (dz < (int32_t)ROW_Z[MAX_ROWS]) return;
    int32_t r = row_for_dz(dz);
    if (r < ROW_MIN) return;
    int32_t rr = (r > rbot) ? rbot : r;
    int32_t base_y = (r <= rbot) ? ((int32_t)ROW_Y[r] + 1) : (BASE_HORIZON + r + 1);
    int32_t clip_y = (r <= rbot) ? (int32_t)ROW_CLIP[r] : 180;
    int32_t sx = r * 9;                                   /* px per 1024 world units */
    int32_t x = ROW_CX[rr] + (((int32_t)rv->x * sx) >> 10);
    const Sprite *rs = pick_tier(CAR_TIER[rv->car_id], CAR_TIER_W, NUM_CAR_TIERS, (CAR_WORLD_W * sx) >> 10);
    if (base_y - (int32_t)rs->h >= 180) return;
    draw_sprite_clipped(rs, x - ((int32_t)rs->w >> 1), base_y - (int32_t)rs->h, clip_y, 0);
}

static void draw_grass_band(uint32_t fb, int32_t r_hi, int32_t r_lo,
                            uint32_t phase, uint32_t gr_a, uint32_t gr_p, int32_t span_w) {
    if (r_hi < r_lo) return;
    int nb = 0;
    uint8_t used_h = 0;
    int32_t r = r_hi;
    while (r >= r_lo) {
        if (ROW_H[r] == 0 || (ROW_FL[r] & FL_STRIPE) != phase) { r--; continue; }
        int32_t bot_y = (int32_t)ROW_Y[r] + (int32_t)ROW_H[r];
        int32_t top_y = (int32_t)ROW_Y[r];
        int32_t lmax = ROW_CX[r], rmin = ROW_CX[r];
        r--;
        while (r >= r_lo) {
            if (ROW_H[r] == 0) { r--; continue; }
            if ((ROW_FL[r] & FL_STRIPE) != phase) break;
            int32_t nt = (int32_t)ROW_Y[r];
            if (bot_y - nt > GRASS_BLOCK_MAX) break;
            top_y = nt;
            int32_t cx = ROW_CX[r];
            if (cx > lmax) lmax = cx;
            if (cx < rmin) rmin = cx;
            r--;
        }
        while (top_y < bot_y && nb < MAX_GRASS_BLOCKS) {
            int32_t bh = bot_y - top_y;
            if (bh > GRASS_BLOCK_MAX) bh = GRASS_BLOCK_MAX;
            G_Y[nb] = (uint8_t)top_y;
            G_H[nb] = (uint8_t)bh;
            G_L[nb] = (int16_t)(lmax - (int32_t)ROADLINE_LIGHT_WIDTH);
            G_R[nb] = (int16_t)(rmin + (int32_t)ROADLINE_LIGHT_WIDTH);
            used_h |= (uint8_t)bh;
            top_y += bh;
            nb++;
        }
    }
    if (!nb) return;
    ppu_set_pal(gr_p);
    int32_t rstart = 320 - span_w;
    int32_t rstop  = 1 - span_w;
    for (int32_t bh = 1; bh <= GRASS_BLOCK_MAX; bh <<= 1) {
        if (!(used_h & bh)) continue;
        int loaded = 0;
        for (int k = 0; k < nb; k++) {
            int32_t h = G_H[k];
            if (!(h & bh)) continue;
            int32_t y = G_Y[k] + (h & (bh - 1));
            if (!loaded) { ppu_load_buf(gr_a, (uint32_t)mul_small(span_w, (uint32_t)bh)); loaded = 1; }
            uint32_t row = fb_row_addr(fb, y);
            int32_t lx = G_L[k], rx = G_R[k];
            if (lx >= rx) { lx = 320; rx = 320; }
            for (int32_t x = 0; x < lx && x < 320; x += span_w)
                ppu_span(row, (uint32_t)span_w, (uint32_t)bh, x, y, 0);
            if (rx < 320) {
                int32_t x = rstart;
                for (;;) {
                    ppu_span(row, (uint32_t)span_w, (uint32_t)bh, x, y, 0);
                    if (x <= rx) break;
                    x -= span_w;
                    if (x < rstop) break;
                }
            }
        }
    }
}

static uint8_t calc_row_fl(int32_t lap_u) {
    uint32_t fl = (uint32_t)(lap_u >> 5) & FL_STRIPE;
    if (lap_u < 10) {
        fl |= FL_START;
        if ((lap_u >> 2) & 1) fl |= FL_CHECK_START;
    }
    if (lap_u >= PIT_START_U && lap_u <= PIT_END_U) {
        int32_t ramp = lap_u - PIT_START_U;
        if (PIT_END_U - lap_u < ramp) ramp = PIT_END_U - lap_u;
        ramp = (ramp >> 4) + 1;                       /* lane tapers at the ends */
        if (ramp > 4) ramp = 4;
        if (lap_u >= PIT_WALL_START_U && lap_u < PIT_WALL_END_U) ramp = 5;
        fl |= FL_PIT | ((uint32_t)ramp << FL_PIT_SHIFT);
    }
    return (uint8_t)fl;
}

static inline const Sprite *tree_for_row(int32_t r) {
    if (r >= 72) return &TREE_TIER[0];
    if (r >= 55) return &TREE_TIER[1];
    if (r >= 37) return &TREE_TIER[2];
    if (r >= 26) return &TREE_TIER[3];
    return &TREE_TIER[4];
}

static inline const Sprite *sign_for_row(int32_t r) {
    if (r >= 71) return &SIGN_TIER[0];
    if (r >= 54) return &SIGN_TIER[1];
    if (r >= 37) return &SIGN_TIER[2];
    return &SIGN_TIER[3];
}

static void render_race(uint32_t fb) {
    if (!g_tables_ready) build_tables();
    fill_sky(fb, g.sel_track);
    select_country(g.sel_track);

    /* Camera sits behind the car so that g.player_z always lands on CAR_ROW_Y */
    int32_t rbot  = 179 - BASE_HORIZON;
    int32_t car_r = CAR_ROW_Y - BASE_HORIZON;
    int32_t player_z_u = g.player_z >> 4;
    int32_t cam_z = player_z_u - (int32_t)ROW_Z[car_r];

    int16_t car_c_fp = 0, car_h_fp = 0;
    track_sample_smooth(g.sel_track, player_z_u, &car_c_fp, &car_h_fp);
    (void)car_c_fp;
    int32_t y_sky = BASE_HORIZON + (((int32_t)(-car_h_fp) * PROJ_K) >> 15);
    if (y_sky < 54)  y_sky = 54;
    if (y_sky > 100) y_sky = 100;
    render_horizon(y_sky);
    render_hud_top();

    /*
     * Bottom-to-top curve & hill integration, one screen line per road slice.
     * Curvature accumulates horizontally (X * r * 9 / 1024); elevation accumulates
     * relative to the player's slope (yacc * r / 32768), with scanline crest occlusion.
     */
    int32_t slope = 0, xacc = 0, yacc = 0;
    int32_t clip_y = 180;
    int32_t r_min_vis = rbot + 1;
    int32_t fog5_bot  = 0;
    int32_t prev_z = (int32_t)ROW_Z[rbot];
    int32_t prev_cx = 160, prev_y = 179;
    int32_t cam_lap = cam_z % TRACK_LEN_UNITS;          /* one modulo per frame */
    if (cam_lap < 0) cam_lap += TRACK_LEN_UNITS;
    TrackCursor tc;
    track_cursor_init(&tc, g.sel_track);

    /* player offset term  -player_x * r * 9 / 1024, updated incrementally */
    int32_t pstep = (int32_t)g.player_x * 9;
    int32_t pterm = pstep * rbot;

    for (int32_t r = rbot; r >= ROW_MIN; ) {
        int32_t skip = (r < car_r && r >= 18);
        if (skip) { r--; pterm -= pstep; }

        int32_t rz = (int32_t)ROW_Z[r];
        int32_t lap_u = cam_lap + rz;
        if (lap_u >= TRACK_LEN_UNITS) lap_u -= TRACK_LEN_UNITS;
        int32_t c_fp = 0, h_fp = 0;
        track_cursor_sample_fast(&tc, lap_u, &c_fp, &h_fp);

        int32_t dz = rz - prev_z;
        prev_z = rz;
        int32_t dh = (r < car_r) ? (h_fp - (int32_t)car_h_fp) : 0;
        if (dz) {
            /* Fused dz multiply for both curve slope and vertical elevation */
            if (c_fp || dh) {
                int32_t ac = c_fp, ah = dh;
                uint32_t b = (uint32_t)dz;
                while (b) {
                    if (b & 1u) { slope += ac; yacc += ah; }
                    ac <<= 1;
                    ah <<= 1;
                    b >>= 1;
                }
            }
            if (slope) xacc += mul_small(slope >> 4, (uint32_t)dz);
        }

        int32_t cx = 160 - (pterm >> 10);
        int32_t y  = BASE_HORIZON + r;
        if (xacc || (yacc && r < car_r)) {
            /* Fused r multiply for both horizontal curve and vertical hill projection */
            int32_t ax = 0, ay = (r < car_r) ? (yacc >> 6) : 0;
            if (xacc) {
                int32_t xw = xacc >> 9;
                if (xw >  60000) xw =  60000;
                if (xw < -60000) xw = -60000;
                ax = (xw << 3) + xw;
            }
            int32_t rx = 0, ry = 0;
            uint32_t b = (uint32_t)r;
            while (b) {
                if (b & 1u) { rx += ax; ry += ay; }
                ax <<= 1;
                ay <<= 1;
                b >>= 1;
            }
            cx += rx >> 10;
            y  += ry >> 9;
        }
        if (cx < -2000) cx = -2000;
        if (cx >  2000) cx =  2000;

        if (skip) {
            int32_t rm = r + 1;
            int32_t lap_m = cam_lap + (int32_t)ROW_Z[rm];
            if (lap_m >= TRACK_LEN_UNITS) lap_m -= TRACK_LEN_UNITS;
            int32_t ym = (prev_y + y) >> 1;
            if (ym < 22)  ym = 22;
            if (ym > 250) ym = 250;
            ROW_CX[rm]   = (int16_t)((prev_cx + cx) >> 1);
            ROW_FL[rm]   = calc_row_fl(lap_m);
            ROW_Y[rm]    = (uint8_t)ym;
            ROW_CLIP[rm] = (uint8_t)clip_y;
            if (ym < clip_y) { ROW_H[rm] = (uint8_t)(clip_y - ym); r_min_vis = rm; clip_y = ym; }
            else             { ROW_H[rm] = 0; }
        }

        if (y < 22)  y = 22;
        if (y > 250) y = 250;
        ROW_CX[r]   = (int16_t)cx;
        ROW_FL[r]   = calc_row_fl(lap_u);
        ROW_Y[r]    = (uint8_t)y;
        ROW_CLIP[r] = (uint8_t)clip_y;
        if (y < clip_y) {
            ROW_H[r] = (uint8_t)(clip_y - y);
            if (r <= 5 && clip_y > fog5_bot) fog5_bot = clip_y;
            r_min_vis = r;
            clip_y = y;
        } else {
            ROW_H[r] = 0;
        }

        prev_cx = cx;
        prev_y  = y;
        r--;
        pterm -= pstep;
    }

    /* Fill between skyline and highest road slice, plus farthest fog band (r = 3..5) */
    int32_t fill_top = (clip_y < y_sky) ? clip_y : y_sky;
    int32_t fill_bot = (fog5_bot > clip_y) ? fog5_bot : clip_y;
    if (fill_bot > fill_top) {
        ppu_set_pal((GRASS_FOG_PALETTE_ADDR + g_theme));
        int32_t fy = fill_top;
        int32_t rem = fill_bot - fill_top;
        while (rem > 0) {
            int32_t ch = (rem > 4) ? 4 : rem;
            ppu_load_buf((GRASS_FOG_ADDR + g_theme) + 9u * 124u, (uint32_t)mul_small(124, (uint32_t)ch));
            uint32_t frow = fb_row_addr(fb, fy);
            ppu_span(frow, 124, (uint32_t)ch, 0,   fy, 0);
            ppu_span(frow, 124, (uint32_t)ch, 124, fy, 0);
            ppu_span(frow, 124, (uint32_t)ch, 196, fy, 0);
            fy += ch;
            rem -= ch;
        }
    }

    /*
     * Grass outside the road-line sprites. Road lines are opaque for 124 px on
     * each side of the centre (grass included), so only the screen borders
     * beyond cx +- 124 need extra grass. Consecutive lines with the same shade
     * are merged into one block per side (drawn first, road lines go on top).
     */
    /* Foreground clear grass (r >= 34) */
    for (uint32_t phase = 0; phase < 2; phase++) {
        uint32_t gr_a = phase ? (GRASS_DARK_ADDR + g_theme) : (GRASS_LIGHT_ADDR + g_theme);
        uint32_t gr_p = phase ? (GRASS_DARK_PALETTE_ADDR + g_theme) : (GRASS_LIGHT_PALETTE_ADDR + g_theme);
        draw_grass_band(fb, rbot, 34, phase, gr_a, gr_p, 127);
    }
    /* Distant fogged grass (r = 6..33), 4 bands matching roadline_*.png */
    static const uint8_t FOG_LO[4] = { 24, 16, 10, 6 };
    static const uint8_t FOG_HI[4] = { 33, 23, 15, 9 };
    for (int b = 0; b < 4; b++) {
        if (FOG_HI[b] < r_min_vis) break;
        for (uint32_t phase = 0; phase < 2; phase++) {
            uint32_t slot = (uint32_t)((b << 1) | (int)phase);
            uint32_t gr_a = (GRASS_FOG_ADDR + g_theme) + (uint32_t)((slot << 7) - (slot << 2));
            draw_grass_band(fb, FOG_HI[b], FOG_LO[b], phase,
                            gr_a, (GRASS_FOG_PALETTE_ADDR + g_theme), 124);
        }
    }

    /*
     * Road lines. Most lines use the ROADLINE_* lookup sprites: row `hw` of the
     * PNG already holds curb + asphalt + half centre stripe for that half width,
     * so each line costs 1 copy + 2 renders (normal and X-mirrored).
     * Rows wider than the table (the few at the bottom) are collected and drawn
     * as solid spans, one material at a time (fewer palette loads).
     */
    const int32_t wide_from = 98;     /* rbot=103 is constant: rows >= 98 exceed roadline width */

    for (uint32_t phase = 0; phase < 2; phase++) {
        uint32_t ln_a = phase ? (ROADLINE_DARK_ADDR + g_theme) : (ROADLINE_LIGHT_ADDR + g_theme);
        ppu_set_pal(phase ? (ROADLINE_DARK_PALETTE_ADDR + g_theme) : (ROADLINE_LIGHT_PALETTE_ADDR + g_theme));
        for (int32_t r = wide_from - 1; r >= r_min_vis; r--) {
            int32_t h = ROW_H[r];
            if (!h || (ROW_FL[r] & FL_STRIPE) != phase) continue;
            int32_t cx = ROW_CX[r];
            if (cx <= -(int32_t)ROADLINE_LIGHT_WIDTH || cx >= 320 + (int32_t)ROADLINE_LIGHT_WIDTH) continue;
            int32_t hw = ROW_HALF_W(r);
            int32_t y = ROW_Y[r];
            uint32_t row = fb_row_addr(fb, y);
            ppu_load_buf(ln_a + (uint32_t)((hw << 5) - hw), ROADLINE_LIGHT_WIDTH);
            for (int32_t dy = 0; dy < h; dy++, y++, row += 320u) {
                if (cx > 0)
                    ppu_span(row, ROADLINE_LIGHT_WIDTH, 1, cx - (int32_t)ROADLINE_LIGHT_WIDTH, y, 0);
                if (cx < 320)
                    ppu_span(row, ROADLINE_LIGHT_WIDTH, 1, cx, y, 1);
            }
        }
    }

    /* Wide rows: curbs (white, red), asphalt (light, dark), centre stripe */
    for (uint32_t phase = 0; phase < 2; phase++) {
        uint32_t cb_a = phase ? CURB_RED_ADDR : CURB_WHITE_ADDR;
        uint32_t cb_p = phase ? CURB_RED_PALETTE_ADDR : CURB_WHITE_PALETTE_ADDR;
        for (int32_t r = rbot; r >= wide_from; r--) {
            int32_t h = ROW_H[r];
            if (!h || (ROW_FL[r] & FL_STRIPE) != phase) continue;
            int32_t cx = ROW_CX[r], hw = ROW_HALF_W(r), cw = (hw >> 3) + 1;
            int32_t y0 = ROW_Y[r];
            fill_rows(cb_a, cb_p, cx - hw - cw, y0, cw, h);
            fill_rows(cb_a, cb_p, cx + hw,      y0, cw, h);
        }
    }
    for (uint32_t phase = 0; phase < 2; phase++) {
        uint32_t rd_a = phase ? ROAD_DARK_ADDR : ROAD_LIGHT_ADDR;
        uint32_t rd_p = phase ? ROAD_DARK_PALETTE_ADDR : ROAD_LIGHT_PALETTE_ADDR;
        ppu_set_pal(rd_p);
        for (int32_t r = rbot; r >= r_min_vis; r--) {
            int32_t h = ROW_H[r];
            uint32_t fl = ROW_FL[r];
            if (!h || (fl & FL_STRIPE) != phase || (r < wide_from && !(fl & FL_PIT))) continue;
            int32_t cx = ROW_CX[r], hw = ROW_HALF_W(r);
            int32_t y0 = ROW_Y[r];
            if (r >= wide_from)
                fill_rows(rd_a, rd_p, cx - hw, y0, hw << 1, h);
            /* Pit lane: asphalt continues over the right shoulder */
            if (fl & FL_PIT) {
                int32_t full = (hw >> 1) + (hw >> 4) + 4;     /* out to X ~ 200 */
                int32_t from = cx + hw;
                uint32_t ramp = (fl >> FL_PIT_SHIFT) & 7u;
                bool wall = (ramp == 5u);
                if (wall) {                  /* the right curb stays: it is the divider */
                    int32_t cw = (hw >> 3) + 1;
                    from += cw;
                    full -= cw;
                    ramp = 4u;
                }
                int32_t pit_w = (ramp == 4u) ? full :
                                (ramp == 2u) ? (full >> 1) :
                                (ramp == 1u) ? (full >> 2) :
                                               ((full + (full << 1)) >> 2);
                if (h == 1) {
                    if (from < 0) { pit_w += from; from = 0; }
                    if (from + pit_w > 320) pit_w = 320 - from;
                    if (pit_w > 0 && pit_w <= 127) {
                        ppu_load_buf(rd_a, (uint32_t)pit_w);
                        ppu_span(fb_row_addr(fb, y0), (uint32_t)pit_w, 1, from, y0, 0);
                    } else if (pit_w > 0) {
                        draw_solid(rd_a, rd_p, from, y0, pit_w, 1);
                    }
                } else {
                    fill_rows(rd_a, rd_p, from, y0, pit_w, h);
                }
            }
        }
    }
    ppu_set_pal(STRIPE_WHITE_PALETTE_ADDR);
    for (int32_t r = rbot; r >= wide_from; r--) {
        int32_t h = ROW_H[r];
        if (!h) continue;
        int32_t cx = ROW_CX[r], hw = ROW_HALF_W(r);
        int32_t ew = hw >> 5;
        if (ew < 1) ew = 1;
        int32_t y0 = ROW_Y[r];
        int32_t lx = cx - hw + ew;
        int32_t rx = cx + hw - (ew << 1);
        if (h == 1 && lx >= 0 && rx + ew <= 320) {
            ppu_load_buf(STRIPE_WHITE_ADDR, (uint32_t)ew);
            uint32_t row = fb_row_addr(fb, y0);
            ppu_span(row, (uint32_t)ew, 1, lx, y0, 0);
            ppu_span(row, (uint32_t)ew, 1, rx, y0, 0);
            if (!(ROW_FL[r] & FL_STRIPE)) {
                int32_t sw = (hw >> 4) + 1;
                int32_t sx = cx - (sw >> 1);
                if (sx >= 0 && sx + sw <= 320) {
                    ppu_load_buf(STRIPE_WHITE_ADDR, (uint32_t)sw);
                    ppu_span(row, (uint32_t)sw, 1, sx, y0, 0);
                } else {
                    draw_solid(STRIPE_WHITE_ADDR, STRIPE_WHITE_PALETTE_ADDR, sx, y0, sw, 1);
                }
            }
        } else {
            fill_rows(STRIPE_WHITE_ADDR, STRIPE_WHITE_PALETTE_ADDR, lx, y0, ew, h);
            fill_rows(STRIPE_WHITE_ADDR, STRIPE_WHITE_PALETTE_ADDR, rx, y0, ew, h);
            if (!(ROW_FL[r] & FL_STRIPE)) {
                int32_t sw = (hw >> 4) + 1;
                fill_rows(STRIPE_WHITE_ADDR, STRIPE_WHITE_PALETTE_ADDR,
                          cx - (sw >> 1), y0, sw, h);
            }
        }
    }

    /* Start/finish checkered line, exactly at lap Z = 0 (lookup sprite, mirrored) */
    for (int32_t r = rbot; r >= r_min_vis; r--) {
        int32_t h = ROW_H[r];
        uint32_t fl = ROW_FL[r];
        if (!h || !(fl & FL_START)) continue;
        int32_t cx = ROW_CX[r];
        int32_t hw = ROW_HALF_W(r);
        if (cx + hw <= 0 || cx - hw >= 320 || cx < -400) continue;
        int32_t idx = hw >> 1;
        if (idx > 55) idx = 55;
        if ((fl >> FL_PIT_SHIFT) & 1u) idx += 56;
        ppu_set_pal(CHECKER_LINE_PALETTE_ADDR);
        ppu_load_buf(CHECKER_LINE_ADDR + (uint32_t)((idx << 5) - idx), CHECKER_LINE_WIDTH);
        int32_t y0 = ROW_Y[r];
        for (int32_t dy = 0; dy < h; dy++) {
            render_sprite(NO_COLLISION, fb, CHECKER_LINE_WIDTH, 1, cx - (int32_t)CHECKER_LINE_WIDTH, y0 + dy, 0, 0);
            if (cx > -(int32_t)CHECKER_LINE_WIDTH)
                render_sprite(NO_COLLISION, fb, CHECKER_LINE_WIDTH, 1, cx, y0 + dy, 1, 0);
        }
    }

    /*
     * World-anchored roadside props (see track_prop_at), back-to-front.
     * Each prop is projected with its own exact Z and clipped by the hill crest.
     */
    static const Sprite s_pit_sign     = SPR(SIGN_PIT);
    static const Sprite s_pit_sign_far = SPR(SIGN_PIT_FAR);

    int32_t near_z = (int32_t)ROW_Z[rbot];
    int32_t first_k = (cam_z + near_z + (PROP_STEP_U - 1)) >> 7;
    int32_t last_k  = (cam_z + PROP_FAR) >> 7;
    int32_t prop_lap_u = (last_k << 7) % TRACK_LEN_UNITS;
    if (prop_lap_u < 0) prop_lap_u += TRACK_LEN_UNITS;

    for (int32_t k = last_k; k >= first_k; k--, prop_lap_u -= PROP_STEP_U) {
        if (prop_lap_u < 0) prop_lap_u += TRACK_LEN_UNITS;
        int32_t prop_z = k << 7;
        int32_t dz = prop_z - cam_z;
        if (dz <= 0) continue;
        int32_t r = row_for_dz(dz);
        if (r < ROW_MIN || r > rbot) continue;
        int32_t py = (int32_t)ROW_Y[r] + 1;
        int32_t pclip = (int32_t)ROW_CLIP[r];
        if (py - 36 >= pclip) continue;    /* tallest prop is 36 px: totally hidden behind crest */
        int32_t cx = ROW_CX[r];
        int32_t side = (r * (PROP_SIDE_X * 9)) >> 10;

        int both = track_props_at(g.sel_track, prop_z, prop_lap_u);
        for (int dir = -1; dir <= 1; dir += 2, both >>= 2) {
            int kind = both & 3;
            if (!kind) continue;
            /* braking marker: arrow mirrored when the corner turns left (sign on the right) */
            const Sprite *p = (kind == PROP_SIGN) ? sign_for_row(r) : tree_for_row(r);
            draw_sprite_clipped(p, cx + (dir < 0 ? -side : side) - ((int32_t)p->w >> 1),
                                py - (int32_t)p->h, pclip, (kind == PROP_SIGN && dir > 0));
        }

        if (prop_lap_u >= PIT_START_U - 256 && prop_lap_u < PIT_START_U) {
            const Sprite *psign = (r >= 26) ? &s_pit_sign : &s_pit_sign_far;
            int32_t px_side = (r * (158 * 9)) >> 10;
            draw_sprite_clipped(psign, cx + px_side - ((int32_t)psign->w >> 1),
                                py - (int32_t)psign->h, pclip, 0);
        }
    }

    /* Rivals sorted far-to-near (painter's order). Cars ahead of us are drawn
       before the player sprite, cars behind us (closer to the camera) after it. */
    int num_rivals = g.num_rivals;
    uint8_t order[MAX_RIVALS];
    for (int a = 0; a < num_rivals; a++) {          /* insertion sort */
        int b = a;
        for (; b > 0 && g.rivals[order[b - 1]].z < g.rivals[a].z; b--) order[b] = order[b - 1];
        order[b] = (uint8_t)a;
    }

    int behind_from = num_rivals;
    for (int idx = 0; idx < num_rivals; idx++) {
        const Rival *rv = &g.rivals[order[idx]];
        if (rv->z <= g.player_z) { behind_from = idx; break; }
        draw_rival(rv, cam_z, rbot);
    }

    /* Player car pose from smooth steer (-16..+16) */
    uint8_t pose = POSE_STRAIGHT;
    if (g.steer <= -10)     pose = POSE_LEFT_2;
    else if (g.steer <= -3) pose = POSE_LEFT_1;
    else if (g.steer >= 10) pose = POSE_RIGHT_2;
    else if (g.steer >= 3)  pose = POSE_RIGHT_1;

    bool offroad  = !g.in_pit && (g.player_x < -124 || g.player_x > 124);
    bool on_curb  = !offroad && !g.in_pit && (g.player_x < -112 || g.player_x > 112);

    int32_t shake_x = 0, shake_y = 0;
    if (g.hit_cooldown > 16) {
        shake_x = (g.frame & 1u) ? 2 : -2;
        shake_y = (g.frame & 2u) ? 2 : 0;
    } else if (offroad && g.speed > 80) {
        shake_x = (g.frame & 1u) ? 1 : -1;
        shake_y = (g.frame & 2u) ? 2 : 1;
    } else if (on_curb && g.speed > 100) {
        shake_y = (g.frame & 1u) ? 1 : 0;
    } else if (g.speed > 80 && (g.frame & 3u) == 0) {
        shake_y = 1;
    }

    Sprite ps_buf = (pose == POSE_STRAIGHT) ? CAR_TIER[g.sel_car][0] : CAR_TURN[g.sel_car];
    if (pose != POSE_STRAIGHT) {
        uint32_t woff = (uint32_t)((pose - 1u) ^ 1u) * (ps_buf.n >> 2);
        ps_buf.ap += woff + (woff << 20);
    }
    const Sprite *ps = &ps_buf;
    int32_t ps_cx = 160 + (g.steer >> 2) + shake_x;
    int32_t ps_w  = CAR_POSE_W[g.sel_car][pose];
    int32_t px = ps_cx - (ps_w >> 1);                   /* visible left edge */
    int32_t py = CAR_ROW_Y + 1 - (int32_t)ps->h + shake_y;

    /* Tire smoke only means something: past the grip limit, or on the grass */
    if (g.sliding || (offroad && g.speed > 170)) {
        uint32_t sm_off = (g.frame & 4u) ? 0u : (SMOKE_2_ADDR - SMOKE_1_ADDR);
        draw_atlas(HS_SMOKE, sm_off, px - 6, py + (int32_t)ps->h - 7);
        draw_atlas(HS_SMOKE, sm_off, px + ps_w - 10, py + (int32_t)ps->h - 7);
    }

    draw_sprite(ps, ps_cx - ((int32_t)ps->w >> 1), py);

    /* Glowing brake lights when braking */
    if (g.braking) {
        int32_t by = py + (int32_t)ps->h - 11;
        draw_red(px + 5, by, 6, 3);
        draw_red(px + ps_w - 11, by, 6, 3);
    }

    /* Twin nitro exhaust flames */
    if (g.nitro_timer > 0) {
        uint32_t nf_off = (g.frame & 2u) ? 0u : (NITRO_2_ADDR - NITRO_1_ADDR);
        draw_atlas(HS_NITRO, nf_off, px + 10, py + (int32_t)ps->h - 5);
        draw_atlas(HS_NITRO, nf_off, px + ps_w - 18, py + (int32_t)ps->h - 5);
    }

    for (int idx = behind_from; idx < num_rivals; idx++) {
        draw_rival(&g.rivals[order[idx]], cam_z, rbot);
    }

    /* Driver speech bubble */
    if (g.bubble_timer > 0) {
        draw_atlas(HS_BUBBLE,
                   (g.bubble_id & 3u) * (BUBBLE_WAY_ADDR - BUBBLE_GO_ADDR),
                   px + (ps_w >> 1) - (BUBBLE_GO_WIDTH >> 1),
                   py - (int32_t)BUBBLE_GO_HEIGHT + 2);
    }

    render_hud_bottom();
    if (g.state == STATE_RACE) render_warning();

    if (g.state == STATE_COUNT) {
        render_countdown();
    } else if (g.state == STATE_FINISH) {
        render_finish_overlay();
    } else if (g.state == STATE_PAUSE) {
        render_pause_overlay();
    }
}

void render_frame(uint32_t fb) {
    g_fb = fb;
    g_last_pal = 0xFFFFFFFFu;
    g_last_buf_addr = 0xFFFFFFFFu;
    g_last_buf_len  = 0u;

    if (g.state == STATE_TITLE) {
        render_title();
    } else if (g.state == STATE_FINISH && g.count_timer == 0) {
        render_results();
    } else {
        render_race(fb);
    }
}
