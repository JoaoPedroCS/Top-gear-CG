#ifndef TOPGEAR_TRACK_H
#define TOPGEAR_TRACK_H

#include <stdint.h>
#include <stdbool.h>

#define TRACK_NUM_SEGS  10
#define TRACK_BLEND_LEN 64  /* Power of two for shift-only interpolation */

typedef struct {
    int16_t start;
    int16_t len;
    int8_t  curve; /* -6 (sharp left) .. +6 (sharp right) */
    int8_t  hill;  /* -8 (crest/up)   .. +8 (valley/down) */
} TrackSegment;

/* Sample smoothly interpolated curve*16 and hill*16 at world Z (in integer units). */
void    track_sample_smooth(uint8_t track_id, int32_t z_units,
                            int16_t *out_curve_fp, int16_t *out_hill_fp);

/*
 * Fast forward-only sampler for the renderer: lap_z must grow between calls
 * (a wrap back to a smaller lap_z is detected and restarts the scan).
 * No division/modulo per call, unlike track_sample_smooth().
 */
typedef struct {
    const TrackSegment *segs;
    int idx;
    int32_t  flat_lo;    /* lap_z range [flat_lo, flat_lo + flat_len) where ... */
    uint32_t flat_len;
    int16_t  flat_curve; /* ... curve and hill are constant */
    int16_t  flat_hill;
} TrackCursor;

void track_cursor_init(TrackCursor *tc, uint8_t track_id);
void track_cursor_sample(TrackCursor *tc, int32_t lap_z, int32_t *out_c, int32_t *out_h);

/* Inline fast path for the constant part of a segment (most road rows) */
static inline void track_cursor_sample_fast(TrackCursor *tc, int32_t lap_z,
                                            int32_t *out_c, int32_t *out_h) {
    if ((uint32_t)(lap_z - tc->flat_lo) < tc->flat_len) {
        *out_c = tc->flat_curve;
        *out_h = tc->flat_hill;
        return;
    }
    track_cursor_sample(tc, lap_z, out_c, out_h);
}

uint8_t track_sky_color(uint8_t track_id);
bool    track_is_pit_z(int32_t lap_units);
bool    track_is_start_line(int32_t lap_units);

#endif
