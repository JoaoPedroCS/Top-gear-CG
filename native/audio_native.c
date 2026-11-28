#define _POSIX_C_SOURCE 200809L

#include "riscplay_audio.h"
#include <dlfcn.h>
#include <pthread.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/*
 * Native Linux 4-channel APU synthesizer (Pulse 1, Pulse 2, Triangle, Noise)
 * dynamically loading libpulse-simple.so.0 at runtime (no -dev headers needed).
 */

#define AUDIO_RATE 44100u
#define CHUNK_SAMPLES 512

typedef struct {
    int format;
    uint32_t rate;
    uint8_t channels;
} pa_sample_spec_compat;

typedef void *(*pa_simple_new_fn)(const char *, const char *, int, const char *,
                                  const char *, const pa_sample_spec_compat *,
                                  const void *, const void *, int *);
typedef int   (*pa_simple_write_fn)(void *, const void *, size_t, int *);
typedef void  (*pa_simple_free_fn)(void *);

static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_t g_thread;
static int g_thread_started = 0;
static volatile int g_running = 0;
static volatile int g_muted = 0;

static void *g_dl = NULL;
static void *g_pa = NULL;
static pa_simple_write_fn g_pa_write = NULL;
static pa_simple_free_fn  g_pa_free  = NULL;

/* Channel oscillator state */
static uint16_t g_freq[3] = { 0, 0, 0 };
static uint8_t  g_vol[4]  = { 9, 7, 10, 9 };
static uint8_t  g_noise_type = 0;
static uint32_t g_phase[3] = { 0, 0, 0 };
static uint16_t g_lfsr = 1;
static uint32_t g_noise_cnt = 0;

/* Song v2 sequencer state */
static const rp_song_t *g_song = NULL;
static uint16_t g_order_idx = 0;
static uint16_t g_note_idx = 0;
static uint32_t g_step_rem_ms = 0;
static uint8_t  g_playing = 0;
static uint8_t  g_time_valid = 0;
static uint32_t g_last_ms = 0;

/* SFX override state */
static uint8_t  g_sfx_ch = 0; /* 0=none, 1=pulse2, 2=noise */
static uint16_t g_sfx_hz = 0;
static uint8_t  g_sfx_noise = 0;
static uint8_t  g_sfx_vol = 0;
static uint32_t g_sfx_rem_ms = 0;

static void apply_note(const rp_note_t *n) {
    g_freq[0] = n->frequency_hz[0];
    g_freq[1] = n->frequency_hz[1];
    g_freq[2] = n->frequency_hz[2];
    g_noise_type = n->noise;
    uint32_t bpm = (g_song && g_song->bpm > 0) ? g_song->bpm : 120u;
    uint32_t sixteenth_ms = 15000u / bpm;
    if (sixteenth_ms < 20u) sixteenth_ms = 20u;
    g_step_rem_ms = (uint32_t)n->units * sixteenth_ms;
}

