/* Smaller code: the 32 KiB program RAM is the tightest budget of this game */
#pragma GCC optimize ("no-tree-loop-im", "no-move-loop-invariants", "no-caller-saves", "no-tree-pre", "no-tree-forwprop")
#include "game.h"
#include "track.h"
#include "riscplay_audio.h"
#include "music.h"

GameCtx g;

const CarSpec CAR_SPECS[NUM_CARS] = {
    { 490,  9, 10, 5 }, /* Red    - Cannibal   (balanced fast) */
    { 470, 11, 12, 5 }, /* White  - Sidewinder (quick accel & grip) */
    { 515,  8,  9, 6 }, /* Purple - Razor      (top speed) */
    { 465, 10, 11, 4 }  /* Blue   - Weasel     (fuel economy & grip) */
};

static const int16_t RIVAL_LANES[3] = { -64, 0, 64 };
/* Cruise speed per rival (kept in a narrow band so 5 rivals stay catchable) */
static const int16_t RIVAL_PACE[MAX_RIVALS] = { 444, 456, 468, 450, 462 };

/* Safe w per sharpness for the red car: |curve * 16| * w = 110592 at the limit */
static const int16_t CORNER_W[7] = { W_FREE, 6912, 3456, 2304, 1728, 1382, 1152 };
/* Grip of each car: bonus on the safe w (/32) and the matching cut of the load (/32) */
static const int8_t GRIP_W_ADJ[NUM_CARS]    = { 0, 5, -2, 2 };
static const int8_t GRIP_LOAD_ADJ[NUM_CARS] = { 0, 4, -2, 2 };

/* a * adj for a small signed adj */
static int32_t scale_adj(int32_t a, int adj) {
    return (adj < 0) ? -((a) * ((-adj))) : ((a) * (adj));
}

int32_t drive_corner_w(uint8_t car, int sharp) {
    int32_t w = CORNER_W[sharp];
    return w + (scale_adj(w, GRIP_W_ADJ[car]) >> 5);
}

static __attribute__((noinline)) int32_t speed_w(int32_t speed) {
    int32_t v = speed >> 3;
    if (v < 0) v = 0;
    return ((v) * (v));
}

static int32_t corner_limit(uint8_t car, int curve, int trim, int32_t dist, int decel,
                            bool boost) {
    int sharp = (curve < 0) ? -curve : curve;
    if (sharp < 2) return W_FREE;
    int32_t w = drive_corner_w(car, sharp);
    if (boost) w += w >> NITRO_GRIP_SHIFT;
    w -= ((w) * (trim)) >> 6;
    return w + (dist > 0 ? ((dist) * ((decel << 1))) : 0);
}

int32_t drive_allow_w(uint8_t car, uint8_t track, int32_t lap_u, int trim, int decel,
                      int32_t nitro_reach) {
    /*
     * Start at the segment half a transition behind: the corner just left still
     * pulls until then. A corner is at full strength around the middle of its
     * transition, so `dist` is measured to there.
     */
    int32_t from = lap_u - (TRACK_BLEND_LEN >> 1);
    if (from < 0) from += TRACK_LEN_UNITS;
    if (from >= TRACK_LEN_UNITS) from -= TRACK_LEN_UNITS;
    const TrackSegment *segs = track_segments(track);
    int32_t start;
    int idx = track_find_segment(segs, from, &start);
    int32_t allow = W_FREE;

    /* braking from nitro speed to the slowest corner takes under 400 units */
    while (start - from < LOOKAHEAD_U) {
        int32_t w = corner_limit(car, segs[idx].curve, trim, start - from, decel,
                                 start - from <= nitro_reach);
        if (w < allow) allow = w;
        start += SEG_LEN(segs[idx]);
        if (++idx == TRACK_NUM_SEGS) idx = 0;
    }
    return allow;
}

/* How far ahead the player's remaining nitro (minus a margin) will still be on */
static __attribute__((noinline)) int32_t player_nitro_reach(void) {
    int32_t left = (int32_t)g.nitro_timer - NITRO_MARGIN;
    return (left > 0) ? ((left * (g.speed >> 3)) >> 3) : NO_NITRO;
}

