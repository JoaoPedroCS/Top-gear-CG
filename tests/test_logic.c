/* Testes de lógica (física/estados) no PC: compila physics.c e track.c sem a PPU.
   Rodar: python3 scripts/test_logic.py */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "game.h"
#include "track.h"
#include "riscplay_audio.h"

static uint32_t fake_cs;
uint32_t hw_read_time_cs(void) { return fake_cs; }

/* O áudio não importa para a lógica */
void riscplay_audio_stop(void) {}
void riscplay_audio_all_off(void) {}
void riscplay_audio_sfx_stop(void) {}
void riscplay_audio_play_song(const rp_song_t *s) { (void)s; }
void riscplay_audio_update_ms(uint32_t ms) { (void)ms; }
void riscplay_audio_sfx_tone(uint16_t h, uint16_t d, uint8_t v) { (void)h; (void)d; (void)v; }
void riscplay_audio_sfx_noise(uint8_t t, uint16_t d, uint8_t v) { (void)t; (void)d; (void)v; }

static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { fails++; \
    printf("FALHOU %s:%d: %s\n", __func__, __LINE__, #c); } } while (0)

#define B_UP    (1u << 4)
#define B_RIGHT (1u << 5)
#define B_DOWN  (1u << 6)
#define B_LEFT  (1u << 7)
#define B_L2    (1u << 8)
#define B_R1    (1u << 11)
#define B_X     (1u << 14)

static void boot(void) { memset(&g, 0, sizeof g); fake_cs = 1000; game_init(); }

static void step(uint32_t btn, uint32_t edge) {
    fake_cs += 3;
    if (g.state == STATE_TITLE) game_update_title(edge);
    else if (g.state == STATE_FINISH) game_update_finish(edge);
    else if (g.state == STATE_PAUSE) game_update_pause(edge);
    else game_update_race(btn, edge);
    g.tick++;
}

static void start_green(void) {
    game_start_race();
    while (g.state == STATE_COUNT) step(0, 0);
}

#include "test_cases.h"

int main(void) {
    run_all();
    printf("%d verificações, %d falhas\n", checks, fails);
    return fails ? 1 : 0;
}