static void *audio_worker(void *arg) {
    (void)arg;
    int16_t buf[CHUNK_SAMPLES];
    while (g_running) {
        pthread_mutex_lock(&g_lock);
        uint16_t f0 = g_freq[0];
        uint16_t f1 = (g_sfx_ch == 1 && g_sfx_rem_ms > 0) ? g_sfx_hz : g_freq[1];
        uint16_t f2 = g_freq[2];
        uint8_t  nz = (g_sfx_ch == 2 && g_sfx_rem_ms > 0) ? g_sfx_noise : g_noise_type;
        uint8_t  v0 = g_playing ? g_vol[0] : 0;
        uint8_t  v1 = (g_sfx_ch == 1 && g_sfx_rem_ms > 0) ? g_sfx_vol : (g_playing ? g_vol[1] : 0);
        uint8_t  v2 = g_playing ? g_vol[2] : 0;
        uint8_t  vn = (g_sfx_ch == 2 && g_sfx_rem_ms > 0) ? g_sfx_vol : (g_playing ? g_vol[3] : 0);
        int muted = g_muted;
        pthread_mutex_unlock(&g_lock);

        uint32_t inc0 = (uint32_t)(((uint64_t)f0 << 32) / AUDIO_RATE);
        uint32_t inc1 = (uint32_t)(((uint64_t)f1 << 32) / AUDIO_RATE);
        uint32_t inc2 = (uint32_t)(((uint64_t)f2 << 32) / AUDIO_RATE);
        uint32_t nper = (nz == 1) ? 16u : 4u;

        for (int i = 0; i < CHUNK_SAMPLES; i++) {
            if (muted) {
                buf[i] = 0;
                continue;
            }
            int32_t mix = 0;
            if (f0 && v0) {
                g_phase[0] += inc0;
                mix += ((g_phase[0] >> 31) ? 240 : -240) * (int32_t)v0;
            }
            if (f1 && v1) {
                g_phase[1] += inc1;
                mix += ((g_phase[1] >> 31) ? 220 : -220) * (int32_t)v1;
            }
            if (f2 && v2) {
                g_phase[2] += inc2;
                int32_t tri = (int32_t)((g_phase[2] >> 27) & 31u);
                tri = (tri < 16) ? tri : (31 - tri);
                mix += (tri - 8) * 34 * (int32_t)v2;
            }
            if (nz && vn) {
                if (++g_noise_cnt >= nper) {
                    g_noise_cnt = 0;
                    uint16_t bit = (uint16_t)((g_lfsr ^ (g_lfsr >> 1)) & 1u);
                    g_lfsr = (uint16_t)((g_lfsr >> 1) | (bit << 14));
                }
                mix += ((g_lfsr & 1u) ? 140 : -140) * (int32_t)vn;
            }
            if (mix > 30000) mix = 30000;
            if (mix < -30000) mix = -30000;
            buf[i] = (int16_t)mix;
        }

        if (g_pa && g_pa_write) {
            int err = 0;
            if (g_pa_write(g_pa, buf, sizeof(buf), &err) < 0) break;
        } else {
            break;
        }
    }
    return NULL;
}

void riscplay_audio_init(void) {
    if (g_thread_started) return;
    g_dl = dlopen("libpulse-simple.so.0", RTLD_LAZY);
    if (!g_dl) return;

    pa_simple_new_fn pnew = (pa_simple_new_fn)dlsym(g_dl, "pa_simple_new");
    g_pa_write = (pa_simple_write_fn)dlsym(g_dl, "pa_simple_write");
    g_pa_free  = (pa_simple_free_fn)dlsym(g_dl, "pa_simple_free");
    if (!pnew || !g_pa_write || !g_pa_free) return;

    /* PA_SAMPLE_S16LE = 3, PA_STREAM_PLAYBACK = 1 */
    pa_sample_spec_compat ss = { 3, AUDIO_RATE, 1 };
    int err = 0;
    g_pa = pnew(NULL, "Top Gear Riscplay", 1, NULL, "game-audio", &ss, NULL, NULL, &err);
    if (!g_pa) return;

    g_running = 1;
    if (pthread_create(&g_thread, NULL, audio_worker, NULL) == 0) {
        g_thread_started = 1;
    } else {
        g_running = 0;
    }
}

void native_audio_shutdown(void) {
    g_running = 0;
    if (g_thread_started) {
        pthread_join(g_thread, NULL);
        g_thread_started = 0;
    }
    if (g_pa && g_pa_free) {
        g_pa_free(g_pa);
        g_pa = NULL;
    }
    if (g_dl) {
        dlclose(g_dl);
        g_dl = NULL;
    }
}

void native_audio_toggle_mute(void) {
    pthread_mutex_lock(&g_lock);
    g_muted ^= 1;
    pthread_mutex_unlock(&g_lock);
}

void riscplay_audio_stop(void) {
    pthread_mutex_lock(&g_lock);
    g_playing = 0;
    g_song = NULL;
    g_freq[0] = g_freq[1] = g_freq[2] = 0;
    g_noise_type = 0;
    pthread_mutex_unlock(&g_lock);
}

void riscplay_audio_play_song(const rp_song_t *song) {
    pthread_mutex_lock(&g_lock);
    g_song = song;
    g_order_idx = 0;
    g_note_idx = 0;
    g_playing = (song && song->order_count > 0 && song->pattern_count > 0) ? 1 : 0;
    if (g_playing) {
        uint8_t pat = song->order[0];
        if (pat < song->pattern_count && song->patterns[pat].count > 0) {
            apply_note(&song->patterns[pat].notes[0]);
        } else {
            g_playing = 0;
        }
    }
    pthread_mutex_unlock(&g_lock);
}

