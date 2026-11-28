#define _POSIX_C_SOURCE 200809L

#include "console.h"
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <X11/XKBlib.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

/* Generated at build time from assets/sprites + assets/manifest.json */
extern const uint32_t NATIVE_SDRAM_BASE;
extern const uint32_t NATIVE_SDRAM_LEN;
extern const uint32_t NATIVE_SDRAM_DATA[];

/* Audio lifecycle hooks from audio_native.c */
extern void native_audio_shutdown(void);
extern void native_audio_toggle_mute(void);

#define SDRAM_WORDS  0x200000u
#define SCALE        3
#define WIN_W        (__SCREEN____SIZEX__ * SCALE)
#define WIN_H        (__SCREEN____SIZEY__ * SCALE)
#define TARGET_US    33333LL /* 30 FPS — matches DRV32 hardware game pace */

static uint32_t g_sdram[SDRAM_WORDS];
static uint8_t  g_sprite_buf[16384];
static uint32_t g_sprite_len = 0;
static uint32_t g_palette[256];
static uint32_t g_buttons = 0;
static int      g_initialized = 0;

static Display *g_dpy = NULL;
static Window   g_win = 0;
static GC       g_gc  = 0;
static Atom     g_wm_delete = 0;
static XImage  *g_ximg = NULL;
static uint32_t *g_win_pixels = NULL;

static struct timespec g_t0;
static int64_t g_next_frame_us = 0;

static int64_t now_us(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)(ts.tv_sec - g_t0.tv_sec) * 1000000LL +
           (int64_t)(ts.tv_nsec - g_t0.tv_nsec) / 1000LL;
}

static void shutdown_and_exit(int code) {
    native_audio_shutdown();
    if (g_ximg) {
        XDestroyImage(g_ximg);
        g_ximg = NULL;
        g_win_pixels = NULL;
    }
    if (g_dpy) {
        if (g_gc) XFreeGC(g_dpy, g_gc);
        if (g_win) XDestroyWindow(g_dpy, g_win);
        XCloseDisplay(g_dpy);
        g_dpy = NULL;
    }
    exit(code);
}

static void ensure_init(void) {
    if (g_initialized) return;
    g_initialized = 1;

    clock_gettime(CLOCK_MONOTONIC, &g_t0);
    g_next_frame_us = 0;

    /* Load embedded SDRAM sprites at their exact hardware word addresses */
    if (NATIVE_SDRAM_BASE + NATIVE_SDRAM_LEN <= SDRAM_WORDS) {
        memcpy(&g_sdram[NATIVE_SDRAM_BASE], NATIVE_SDRAM_DATA,
               (size_t)NATIVE_SDRAM_LEN * sizeof(uint32_t));
    }

    g_dpy = XOpenDisplay(NULL);
    if (!g_dpy) {
        fprintf(stderr, "Erro: nao foi possivel abrir o servidor X11 (DISPLAY nao definido).\n");
        exit(1);
    }

    int screen = DefaultScreen(g_dpy);
    Visual *vis = DefaultVisual(g_dpy, screen);
    int depth = DefaultDepth(g_dpy, screen);

    g_win = XCreateSimpleWindow(
        g_dpy, RootWindow(g_dpy, screen),
        80, 80, WIN_W, WIN_H, 0,
        BlackPixel(g_dpy, screen), BlackPixel(g_dpy, screen)
    );

    XStoreName(g_dpy, g_win, "Top Gear - Riscplay (Nativo Linux) | ESC: sair | M: mudo");

    /* Fix window size so nearest-neighbor 3x pixels stay crisp */
    XSizeHints *hints = XAllocSizeHints();
    if (hints) {
        hints->flags = PMinSize | PMaxSize;
        hints->min_width = hints->max_width = WIN_W;
        hints->min_height = hints->max_height = WIN_H;
        XSetWMNormalHints(g_dpy, g_win, hints);
        XFree(hints);
    }

    g_wm_delete = XInternAtom(g_dpy, "WM_DELETE_WINDOW", False);
    XSetWMProtocols(g_dpy, g_win, &g_wm_delete, 1);

    /* Avoid synthetic key release/press pairs while holding keys */
    Bool supported = False;
    XkbSetDetectableAutoRepeat(g_dpy, True, &supported);

    XSelectInput(g_dpy, g_win, ExposureMask | KeyPressMask | KeyReleaseMask | FocusChangeMask);
    XMapWindow(g_dpy, g_win);
    g_gc = XCreateGC(g_dpy, g_win, 0, NULL);

    g_win_pixels = (uint32_t *)calloc((size_t)WIN_W * (size_t)WIN_H, sizeof(uint32_t));
    g_ximg = XCreateImage(g_dpy, vis, (unsigned int)depth, ZPixmap, 0,
                          (char *)g_win_pixels, WIN_W, WIN_H, 32, 0);
    if (!g_ximg) {
        fprintf(stderr, "Erro: falha ao criar XImage.\n");
        shutdown_and_exit(1);
    }
    XFlush(g_dpy);
}

