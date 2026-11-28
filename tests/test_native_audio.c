/* O áudio do Linux (native/audio_native.c) precisa se comportar como o SDK:
   riscplay_audio_all_off() silencia os canais, mas NÃO descarta a música
   (a pausa depende disso). Sem riscplay_audio_init(): nada é tocado. */
#include <stdio.h>
#include "riscplay_audio.h"

static const rp_note_t notes[] = { {{330, 165, 82}, 1, 2}, {{440, 220, 110}, 0, 2} };
static const rp_pattern_t pats[] = { { notes, 2 } };
static const uint8_t order[] = { 0 };
static const rp_song_t song = { pats, 1, order, 1, 120, 1 };

int main(void) {
    int fails = 0;
#define CHECK(c) do { if (!(c)) { fails++; printf("FALHOU áudio nativo: %s\n", #c); } } while (0)
    riscplay_audio_play_song(&song);
    CHECK(riscplay_audio_is_playing());
    riscplay_audio_sfx_tone(500, 100, 8);
    riscplay_audio_all_off();                       /* pausa */
    CHECK(riscplay_audio_is_playing());
    CHECK(!riscplay_audio_sfx_active());
    riscplay_audio_update_ms(600);                  /* despausa: a música segue */
    CHECK(riscplay_audio_is_playing());
    riscplay_audio_stop();
    CHECK(!riscplay_audio_is_playing());
    printf("áudio nativo: %d falhas\n", fails);
    return fails ? 1 : 0;
}
