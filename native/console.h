#ifndef NATIVE_CONSOLE_H
#define NATIVE_CONSOLE_H

/*
 * Native Linux shim for Riscplay SDK console.h.
 * Used ONLY when building the native executable with `-Inative -Isrc`.
 * Keeps src/ and the Riscplay/browser deliverable 100% untouched.
 */

#include <stdbool.h>
#include <stdint.h>

#define __SCREEN____SIZEX__ 320
#define __SCREEN____SIZEY__ 180
#define NO_COLLISION 2

uint32_t nes_palette(uint8_t color);
void     set_backgound(uint32_t sdram_addr, uint32_t color);
void     load_pallet_from_sdram(uint32_t sdram_addr);
void     copy_sprite_from_sdram_to_buffer(uint32_t sdram_addr, uint32_t n_pixels_to_copy, uint32_t buffer_addr);
void     render_sprite(uint32_t id, uint32_t fb_addr_in_sdram, uint32_t width, uint32_t height,
                       int32_t posi_x, int32_t posi_y, uint32_t invert_render_x, uint32_t invert_render_y);
void     ppu_finished_all_operations(void);
void     set_frame_buffer(uint32_t sdram_addr, uint32_t horizontal_offset);
void     clear_collision(void);
int      check_collision(uint32_t sprite_id1, uint32_t sprite_id2);
uint32_t get_time(void);
uint32_t get_ps2_controller_state(void);

#define BUTTON_LEFT_PRESSED(d)     (((d) >> 7)  & UINT32_C(1))
#define BUTTON_UP_PRESSED(d)       (((d) >> 4)  & UINT32_C(1))
#define BUTTON_DOWN_PRESSED(d)     (((d) >> 6)  & UINT32_C(1))
#define BUTTON_RIGHT_PRESSED(d)    (((d) >> 5)  & UINT32_C(1))
#define BUTTON_X_PRESSED(d)        (((d) >> 14) & UINT32_C(1))
#define BUTTON_SQUARE_PRESSED(d)   (((d) >> 15) & UINT32_C(1))
#define BUTTON_TRIANGLE_PRESSED(d) (((d) >> 12) & UINT32_C(1))
#define BUTTON_CIRCLE_PRESSED(d)   (((d) >> 13) & UINT32_C(1))
#define BUTTON_L1_PRESSED(d)       (((d) >> 10) & UINT32_C(1))
#define BUTTON_L2_PRESSED(d)       (((d) >> 8)  & UINT32_C(1))
#define BUTTON_R1_PRESSED(d)       (((d) >> 11) & UINT32_C(1))
#define BUTTON_R2_PRESSED(d)       (((d) >> 9)  & UINT32_C(1))

#endif
