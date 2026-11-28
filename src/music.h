#ifndef TOPGEAR_MUSIC_H
#define TOPGEAR_MUSIC_H

#include "riscplay_audio.h"

#define N(p1, p2, tri, nz, u) {{p1, p2, tri}, nz, u}

/* Tema principal acelerado (estilo synth-rock 16-bit em Mi menor) */
static const rp_note_t tg_pat0[] = {
    N(330, 165,  82, 1, 2), N(330, 165,  82, 0, 2),
    N(392, 196,  82, 2, 2), N(440, 220,  82, 0, 2),
    N(494, 247,  98, 1, 2), N(440, 220,  98, 0, 2),
    N(392, 196, 110, 2, 2), N(330, 165, 110, 0, 2),
    N(294, 147,  73, 1, 2), N(330, 165,  73, 0, 2),
    N(392, 196,  73, 2, 2), N(330, 165,  73, 0, 2),
    N(247, 123,  62, 1, 2), N(294, 147,  62, 0, 2),
    N(330, 165,  82, 2, 4)
};

static const rp_note_t tg_pat1[] = {
    N(523, 262, 131, 1, 2), N(523, 262, 131, 0, 2),
    N(587, 294, 131, 2, 2), N(659, 330, 131, 0, 2),
    N(587, 294, 147, 1, 2), N(523, 262, 147, 0, 2),
    N(494, 247, 123, 2, 2), N(440, 220, 123, 0, 2),
    N(392, 196,  98, 1, 2), N(440, 220,  98, 0, 2),
    N(494, 247, 110, 2, 2), N(587, 294, 110, 0, 2),
    N(659, 330, 123, 1, 4), N(494, 247, 123, 2, 4)
};

static const rp_note_t tg_pat_win[] = {
    N(523, 262, 131, 1, 2), N(659, 330, 165, 0, 2),
    N(784, 392, 196, 2, 2), N(1047, 523, 262, 1, 6),
    N(0, 0, 0, 0, 4)
};

static const rp_pattern_t tg_race_pats[] = {
    { tg_pat0, 15 },
    { tg_pat1, 14 }
};
static const uint8_t tg_race_order[] = { 0, 0, 1, 0 };
static const rp_song_t tg_race_song = {
    tg_race_pats, 2, tg_race_order, 4, 164, 1
};

static const rp_pattern_t tg_win_pats[] = {
    { tg_pat_win, 5 }
};
static const uint8_t tg_win_order[] = { 0 };
static const rp_song_t tg_win_song = {
    tg_win_pats, 1, tg_win_order, 1, 140, 0
};

#endif