/* HUD corner warning: which corner is coming and whether braking must start now */
static void update_warning(int32_t lap_u) {
    const TrackSegment *segs = track_segments(g.sel_track);
    int32_t start;
    int idx = track_find_segment(segs, lap_u, &start);
    int32_t react = ((g.speed >> 4) * (3));            /* ~0.4 s of travel */
    bool brake_now = g.speed > 150 && speed_w(g.speed) >
                     drive_allow_w(g.sel_car, g.sel_track, lap_u + react, 0, BRAKE_STEP,
                                   player_nitro_reach());

    g.warn_level = 0;
    while (start - lap_u <= WARN_AHEAD_U) {
        int c = segs[idx].curve;
        bool ahead = start + (TRACK_BLEND_LEN >> 1) > lap_u;
        if ((c >= SHARP_WARN || c <= -SHARP_WARN) &&
            (ahead || (brake_now && speed_w(g.speed) >
                       drive_corner_w(g.sel_car, c > 0 ? c : -c)))) {
            g.warn_level = brake_now ? 2 : 1;
            g.warn_dir = (c > 0) ? 1 : -1;
            g.warn_sharp = (uint8_t)(c > 0 ? c : -c);
            return;
        }
        start += SEG_LEN(segs[idx]);
        if (++idx == TRACK_NUM_SEGS) idx = 0;
    }
}

static bool in_wall_section(int32_t lap_u) {
    return lap_u >= PIT_WALL_START_U && lap_u < PIT_WALL_END_U;
}

/* The divider cannot be crossed: x stays on the side where it was (prev_x) */
static int16_t pit_wall_clamp(int16_t prev_x, int16_t x) {
    if (prev_x > PIT_DIVIDER_X) return (x < PIT_LANE_MIN_X) ? PIT_LANE_MIN_X : x;
    return (x > PIT_ROAD_MAX_X) ? PIT_ROAD_MAX_X : x;
}

static int16_t approach(int16_t v, int16_t target, int16_t step) {
    if (v < target) { v += step; if (v > target) v = target; }
    else if (v > target) { v -= step; if (v < target) v = target; }
    return v;
}

/* Rival pit strategy: decide before the zone, refuel while driving, merge back */
static void rival_pit_update(Rival *rv, int32_t lap_u) {
    switch (rv->pit_state) {
    case PIT_NONE:
        if (lap_u >= PIT_START_U - 320 && lap_u < PIT_START_U - 200) {
            bool last_lap = rv->z >= ((TRACK_LEN) * ((g.total_laps - 1)));
            if (rv->fuel < (last_lap ? RIVAL_LAST_FUEL : RIVAL_PIT_FUEL))
                rv->pit_state = PIT_ENTERING;
        }
        break;
    case PIT_ENTERING:
        /* move to the road edge first, then into the lane through the open ramp */
        rv->target_x = (lap_u >= PIT_START_U) ? PIT_LANE_X : 100;
        if (lap_u >= PIT_START_U && rv->x > PIT_DIVIDER_X) {
            rv->pit_state = PIT_REFUELING;
        } else if (in_wall_section(lap_u) && rv->x <= PIT_DIVIDER_X) {
            rv->pit_state = PIT_EXITING;            /* missed the entrance */
        }
        break;
    case PIT_REFUELING:
        rv->target_x = PIT_LANE_X;
        rv->fuel += PIT_REFUEL;
        if (rv->fuel > 1000) rv->fuel = 1000;
        if (lap_u >= PIT_WALL_END_U || lap_u < PIT_START_U) rv->pit_state = PIT_EXITING;
        break;
    default:
        rv->target_x = 64;
        if (rv->x <= 100) {
            rv->pit_state = PIT_NONE;
            rv->lane_timer = 60;
        }
        break;
    }
}

static void trigger_bubble(uint8_t id, uint16_t frames) {
    g.bubble_id = id;
    g.bubble_timer = frames;
}

static __attribute__((noinline)) void crash_feedback(void) {
    g.hit_cooldown = HIT_TICKS;
    trigger_bubble(2, 85);
    riscplay_audio_sfx_noise(2, 160, 12);
}

static __attribute__((noinline)) void tick_noise(uint32_t mask, uint8_t type,
                                                 uint16_t ms, uint8_t vol) {
    if ((g.tick & mask) == 0) riscplay_audio_sfx_noise(type, ms, vol);
}