static int keysym_to_bit(KeySym ks) {
    switch (ks) {
        case XK_Up:      case XK_w: case XK_W: return 4;
        case XK_Right:                         return 5;
        case XK_Down:                          return 6;
        case XK_Left:                          return 7;
        case XK_Shift_L:                       return 8;
        case XK_Shift_R:                       return 9;
        case XK_q:       case XK_Q:            return 10;
        case XK_e:       case XK_E:            return 11;
        case XK_s:       case XK_S:            return 12;
        case XK_x:       case XK_X:            return 13;
        case XK_space:   case XK_Return:
        case XK_z:       case XK_Z:            return 14;
        case XK_a:       case XK_A:            return 15;
        default: return -1;
    }
}

static void pump_events(void) {
    ensure_init();
    while (XPending(g_dpy) > 0) {
        XEvent ev;
        XNextEvent(g_dpy, &ev);
        if (ev.type == ClientMessage && (Atom)ev.xclient.data.l[0] == g_wm_delete) {
            shutdown_and_exit(0);
        } else if (ev.type == KeyPress) {
            KeySym ks = XLookupKeysym(&ev.xkey, 0);
            if (ks == XK_Escape) shutdown_and_exit(0);
            if (ks == XK_m || ks == XK_M) { native_audio_toggle_mute(); continue; }
            int bit = keysym_to_bit(ks);
            if (bit >= 0) g_buttons |= (1u << (unsigned int)bit);
        } else if (ev.type == KeyRelease) {
            KeySym ks = XLookupKeysym(&ev.xkey, 0);
            int bit = keysym_to_bit(ks);
            if (bit >= 0) g_buttons &= ~(1u << (unsigned int)bit);
        } else if (ev.type == FocusOut) {
            g_buttons = 0;
        }
    }
}

/* ===== Exact Riscplay PPU & Hardware API ===== */

uint32_t nes_palette(uint8_t color) {
    switch (color) {
        case 0x00: return 0xFF7C7C7Cu; case 0x01: return 0xFF0000FCu;
        case 0x02: return 0xFF0000BCu; case 0x03: return 0xFF4428BCu;
        case 0x04: return 0xFF940084u; case 0x05: return 0xFFA80020u;
        case 0x06: return 0xFFA81000u; case 0x07: return 0xFF881400u;
        case 0x08: return 0xFF503000u; case 0x09: return 0xFF007800u;
        case 0x0A: return 0xFF006800u; case 0x0B: return 0xFF005800u;
        case 0x0C: return 0xFF004058u; case 0x0D: return 0xFF000000u;
        case 0x0E: return 0xFF3CABFFu; case 0x0F: return 0xFF000000u;
        case 0x10: return 0xFFBCBCBCu; case 0x11: return 0xFF0078F8u;
        case 0x12: return 0xFF0058F8u; case 0x13: return 0xFF6844FCu;
        case 0x14: return 0xFFD800CCu; case 0x15: return 0xFFE40058u;
        case 0x16: return 0xFFF83800u; case 0x17: return 0xFFE45C10u;
        case 0x18: return 0xFFAC7C00u; case 0x19: return 0xFF00B800u;
        case 0x1A: return 0xFF00A800u; case 0x1B: return 0xFF00A844u;
        case 0x1C: return 0xFF008888u; case 0x1D: return 0xFF000000u;
        case 0x1E: return 0xFF000000u; case 0x1F: return 0xFF000000u;
        case 0x20: return 0xFFF8F8F8u; case 0x21: return 0xFF3CBCFCu;
        case 0x22: return 0xFF6888FCu; case 0x23: return 0xFF9878F8u;
        case 0x24: return 0xFFF878F8u; case 0x25: return 0xFFF85898u;
        case 0x26: return 0xFFF87858u; case 0x27: return 0xFFFCA044u;
        case 0x28: return 0xFFF8B800u; case 0x29: return 0xFFB8F818u;
        case 0x2A: return 0xFF58D854u; case 0x2B: return 0xFF58F898u;
        case 0x2C: return 0xFF00E8D8u; case 0x2D: return 0xFF787878u;
        case 0x2E: return 0xFF000000u; case 0x2F: return 0xFF000000u;
        case 0x30: return 0xFFFCFCFCu; case 0x31: return 0xFFA8E8FCu;
        case 0x32: return 0xFFB8B8F8u; case 0x33: return 0xFFD8B8F8u;
        case 0x34: return 0xFFF8B8F8u; case 0x35: return 0xFFF8A8C0u;
        case 0x36: return 0xFFF0D0B0u; case 0x37: return 0xFFFCE0A8u;
        case 0x38: return 0xFFF8D878u; case 0x39: return 0xFFD8F878u;
        case 0x3A: return 0xFFB8F8B8u; case 0x3B: return 0xFFB8F8D8u;
        case 0x3C: return 0xFF00FCFCu; case 0x3D: return 0xFFD8D8D8u;
        default:   return 0xFF000000u;
    }
}

