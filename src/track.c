#include "track.h"
#include "game.h"

static const uint8_t TRACK_SKY[NUM_TRACKS] = {
    0x21, /* USA    - bright desert blue */
    0x11, /* BRAZIL - vivid tropical sky */
    0x02, /* JAPAN  - deep twilight blue */
    0x22  /* ITALY  - warm Mediterranean blue */
};

/*
 * 4 tracks x 20 segments {length / 16, curve, hill}; every track sums to exactly
 * 9600 world units. Heavy corners (5-6) always follow a straight, so the warning
 * has room. Segment 0 and the last one are straight (start/finish and pit).
 */
static const TrackSegment TRACK_SEGS[NUM_TRACKS][TRACK_NUM_SEGS] = {
    /* 0: USA - Las Vegas */
    {
        { 32,  0,  0}, { 28,  2, -4}, { 30,  0,  4}, { 30,  4,  0}, { 28,  0,  0},
        { 32, -3, -4}, { 30,  0,  6}, { 30, -6,  0}, { 30,  0,  0}, { 28,  2,  0},
        { 30,  3, -4}, { 30,  0,  0}, { 28,  5,  0}, { 28,  0,  4}, { 30, -2,  0},
        { 28, -4,  4}, { 28,  0,  0}, { 28,  1,  0}, { 32, -1,  0}, { 40,  0,  0}
    },
    /* 1: BRAZIL - Rio */
    {
        { 28,  0,  2}, { 28, -3, -8}, { 27,  0,  6}, { 30,  5,  0}, { 29,  0, -6},
        { 28, -4,  8}, { 28,  3,  0}, { 31,  0,  0}, { 28, -6, -6}, { 27,  0,  6},
        { 32,  2, -8}, { 28,  4,  4}, { 29,  0,  0}, { 28, -5,  0}, { 29,  0,  6},
        { 28,  3, -4}, { 30, -2,  4}, { 27,  0,  0}, { 36,  1,  0}, { 49,  0,  0}
    },
    /* 2: JAPAN - Tokyo */
    {
        { 32,  0,  0}, { 28,  3,  0}, { 27,  0, -4}, { 28, -6,  0}, { 27,  0,  4},
        { 28,  4,  0}, { 28, -4, -4}, { 29,  0,  0}, { 28,  5,  0}, { 29,  0,  4},
        { 32, -2,  0}, { 28,  3,  0}, { 28, -3, -4}, { 33,  0,  4}, { 28, -5,  0},
        { 27,  0,  0}, { 30,  2,  0}, { 28, -4,  4}, { 33,  0,  0}, { 49,  0,  0}
    },
    /* 3: ITALY - Rome */
    {
        { 30,  0,  0}, { 30,  2, -4}, { 28,  4,  4}, { 30,  0,  0}, { 28, -5, -6},
        { 27,  0,  6}, { 30,  3,  0}, { 28, -3, -4}, { 28,  1,  4}, { 31,  0,  0},
        { 28,  6,  0}, { 27,  0, -4}, { 32, -4,  4}, { 28, -2,  0}, { 28,  3,  4},
        { 29,  0,  0}, { 28, -6,  0}, { 27,  0,  0}, { 34,  1,  0}, { 49,  0,  0}
    }
};

const TrackSegment *track_segments(uint8_t track_id) {
    return TRACK_SEGS[track_id & 3u];
}

/* Index of the segment holding lap_z (0..TRACK_LEN_UNITS-1) and where it starts */
__attribute__((noinline))
int track_find_segment(const TrackSegment *segs, int32_t lap_z, int32_t *out_start) {
    int32_t start = 0;
    int idx = 0;
    while (idx < TRACK_NUM_SEGS - 1 && lap_z >= start + SEG_LEN(segs[idx])) {
        start += SEG_LEN(segs[idx]);
        idx++;
    }
    *out_start = start;
    return idx;
}

int track_props_at(uint8_t track_id, int32_t world_u, int32_t lap_u) {
    int left = (world_u & (TREE_STEP_U - 1)) ? PROP_NONE : PROP_TREE;
    int right = left;

    /* Braking markers: the 3 slots before a corner, on its outside */
    const TrackSegment *segs = TRACK_SEGS[track_id & 3u];
    int32_t start;
    int idx = track_find_segment(segs, lap_u, &start);
    if (start + SEG_LEN(segs[idx]) - lap_u <= 3 * PROP_STEP_U) {
        int c = segs[(idx == TRACK_NUM_SEGS - 1) ? 0 : idx + 1].curve;
        if (c >= SHARP_WARN) left = PROP_SIGN;
        else if (c <= -SHARP_WARN) right = PROP_SIGN;
    }

    if (lap_u >= PIT_START_U - 256 && lap_u <= PIT_END_U) right = PROP_NONE;
    return left | (right << 2);
}

void track_cursor_init(TrackCursor *tc, uint8_t track_id) {
    tc->segs = TRACK_SEGS[track_id & 3u];
    tc->idx = 0;
    tc->start = 0;
    tc->flat_lo = 0;
    tc->flat_len = 0;
    tc->flat_curve = 0;
    tc->flat_hill = 0;
}

void track_cursor_sample(TrackCursor *tc, int32_t lap_z, int32_t *out_c, int32_t *out_h) {
    const TrackSegment *segs = tc->segs;
    int idx = tc->idx;
    int32_t start = tc->start;
    if (lap_z < start) { idx = 0; start = 0; }
    while (idx < TRACK_NUM_SEGS - 1 && lap_z >= start + SEG_LEN(segs[idx])) {
        start += SEG_LEN(segs[idx]);
        idx++;
    }
    tc->idx = idx;
    tc->start = start;

    int32_t local = lap_z - start;
    int16_t cur_c = (int16_t)segs[idx].curve;
    int16_t cur_h = (int16_t)segs[idx].hill;
    if (local < TRACK_BLEND_LEN) {
        int prev = (idx == 0) ? (TRACK_NUM_SEGS - 1) : (idx - 1);
        int16_t prev_c = (int16_t)segs[prev].curve;
        int16_t prev_h = (int16_t)segs[prev].hill;
        *out_c = (prev_c << 4) + (((cur_c - prev_c) * local) >> 3);
        *out_h = (prev_h << 4) + (((cur_h - prev_h) * local) >> 3);
        return;
    }
    tc->flat_lo    = start + TRACK_BLEND_LEN;
    tc->flat_len   = (uint32_t)(SEG_LEN(segs[idx]) - TRACK_BLEND_LEN);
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

void track_sample_smooth(uint8_t track_id, int32_t z_units,
                         int16_t *out_curve_fp, int16_t *out_hill_fp) {
    int32_t lap_z = z_units % TRACK_LEN_UNITS;
    if (lap_z < 0) lap_z += TRACK_LEN_UNITS;

    TrackCursor tc;
    int32_t curve, hill;
    track_cursor_init(&tc, track_id);
    track_cursor_sample(&tc, lap_z, &curve, &hill);
    *out_curve_fp = (int16_t)curve;
    *out_hill_fp  = (int16_t)hill;
}