void game_init(void) {
    g.state = STATE_TITLE;
    g.sel_car = 0;
    g.sel_track = 0;
    g.assist = 1;
    g.menu_row = MENU_CAR;
    g.total_laps = DEFAULT_LAPS;
    g.num_rivals = DEFAULT_RIVALS;
    g.prev_btn = 0;
    g.frame = 0;
    g.tick = 0;
    g.pend_edge = 0;
    g.audio_rem = 0;
    g.fps = 0;
    g.fps_frames = 0;
    g.fps_last_cs = hw_read_time_cs();
    g.braking = 0;
    g.sliding = 0;
    g.draft = 0;
}

void game_start_race(void) {
    g.state = STATE_COUNT;
    g.count_timer = 90;
    g.player_z = 0;
    g.player_x = -48;
    g.speed = 0;
    g.steer = 0;
    g.lat_vel = 0;
    g.horizon_fp = 0;
    g.gear = 1;
    g.nitros = 3;
    g.nitro_timer = 0;
    g.fuel = 1000;
    g.lap = 1;
    g.pos = (uint8_t)(g.num_rivals + 1);
    g.finish_pos = g.pos;
    g.race_start_cs = 0;
    g.race_time_cs = 0;
    g.lap_start_cs = 0;
    g.best_lap_cs = 0;
    g.menu_sel = 0;
    g.hit_cooldown = 0;
    g.prop_hit = 0;
    g.bubble_timer = 0;
    g.in_pit = 0;
    g.braking = 0;
    g.sliding = 0;
    g.squeal = 0;
    g.draft = 0;
    g.lat_rem = 0;
    g.warn_level = 0;

    uint8_t cid = 0;
    for (int i = 0; i < g.num_rivals; i++) {
        if (cid == g.sel_car) cid = (uint8_t)((cid + 1) & 3);
        g.rivals[i].car_id = cid;
        cid = (uint8_t)((cid + 1) & 3);
        /* Starting grid: rivals line up just ahead of the player's car */
        g.rivals[i].z = (int32_t)(44 + i * 60) << 4;
        g.rivals[i].x = (i & 1) ? -56 : 56;
        g.rivals[i].target_x = g.rivals[i].x;
        g.rivals[i].lane_timer = (uint8_t)(75 + i * 35);
        g.rivals[i].speed = (int16_t)(330 + i * 24);
        g.rivals[i].fuel = 1000;
        g.rivals[i].pit_state = PIT_NONE;
        g.rivals[i].finish_cs = 0;
    }

    riscplay_audio_stop();
    riscplay_audio_sfx_tone(440, 120, 11);
}

/* One menu value: moves by dir (-1/+1); cars/tracks wrap, counters saturate */
static void menu_change(int dir) {
    switch (g.menu_row) {
    case MENU_CAR:   g.sel_car   = (uint8_t)((g.sel_car + dir) & 3);   break;
    case MENU_TRACK: g.sel_track = (uint8_t)((g.sel_track + dir) & 3); break;
    case MENU_LAPS: {
        int v = g.total_laps + dir;
        if (v >= 1 && v <= MAX_LAPS) g.total_laps = (uint8_t)v;
        break;
    }
    case MENU_RIVALS: {
        int v = g.num_rivals + dir;
        if (v >= 1 && v <= MAX_RIVALS) g.num_rivals = (uint8_t)v;
        break;
    }
    default:         g.assist ^= 1; break;
    }
    riscplay_audio_sfx_tone(dir > 0 ? 580 : 520, 50, 9);
}

void game_update_title(uint32_t edge) {
    if (BTN_UP(edge)) {
        g.menu_row = (uint8_t)(g.menu_row ? g.menu_row - 1 : MENU_ROWS - 1);
        riscplay_audio_sfx_tone(660, 40, 8);
    }
    if (BTN_DOWN(edge)) {
        g.menu_row = (uint8_t)((g.menu_row + 1 < MENU_ROWS) ? g.menu_row + 1 : 0);
        riscplay_audio_sfx_tone(620, 40, 8);
    }
    if (BTN_LEFT(edge))  menu_change(-1);
    if (BTN_RIGHT(edge)) menu_change(1);
    if (BTN_X(edge)) {
        game_start_race();
    }
}

static void update_horizon(int16_t cur_curve_fp) {
    /* Smooth parallax scroll: right curve (positive) scrolls background left (increases offset) */
    int32_t scroll = (((int32_t)cur_curve_fp * (int32_t)(g.speed >> 4)) >> 4) + ((int32_t)g.steer >> 1);
    g.horizon_fp += scroll;
    while (g.horizon_fp < 0)               g.horizon_fp += HORIZON_WRAP_FP;
    while (g.horizon_fp >= HORIZON_WRAP_FP) g.horizon_fp -= HORIZON_WRAP_FP;
}

