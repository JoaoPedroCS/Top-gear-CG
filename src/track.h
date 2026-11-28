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
    int16_t  flat_val;   /* ... the curve is constant */
} TrackCursor;

void    track_cursor_init(TrackCursor *tc, uint8_t track_id);
int16_t track_cursor_curve(TrackCursor *tc, int32_t lap_z);

/* Inline fast path for the constant part of a segment (most road rows) */
static inline int32_t track_cursor_curve_fast(TrackCursor *tc, int32_t lap_z) {
    if ((uint32_t)(lap_z - tc->flat_lo) < tc->flat_len) return tc->flat_val;
    return track_cursor_curve(tc, lap_z);
}

uint8_t track_sky_color(uint8_t track_id);
bool    track_is_pit_z(int32_t lap_units);
bool    track_is_start_line(int32_t lap_units);

#endif