void riscplay_audio_update_ms(uint32_t elapsed_ms) {
    pthread_mutex_lock(&g_lock);
    if (g_sfx_rem_ms > 0) {
        if (elapsed_ms >= g_sfx_rem_ms) {
            g_sfx_rem_ms = 0;
            g_sfx_ch = 0;
        } else {
            g_sfx_rem_ms -= elapsed_ms;
        }
    }
    if (g_playing && g_song) {
        uint32_t rem = elapsed_ms;
        while (rem > 0 && g_playing) {
            if (rem < g_step_rem_ms) {
                g_step_rem_ms -= rem;
                rem = 0;
            } else {
                rem -= g_step_rem_ms;
                uint8_t pat_id = g_song->order[g_order_idx];
                const rp_pattern_t *pat = &g_song->patterns[pat_id];
                g_note_idx++;
                if (g_note_idx >= pat->count) {
                    g_note_idx = 0;
                    g_order_idx++;
                    if (g_order_idx >= g_song->order_count) {
                        if (g_song->loop) {
                            g_order_idx = 0;
                        } else {
                            g_playing = 0;
                            g_freq[0] = g_freq[1] = g_freq[2] = 0;
                            g_noise_type = 0;
                            break;
                        }
                    }
                    pat_id = g_song->order[g_order_idx];
                    pat = &g_song->patterns[pat_id];
                }
                apply_note(&pat->notes[g_note_idx]);
            }
        }
    }
    pthread_mutex_unlock(&g_lock);
}

void riscplay_audio_update_time(uint32_t now_ms) {
    if (!g_time_valid) {
        g_last_ms = now_ms;
        g_time_valid = 1;
        riscplay_audio_update_ms(0);
        return;
    }
    uint32_t elapsed = now_ms - g_last_ms;
    g_last_ms = now_ms;
    if (elapsed > 250u) elapsed = 250u;
    riscplay_audio_update_ms(elapsed);
}

void riscplay_audio_sfx_tone(uint16_t hz, uint16_t duration_ms, uint8_t volume) {
    pthread_mutex_lock(&g_lock);
    g_sfx_ch = 1;
    g_sfx_hz = hz;
    g_sfx_vol = volume;
    g_sfx_rem_ms = duration_ms;
    pthread_mutex_unlock(&g_lock);
}

void riscplay_audio_sfx_noise(uint8_t type, uint16_t duration_ms, uint8_t volume) {
    pthread_mutex_lock(&g_lock);
    g_sfx_ch = 2;
    g_sfx_noise = type ? type : 1;
    g_sfx_vol = volume;
    g_sfx_rem_ms = duration_ms;
    pthread_mutex_unlock(&g_lock);
}

void riscplay_audio_sfx_stop(void) {
    pthread_mutex_lock(&g_lock);
    g_sfx_ch = 0;
    g_sfx_rem_ms = 0;
    pthread_mutex_unlock(&g_lock);
}

uint8_t riscplay_audio_sfx_active(void) { return g_sfx_rem_ms > 0 ? 1 : 0; }
uint8_t riscplay_audio_is_playing(void) { return g_playing; }
void riscplay_audio_set_volume(uint8_t ch, uint8_t v) { if (ch < 4) g_vol[ch] = v & 15u; }
void riscplay_audio_set_duty(uint8_t ch, uint8_t d) { (void)ch; (void)d; }
void riscplay_audio_set_adsr(uint8_t ch, uint8_t a, uint8_t d, uint8_t s, uint8_t r) { (void)ch;(void)a;(void)d;(void)s;(void)r; }
void riscplay_audio_note_on(uint8_t ch, uint16_t hz) { if (ch < 3) g_freq[ch] = hz; }
void riscplay_audio_note_off(uint8_t ch) { if (ch < 3) g_freq[ch] = 0; }
void riscplay_audio_noise(uint8_t t) { g_noise_type = t; }
/* Like the SDK: silences the channels but keeps the song, so a pause can resume
   it (the next note restores the voices). */
void riscplay_audio_all_off(void) {
    pthread_mutex_lock(&g_lock);
    g_freq[0] = g_freq[1] = g_freq[2] = 0;
    g_noise_type = 0;
    pthread_mutex_unlock(&g_lock);
    riscplay_audio_sfx_stop();
}
void riscplay_audio_play(const rp_music_step_t *s, uint32_t c, uint8_t l) { (void)s;(void)c;(void)l; }
void riscplay_audio_update(void) {}