/* Z of the finish line of the whole race */
static int32_t race_goal_z(void) {
    return ((TRACK_LEN) * (g.total_laps));
}

/*
 * Final classification, computed once when the player takes the flag. Rivals
 * still on track get an estimated time from their remaining distance and speed.
 */
static void close_standings(void) {
    uint32_t player_cs = g.race_time_cs;
    for (int i = 0; i < g.num_rivals; i++) {
        Rival *rv = &g.rivals[i];
        if (rv->finish_cs) continue;
        int32_t left = race_goal_z() - rv->z;
        int32_t spd = (rv->speed > 200) ? rv->speed : 200;
        int32_t ticks = left / (spd >> 2);
        rv->finish_cs = player_cs + (uint32_t)((ticks * 10) / 3) + 1u;
    }

    int n = 0;
    for (int id = 0; id <= g.num_rivals; id++) {          /* insertion sort */
        bool is_player = (id == g.num_rivals);
        uint32_t t = is_player ? player_cs : g.rivals[id].finish_cs;
        int at = n++;
        while (at > 0) {
            uint8_t prev = g.result_order[at - 1];
            uint32_t pt = (prev == RESULT_PLAYER) ? player_cs : g.rivals[prev].finish_cs;
            /* a tie goes to the rival (it was already past the line) */
            if (pt < t || (pt == t && !(prev == RESULT_PLAYER && !is_player))) break;
            g.result_order[at] = prev;
            at--;
        }
        g.result_order[at] = is_player ? RESULT_PLAYER : (uint8_t)id;
    }
    for (int i = 0; i < n; i++) {
        if (g.result_order[i] == RESULT_PLAYER) g.finish_pos = (uint8_t)(i + 1);
    }
}