void set_backgound(uint32_t sdram_addr, uint32_t color) {
    ensure_init();
    uint32_t argb = nes_palette((uint8_t)color);
    uint32_t base = sdram_addr & 0x1FFFFFu;
    for (uint32_t j = 0; j < 320u * 180u; j++) {
        g_sdram[(base + j) & 0x1FFFFFu] = argb;
    }
}

void load_pallet_from_sdram(uint32_t sdram_addr) {
    ensure_init();
    uint32_t base = sdram_addr & 0x1FFFFFu;
    for (uint32_t j = 0; j < 256u; j++) {
        g_palette[j] = g_sdram[(base + j) & 0x1FFFFFu];
    }
}

void copy_sprite_from_sdram_to_buffer(uint32_t sdram_addr, uint32_t n_pixels_to_copy, uint32_t buffer_addr) {
    ensure_init();
    uint32_t base = sdram_addr & 0x1FFFFFu;
    uint32_t dest = buffer_addr & 16383u;
    g_sprite_len = n_pixels_to_copy & 65535u;
    for (uint32_t j = 0; j < g_sprite_len; j++) {
        uint32_t w = g_sdram[(base + (j >> 2)) & 0x1FFFFFu];
        g_sprite_buf[(dest + j) & 16383u] = (uint8_t)((w >> (24u - 8u * (j & 3u))) & 255u);
    }
}

void render_sprite(uint32_t id, uint32_t fb_addr_in_sdram, uint32_t width, uint32_t height,
                   int32_t posi_x, int32_t posi_y, uint32_t invert_render_x, uint32_t invert_render_y) {
    (void)id;
    ensure_init();
    uint32_t w = width & 127u;
    uint32_t h = height & 127u;
    if (!w || !h || !g_sprite_len) return;

    int ix = (invert_render_x != 0);
    int iy = (invert_render_y != 0);
    int32_t p = iy ? (int32_t)(w * h - w) : (ix ? (int32_t)(w - 1u) : 0);

    for (uint32_t j = 0; j < g_sprite_len; j++) {
        uint32_t col = j % w;
        uint32_t row = j / w;
        int32_t xx = posi_x + (int32_t)col;
        int32_t yy = posi_y + (int32_t)row;
        uint8_t index = g_sprite_buf[(uint32_t)p & 16383u];
        if (xx >= 0 && xx < 320 && yy >= 0 && yy < 180 && index != 255u) {
            uint32_t adr = (fb_addr_in_sdram + (uint32_t)yy * 320u + (uint32_t)xx) & 0x1FFFFFu;
            g_sdram[adr] = g_palette[index] & 0x00FFFFFFu;
        }
        if (col + 1u < w || (!ix && !iy)) p += ix ? -1 : 1;
        else if (iy) p += 1 - 2 * (int32_t)w;
        else if (ix) p = (int32_t)j;
    }
}

void ppu_finished_all_operations(void) {
    /* Synchronous software PPU: already finished */
}

void set_frame_buffer(uint32_t sdram_addr, uint32_t horizontal_offset) {
    ensure_init();
    uint32_t base = (sdram_addr + horizontal_offset) & 0x1FFFFFu;

    /* 3x pixel-perfect nearest-neighbor blit into XImage (0x00RRGGBB) */
    for (int y = 0; y < 180; y++) {
        const uint32_t *src = &g_sdram[(base + (uint32_t)y * 320u) & 0x1FFFFFu];
        uint32_t *row0 = &g_win_pixels[(y * SCALE) * WIN_W];
        uint32_t *row1 = row0 + WIN_W;
        uint32_t *row2 = row1 + WIN_W;
        for (int x = 0; x < 320; x++) {
            uint32_t rgb = src[x] & 0x00FFFFFFu;
            int dx = x * SCALE;
            row0[dx] = row0[dx + 1] = row0[dx + 2] = rgb;
            row1[dx] = row1[dx + 1] = row1[dx + 2] = rgb;
            row2[dx] = row2[dx + 1] = row2[dx + 2] = rgb;
        }
    }

    XPutImage(g_dpy, g_win, g_gc, g_ximg, 0, 0, 0, 0, WIN_W, WIN_H);
    XFlush(g_dpy);

    /* Pace at 30 FPS to match DRV32 gameplay feel */
    int64_t cur = now_us();
    if (g_next_frame_us == 0) g_next_frame_us = cur + TARGET_US;
    else g_next_frame_us += TARGET_US;
    if (g_next_frame_us < cur - TARGET_US) g_next_frame_us = cur;

    int64_t sleep_us = g_next_frame_us - cur;
    if (sleep_us > 0) {
        struct timespec req;
        req.tv_sec = sleep_us / 1000000LL;
        req.tv_nsec = (sleep_us % 1000000LL) * 1000LL;
        nanosleep(&req, NULL);
    }

    pump_events();
}

void clear_collision(void) {}
int  check_collision(uint32_t a, uint32_t b) { (void)a; (void)b; return 0; }

uint32_t get_time(void) {
    ensure_init();
    return (uint32_t)(now_us() / 10000LL); /* 100 Hz hardware centisecond clock */
}

uint32_t get_ps2_controller_state(void) {
    pump_events();
    return g_buttons;
}
