#include "track.h"
#include "game.h"

static const uint8_t TRACK_SKY[NUM_TRACKS] = {
    0x21, /* USA    - bright desert blue */
    0x11, /* BRAZIL - vivid tropical sky */
    0x02, /* JAPAN  - deep twilight blue */
    0x22  /* ITALY  - warm Mediterranean blue */
};

/*
 * 4 tracks x 10 segments; every track sums to exactly 3600 world units.
 * Segment 0 and segment 9 start/end straight around the start/finish & pit area.
 */
static const TrackSegment TRACK_SEGS[NUM_TRACKS][TRACK_NUM_SEGS] = {
    /* 0: USA - Las Vegas */
    {
        {    0, 400,  0,  0 },
        {  400, 360,  3, -4 },
        {  760, 320,  0,  4 },
        { 1080, 420, -4,  0 },
        { 1500, 300,  2, -6 },
        { 1800, 380, -3,  6 },
        { 2180, 320,  4,  0 },
        { 2500, 360, -2, -4 },
        { 2860, 340,  3,  4 },
        { 3200, 400,  0,  0 }
    },
    /* 1: BRAZIL - Rio */
    {
        {    0, 340,  0,  2 },
        {  340, 320, -5, -8 },
        {  660, 300,  5,  6 },
        {  960, 340, -4, -6 },
        { 1300, 380,  3,  8 },
        { 1680, 360, -6,  0 },
        { 2040, 340,  5, -6 },
        { 2380, 380, -3,  4 },
        { 2760, 400,  2,  0 },
        { 3160, 440,  0,  0 }
    },
    /* 2: JAPAN - Tokyo */
    {
        {    0, 440,  0,  0 },
        {  440, 280,  6,  0 },
        {  720, 420,  0, -4 },
        { 1140, 260, -6,  4 },
        { 1400, 400,  4,  0 },
        { 1800, 300, -5, -4 },
        { 2100, 380,  5,  4 },
        { 2480, 320, -4,  0 },
        { 2800, 360,  2,  0 },
        { 3160, 440,  0,  0 }
    },
    /* 3: ITALY - Rome */
    {
        {    0, 380,  0,  0 },
        {  380, 340,  4, -4 },
        {  720, 340, -3,  4 },
        { 1060, 380,  5, -6 },
        { 1440, 360, -5,  6 },
        { 1800, 360,  2,  0 },
        { 2160, 340, -4, -4 },
        { 2500, 360,  4,  4 },
        { 2860, 340, -2,  0 },
        { 3200, 400,  0,  0 }
    }
};

void track_sample_smooth(uint8_t track_id, int32_t z_units,
                         int16_t *out_curve_fp, int16_t *out_hill_fp) {
    int32_t lap_z = z_units % TRACK_LEN_UNITS;
    if (lap_z < 0) lap_z += TRACK_LEN_UNITS;

    const TrackSegment *segs = TRACK_SEGS[track_id & 3u];
    int idx = TRACK_NUM_SEGS - 1;
    for (int i = 0; i < TRACK_NUM_SEGS; i++) {
        if (lap_z < (int32_t)(segs[i].start + segs[i].len)) {
            idx = i;
            break;
        }
    }

    int32_t local = lap_z - (int32_t)segs[idx].start;
    int16_t cur_c = (int16_t)segs[idx].curve;
    int16_t cur_h = (int16_t)segs[idx].hill;

    if (local < TRACK_BLEND_LEN) {
        int prev = (idx == 0) ? (TRACK_NUM_SEGS - 1) : (idx - 1);
        int16_t prev_c = (int16_t)segs[prev].curve;
        int16_t prev_h = (int16_t)segs[prev].hill;
        /* Fixed-point *16 interpolation over 64 units: (diff * 16 * local) / 64 = (diff * local) >> 2 */
        *out_curve_fp = (int16_t)((prev_c << 4) + (((cur_c - prev_c) * local) >> 2));
        *out_hill_fp  = (int16_t)((prev_h << 4) + (((cur_h - prev_h) * local) >> 2));
    } else {
        *out_curve_fp = (int16_t)(cur_c << 4);
        *out_hill_fp  = (int16_t)(cur_h << 4);
    }
}

void track_cursor_init(TrackCursor *tc, uint8_t track_id) {
    tc->segs = TRACK_SEGS[track_id & 3u];
    tc->idx = 0;
    tc->flat_lo = 0;
    tc->flat_len = 0;
    tc->flat_curve = 0;
    tc->flat_hill = 0;
}

void track_cursor_sample(TrackCursor *tc, int32_t lap_z, int32_t *out_c, int32_t *out_h) {
    const TrackSegment *segs = tc->segs;
    int idx = tc->idx;
    if (lap_z < (int32_t)segs[idx].start) idx = 0;
    while (idx < TRACK_NUM_SEGS - 1 &&
           lap_z >= (int32_t)(segs[idx].start + segs[idx].len)) idx++;
    tc->idx = idx;

    int32_t local = lap_z - (int32_t)segs[idx].start;
    int16_t cur_c = (int16_t)segs[idx].curve;
    int16_t cur_h = (int16_t)segs[idx].hill;
    if (local < TRACK_BLEND_LEN) {
        int prev = (idx == 0) ? (TRACK_NUM_SEGS - 1) : (idx - 1);
        int16_t prev_c = (int16_t)segs[prev].curve;
        int16_t prev_h = (int16_t)segs[prev].hill;
        *out_c = (prev_c << 4) + (mul_small(cur_c - prev_c, (uint32_t)local) >> 2);
        *out_h = (prev_h << 4) + (mul_small(cur_h - prev_h, (uint32_t)local) >> 2);
        return;
    }
    tc->flat_lo    = (int32_t)segs[idx].start + TRACK_BLEND_LEN;
    tc->flat_len   = (uint32_t)(segs[idx].len - TRACK_BLEND_LEN);
    tc->flat_curve = (int16_t)(cur_c << 4);
    tc->flat_hill  = (int16_t)(cur_h << 4);
    *out_c = tc->flat_curve;
    *out_h = tc->flat_hill;
}

uint8_t track_sky_color(uint8_t track_id) {
    return TRACK_SKY[track_id & 3u];
}

bool track_is_pit_z(int32_t lap_units) {
    return (lap_units >= PIT_START_U && lap_units <= PIT_END_U);
}

bool track_is_start_line(int32_t lap_units) {
    return (lap_units < 28 || lap_units >= (TRACK_LEN_UNITS - 20));
}