void game_update_race(uint32_t btn, uint32_t edge) {
    const CarSpec *spec = &CAR_SPECS[g.sel_car];

    if (BTN_L2(edge)) {
        g.paused_from = g.state;
        g.state = STATE_PAUSE;
        g.menu_sel = PAUSE_CONTINUE;
        g.pause_start_cs = hw_read_time_cs();
        riscplay_audio_sfx_stop();
        riscplay_audio_all_off();   /* main.c also stops the music clock */
        return;
    }

    /* Starting lights countdown (3 - 2 - 1 - GO!) */
    if (g.state == STATE_COUNT) {
        if (g.count_timer > 0) {
            g.count_timer--;
            if (g.count_timer == 60 || g.count_timer == 30) {
                riscplay_audio_sfx_tone(520, 110, 11);
            } else if (g.count_timer == 0) {
                g.state = STATE_RACE;
                g.race_start_cs = hw_read_time_cs();
                trigger_bubble(0, 70); /* "GO!" only when lights turn green */
                riscplay_audio_sfx_tone(880, 220, 13);
                riscplay_audio_play_song(&tg_race_song);
                riscplay_audio_update_ms(1);
            }
        }
        return;
    }

    g.race_time_cs = hw_read_time_cs() - g.race_start_cs;
    if (g.bubble_timer > 0) g.bubble_timer--;
    if (g.hit_cooldown > 0) g.hit_cooldown--;

    /* Automatic gearbox */
    uint8_t target_g = (uint8_t)(1 + (g.speed / 95));
    g.gear = (target_g > 5) ? 5 : target_g;

    /* Nitro boost */
    if ((BTN_TRIANGLE(edge) || BTN_R2(edge)) &&
        g.nitros > 0 && g.nitro_timer == 0 && g.fuel > 40) {
        g.nitros--;
        g.nitro_timer = 110;
        trigger_bubble(1, 75);
        riscplay_audio_sfx_noise(1, 180, 11);
    }

    /* Smooth track curvature & slope at player's exact Z */
    int32_t from_u = (g.player_z % TRACK_LEN) >> 4;
    int16_t cur_curve_fp = 0, cur_hill_fp = 0;
    track_sample_smooth(g.sel_track, from_u, &cur_curve_fp, &cur_hill_fp);

    /* Max speed calculation */
    int16_t max_spd = spec->max_speed;
    if (g.nitro_timer > 0) {
        g.nitro_timer--;
        max_spd += 120;
    }
    /* Hills affect top speed: uphill (cur_hill_fp < 0) slows, downhill boosts */
    max_spd += (int16_t)(cur_hill_fp >> 2) + (int16_t)g.draft;
    if (g.fuel <= 0) {
        max_spd = 110;
    }

    /* Throttle & brake (accept both X and UP for comfortable keyboard play) */
    bool accel = (BTN_X(btn) || BTN_UP(btn));
    bool brake = (BTN_SQUARE(btn) || BTN_CIRCLE(btn) || BTN_DOWN(btn));
    g.braking = (brake && g.speed > 0) ? 1 : 0;
    int16_t slope_acc = (int16_t)(cur_hill_fp >> 6);
    int16_t before = g.speed;

    if (brake) {
        g.speed -= BRAKE_STEP;
    } else if (accel) {
        int16_t boost = (g.nitro_timer > 0) ? 7 : 0;
        int16_t drag = (int16_t)(g.speed >> 6);
        int16_t gain = (int16_t)(spec->accel + boost + slope_acc - drag);
        if (gain < 1) gain = 1;
        g.speed += gain;
    } else {
        g.speed += (int16_t)(-4 + slope_acc);
    }

    /* Brake assist: lifts or brakes so that every corner ahead can be made.
       It never steers, and its braking does not cost cornering grip. */
    if (g.assist && !brake && !g.in_pit) {
        int32_t allow = drive_allow_w(g.sel_car, g.sel_track, from_u,
                                      ASSIST_TRIM, ASSIST_PLAN_DECEL,
                                      player_nitro_reach());
        if (speed_w(g.speed) > allow) {
            if (speed_w(before) > allow) {
                g.speed = (int16_t)(before - (speed_w(before - 24) > allow ?
                                              BRAKE_STEP : ASSIST_BRAKE_STEP));
                g.braking = 1;
            } else if (g.speed > before) {
                g.speed = before;
            }
        }
    }

    /* Offroad drag & curb rumble (beyond +-124 / +-112, unless inside pit lane or pit ramp) */
    bool offroad = (g.player_x < -124 || g.player_x > 124);
    bool on_grass = offroad && !g.in_pit &&
                    !(g.player_x > 124 && track_is_pit_z(from_u));
    if (on_grass && g.speed > 170) {
        g.speed -= 9;
    } else if (!offroad && !g.in_pit && (g.player_x < -112 || g.player_x > 112) && g.speed > 300) {
        g.speed -= 1;
        tick_noise(7u, 2, 30, 5);
    }

    if (g.speed < 0) g.speed = 0;
    if (g.speed > max_spd) g.speed -= 6;

    int16_t prev_x = g.player_x;

    /* Steering builds slower at high speed and centres quickly: taps = small corrections */
    int16_t want = 0;
    if (BTN_LEFT(btn))  want -= STEER_MAX;
    if (BTN_RIGHT(btn)) want += STEER_MAX;
    bool turning_in = (want > 0 && g.steer >= 0) || (want < 0 && g.steer <= 0);
    g.steer = approach(g.steer, want, turning_in ? (g.speed > 320 ? 2 : 3) : 4);

    /*
     * One grip limit: the outward push grows with speed squared. Under the limit
     * the steering wins; over it the front tyres give up and the car runs wide.
     */
    int32_t cmag = (cur_curve_fp < 0) ? -cur_curve_fp : cur_curve_fp;
    int32_t load = ((speed_w(g.speed)) * (cmag));
    load -= scale_adj(load >> 5, GRIP_LOAD_ADJ[g.sel_car]);
    if (g.nitro_timer > 0) load -= load >> NITRO_GRIP_SHIFT;
    int32_t push = load >> 12;

    int32_t grip_push = brake ? BRAKE_GRIP_PUSH : GRIP_PUSH;
    int32_t auth = brake ? BRAKE_STEER_AUTH : STEER_AUTH;
    int32_t excess = push - grip_push;
    g.sliding = (excess > 0 && g.speed > 150) ? 1 : 0;
    g.squeal = (!g.sliding && push >= GRIP_SQUEAL - (GRIP_PUSH - grip_push) &&
                g.speed > 150) ? 1 : 0;
    if (excess > 0) {
        auth -= excess << 1;
        if (auth < 8) auth = 8;
    }
    if (push > GRIP_PUSH_MAX) push = GRIP_PUSH_MAX;

    int32_t spd_scale = (g.speed >= 128) ? 128 : g.speed;
    int32_t steer_mag = (g.steer < 0) ? -g.steer : g.steer;
    int32_t turn = ((((auth) * (steer_mag))) * (spd_scale)) >> 11;
    if (g.steer < 0) turn = -turn;
    if (on_grass) turn >>= 1;

    int32_t target = turn - ((cur_curve_fp < 0) ? -push : push);
    g.lat_vel += (int16_t)((target - g.lat_vel) >> 1);
    int32_t moved = (int32_t)g.lat_vel + g.lat_rem;
    g.lat_rem = (uint8_t)(moved & 3);
    g.player_x += (int16_t)(moved >> 2);
    if (g.player_x < -CAR_MAX_X) { g.player_x = -CAR_MAX_X; g.lat_vel = 0; }
    if (g.player_x >  CAR_MAX_X) { g.player_x =  CAR_MAX_X; g.lat_vel = 0; }

    /* Understeer scrubs speed, so lifting off or sliding always brings grip back */
    if (g.sliding) {
        g.speed -= (int16_t)(1 + (excess >> 3));
        if (g.speed < 0) g.speed = 0;
        tick_noise(3u, 1, 70, 9);
    } else if (g.squeal) {
        tick_noise(7u, 1, 30, 4);
    }

    update_horizon(cur_curve_fp);

    /* Advance along track */
    g.player_z += (g.speed >> 2);

    /* Fuel consumption (a full tank lasts about 2 laps -> strategic pit stop!) */
    if (g.speed > 20 && (g.tick & FUEL_TICK_MASK) == 0 && g.fuel > 0) {
        g.fuel -= (int16_t)(spec->fuel_burn + (g.nitro_timer ? 3 : 0));
        if (g.fuel < 0) g.fuel = 0;
    }

    /* Pit lane on the right: divider wall, speed limiter and fuel only */
    int32_t lap_u = (g.player_z % TRACK_LEN) >> 4;
    bool wall_here = in_wall_section(lap_u);
    if (wall_here) {
        int16_t kept = pit_wall_clamp(prev_x, g.player_x);
        if (kept != g.player_x) {                   /* scraping the wall */
            g.player_x = kept;
            g.lat_vel = 0;
            if (g.speed > 120) g.speed -= 4;
            tick_noise(7u, 2, 40, 8);
        }
    }
    if (g.player_x > PIT_LANE_MAX_X && track_is_pit_z(lap_u)) g.player_x = PIT_LANE_MAX_X;
    g.in_pit = (track_is_pit_z(lap_u) && g.player_x > PIT_DIVIDER_X) ? 1 : 0;
    if (g.in_pit) {
        if (g.speed > PIT_LIMIT) {
            g.speed -= 20;
            if (g.speed < PIT_LIMIT) g.speed = PIT_LIMIT;
        }
        if (g.fuel < 1000) {
            g.fuel += PIT_REFUEL;
            if (g.fuel > 1000) g.fuel = 1000;
            if ((g.tick & 7u) == 0) riscplay_audio_sfx_tone(920, 45, 9);
        }
    }

    /* Roadside props stand well beyond the grass edge. A hit costs a quarter of
       the speed and the car is eased back over the next ticks. */
    int32_t prop_u = g.player_z >> 4;
    if (g.hit_cooldown == 0 && (prop_u & (PROP_STEP_U - 1)) < 10 &&
        (g.player_x <= -PROP_HIT_X || g.player_x >= PROP_HIT_X)) {
        int32_t slot = prop_u & ~(PROP_STEP_U - 1);
        int32_t slot_lap = (slot % TRACK_LEN_UNITS);
        if (track_prop_at(g.sel_track, slot, slot_lap, g.player_x > 0 ? 1 : -1)) {
            g.speed -= g.speed >> 2;
            if (g.speed < 60) g.speed = 60;
            g.lat_vel = 0;
            g.steer = 0;
            g.prop_hit = (g.player_x > 0) ? -1 : 1;
            crash_feedback();
        }
    }
    if (g.prop_hit) {
        g.player_x += (g.prop_hit > 0) ? 5 : -5;
        if (g.hit_cooldown <= HIT_TICKS - 8) g.prop_hit = 0;
    }

    update_warning(lap_u);

    /* Rivals: smooth lane changes, fair rubber-banding, slipstream and collisions */
    bool drafting = false;
    for (int i = 0; i < g.num_rivals; i++) {
        Rival *rv = &g.rivals[i];

        /* ... and so does their top speed */
        int16_t base_spd = (int16_t)(RIVAL_PACE[i] + ((int16_t)g.sel_track * 8) +
                                     spec->max_speed - CAR_SPECS[0].max_speed);
        int32_t dz_ahead = rv->z - g.player_z;

        /* Gentle rubber-banding keeps rivals engaging for the whole race */
        if (dz_ahead < -(500 << 4))      base_spd += 75;
        else if (dz_ahead < -(180 << 4)) base_spd += 35;
        else if (dz_ahead > (650 << 4))  base_spd -= 55;
        else if (dz_ahead > (300 << 4))  base_spd -= 25;

        int32_t rlap_u = (rv->z % TRACK_LEN) >> 4;
        rival_pit_update(rv, rlap_u);
        bool limited = rv->pit_state == PIT_REFUELING ||
                       (rv->pit_state == PIT_ENTERING && rlap_u >= PIT_START_U);
        if (rv->fuel <= 0) base_spd = 110;

        if (limited) {
            rv->speed = approach(rv->speed, PIT_LIMIT, 10);
        } else {
            /* Rivals obey the same corner limits; later ones are a bit better */
            /* the corner limit follows the player's car, so the contest is
               equally close whichever car is chosen */
            int32_t allow = drive_allow_w(g.sel_car, g.sel_track, rlap_u,
                                          RIVAL_TRIM - i, RIVAL_PLAN_DECEL, NO_NITRO);
            if (speed_w(rv->speed) > allow) {
                rv->speed -= BRAKE_STEP;
            } else {
                int16_t next = approach(rv->speed, base_spd, RIVAL_ACCEL);
                if (next < rv->speed || speed_w(next) <= allow) rv->speed = next;
            }
        }

        rv->z += (rv->speed >> 2);
        if (!rv->finish_cs && rv->z >= race_goal_z()) rv->finish_cs = g.race_time_cs;

        if (rv->speed > 20 && (g.tick & FUEL_TICK_MASK) == 0 && rv->fuel > 0) {
            rv->fuel -= RIVAL_BURN;
            if (rv->fuel < 0) rv->fuel = 0;
        }

        /* Smooth lane changes instead of teleporting (pit moves are faster) */
        if (rv->pit_state == PIT_NONE) {
            if (rv->lane_timer > 0) {
                rv->lane_timer--;
            } else {
                uint8_t lane_idx = (uint8_t)((g.tick + (uint32_t)i * 37u) % 3u);
                int16_t cand_x = RIVAL_LANES[lane_idx];
                /* Avoid swerving right into the player if very close */
                if (dz_ahead > -(140 << 4) && dz_ahead < (180 << 4)) {
                    int16_t pdiff = (int16_t)(cand_x - g.player_x);
                    if (pdiff > -44 && pdiff < 44) {
                        cand_x = (g.player_x > 0) ? -64 : 64;
                    }
                }
                rv->target_x = cand_x;
                rv->lane_timer = (uint8_t)(95 + ((g.tick + (uint32_t)i * 29u) & 63u));
            }
        }

        int16_t side_step = (rv->pit_state == PIT_NONE) ? 2 :
                            (rv->pit_state == PIT_ENTERING) ? 6 : 4;
        rv->x = approach(rv->x, rv->target_x, side_step);

        /* Collision & slipstream: both Z values are the cars' real (rear-bumper) positions */
        /* ... and nobody drafts/collides through the pit divider */
        bool split_by_wall = wall_here &&
            ((g.player_x > PIT_DIVIDER_X) != (rv->x > PIT_DIVIDER_X));
        if (!split_by_wall) {
            int32_t dz = rv->z - g.player_z;
            int16_t dx = (int16_t)(g.player_x - rv->x);
            if (dz >= (60 << 4) && dz <= (260 << 4) && dx > -26 && dx < 26)
                drafting = true;
            if (g.hit_cooldown == 0 && dz > -(CAR_LEN_U << 4) && dz < (CAR_LEN_U << 4) &&
                dx > -46 && dx < 46) {
                if (dz >= 0) {
                    /* We rear-ended the rival: drop just under its speed (at most
                       a quarter of ours) and nudge it clear */
                    int16_t slow = (int16_t)(rv->speed - 20);
                    int16_t least = (int16_t)(g.speed - (g.speed >> 2));
                    if (slow < least) slow = least;
                    if (slow < 80) slow = 80;
                    if (slow < g.speed) g.speed = slow;
                    rv->z += 320;
                } else {
                    /* Rival hit us from behind: it brakes */
                    rv->speed -= 60;
                    rv->z -= 160;
                }
                g.player_x += (dx >= 0) ? 24 : -24;
                g.lat_vel = 0;
                if (g.player_x < -175) g.player_x = -175;
                if (g.player_x >  175) g.player_x =  175;
                crash_feedback();
            }
        }
    }

    if (drafting) {
        g.draft = (g.draft <= 30) ? (uint8_t)(g.draft + 2) : 32;
    } else if (g.draft > 0) {
        g.draft--;
    }

    if (wall_here) {
        int16_t kept = pit_wall_clamp(prev_x, g.player_x);  /* after bumps */
        if (kept != g.player_x) { g.player_x = kept; g.lat_vel = 0; }
    }

    /* Standings are computed AFTER everyone moved, from the same Z used to draw */
    uint8_t rank = 1;
    for (int i = 0; i < g.num_rivals; i++) {
        if (g.rivals[i].z > g.player_z) rank++;
    }
    g.pos = rank;

    /* Lap progression & finish */
    uint8_t cur_lap = (uint8_t)(1 + (g.player_z / TRACK_LEN));
    if (cur_lap > g.lap) {
        uint32_t lap_cs = g.race_time_cs - g.lap_start_cs;
        g.lap_start_cs = g.race_time_cs;
        if (!g.best_lap_cs || lap_cs < g.best_lap_cs) g.best_lap_cs = lap_cs;

        g.lap = cur_lap;
        if (g.lap > g.total_laps) {
            g.lap = g.total_laps;
            close_standings();
            g.state = STATE_FINISH;
            g.count_timer = FINISH_DELAY;
            g.menu_sel = RESULT_RESTART;
            riscplay_audio_play_song(&tg_win_song);
            riscplay_audio_update_ms(1);
            return;
        } else {
            trigger_bubble(3, 90);
            riscplay_audio_sfx_tone(1047, 140, 12);
        }
    }
}

void game_update_finish(uint32_t edge) {
    g.braking = 0;
    g.sliding = 0;
    g.squeal = 0;
    g.draft = 0;
    g.warn_level = 0;
    /* Coast smoothly to a stop after crossing the finish line */
    if (g.speed > 0) {
        g.speed -= 6;
        if (g.speed < 0) g.speed = 0;
        int16_t c_fp = 0, h_fp = 0;
        track_sample_smooth(g.sel_track, g.player_z >> 4, &c_fp, &h_fp);
        (void)h_fp;
        update_horizon(c_fp);
        g.player_z += (g.speed >> 2);
    }
    if (g.steer > 0) g.steer--;
    else if (g.steer < 0) g.steer++;

    /* A short coast first, so a held accelerator cannot skip the results */
    if (g.count_timer > 0) {
        g.count_timer--;
        return;
    }
    if (BTN_UP(edge) || BTN_DOWN(edge) || BTN_LEFT(edge) || BTN_RIGHT(edge)) {
        g.menu_sel ^= 1;
        riscplay_audio_sfx_tone(620, 40, 8);
    }
    if (BTN_X(edge)) {
        if (g.menu_sel == RESULT_RESTART) {
            game_start_race();
        } else {
            g.state = STATE_TITLE;
            riscplay_audio_stop();
        }
    }
}

static void resume_race(void) {
    g.state = g.paused_from;
    /* the race clock does not count the time spent paused */
    g.race_start_cs += hw_read_time_cs() - g.pause_start_cs;
}

/* Nothing else is simulated here: the whole race stays frozen */
void game_update_pause(uint32_t edge) {
    if (BTN_L2(edge)) {
        resume_race();
        return;
    }
    if (BTN_UP(edge))
        g.menu_sel = (uint8_t)(g.menu_sel ? g.menu_sel - 1 : PAUSE_ROWS - 1);
    if (BTN_DOWN(edge))
        g.menu_sel = (uint8_t)((g.menu_sel + 1 < PAUSE_ROWS) ? g.menu_sel + 1 : 0);
    if (BTN_X(edge)) {
        if (g.menu_sel == PAUSE_CONTINUE) {
            resume_race();
        } else if (g.menu_sel == PAUSE_RESTART) {
            game_start_race();
        } else {
            g.state = STATE_TITLE;
            riscplay_audio_stop();
        }
    }
}
