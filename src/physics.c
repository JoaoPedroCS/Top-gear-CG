#include "game.h"
#include "track.h"
#include "riscplay_audio.h"
#include "music.h"

GameCtx g;

const CarSpec CAR_SPECS[NUM_CARS] = {
    { 490,  9, 10, 4 }, /* Red    - Cannibal   (balanced fast) */
    { 470, 11, 12, 4 }, /* White  - Sidewinder (quick accel & grip) */
    { 515,  8,  9, 5 }, /* Purple - Razor      (top speed) */
    { 465, 10, 11, 3 }  /* Blue   - Weasel     (fuel economy & grip) */
};

static const int16_t RIVAL_LANES[3] = { -64, 0, 64 };
/* Cruise speed per rival (kept in a narrow band so 5 rivals stay catchable) */
static const int16_t RIVAL_PACE[MAX_RIVALS] = { 375, 401, 427, 388, 414 };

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
            bool last_lap = rv->z >= mul_small(TRACK_LEN, (uint32_t)(g.total_laps - 1));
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

void game_init(void) {
    g.state = STATE_TITLE;
    g.sel_car = 0;
    g.sel_track = 0;
    g.manual_gear = 0;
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
    g.shift_boost = 0;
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
    g.bubble_timer = 0;
    g.in_pit = 0;
    g.braking = 0;
    g.sliding = 0;
    g.draft = 0;
    g.shift_boost = 0;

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
    default:         g.manual_gear ^= 1; break;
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
    return mul_small(TRACK_LEN, g.total_laps);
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

    /* Gear shift (manual or automatic) */
    if (g.manual_gear) {
        if (BTN_R1(edge) && g.gear < 5) {
            if (g.speed >= (115 + (int16_t)g.gear * 82) - 25) g.shift_boost = 30;
            g.gear++;
            riscplay_audio_sfx_tone((uint16_t)(700 + g.gear * 60), 45, 8);
        }
        if (BTN_L1(edge) && g.gear > 1) {
            g.gear--;
            riscplay_audio_sfx_tone((uint16_t)(420 + g.gear * 40), 45, 8);
        }
    } else {
        uint8_t target_g = (uint8_t)(1 + (g.speed / 95));
        if (target_g > 5) target_g = 5;
        g.gear = target_g;
    }

    /* Nitro boost */
    if ((BTN_TRIANGLE(edge) || BTN_R2(edge)) &&
        g.nitros > 0 && g.nitro_timer == 0 && g.fuel > 40) {
        g.nitros--;
        g.nitro_timer = 110;
        trigger_bubble(1, 75);
        riscplay_audio_sfx_noise(1, 180, 11);
    }

    /* Smooth track curvature & slope at player's exact Z */
    int16_t cur_curve_fp = 0, cur_hill_fp = 0;
    track_sample_smooth(g.sel_track, g.player_z >> 4, &cur_curve_fp, &cur_hill_fp);

    /* Max speed calculation */
    int16_t max_spd = spec->max_speed;
    if (g.manual_gear) {
        int16_t gear_cap = (int16_t)(115 + (int16_t)g.gear * 82);
        if (gear_cap < max_spd) max_spd = gear_cap;
    }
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

    if (brake) {
        g.speed -= 15;
    } else if (accel) {
        int16_t boost = (g.nitro_timer > 0) ? 7 : 0;
        if (g.shift_boost > 0) boost++;
        int16_t drag = (int16_t)(g.speed >> 6);
        int16_t gain = (int16_t)(spec->accel + boost + slope_acc - drag);
        if (gain < 1) gain = 1;
        g.speed += gain;
    } else {
        g.speed += (int16_t)(-4 + slope_acc);
    }
    if (g.shift_boost > 0) g.shift_boost--;

    /* Offroad drag & curb rumble (beyond +-124 / +-112, unless inside pit lane or pit ramp) */
    bool offroad = (g.player_x < -124 || g.player_x > 124);
    bool on_grass = offroad && !g.in_pit &&
                    !(g.player_x > 124 && track_is_pit_z((g.player_z % TRACK_LEN) >> 4));
    if (on_grass && g.speed > 170) {
        g.speed -= 9;
    } else if (!offroad && !g.in_pit && (g.player_x < -112 || g.player_x > 112) && g.speed > 300) {
        g.speed -= 1;
        if ((g.tick & 7u) == 0) riscplay_audio_sfx_noise(2, 30, 5);
    }

    if (g.speed < 0) g.speed = 0;
    if (g.speed > max_spd) g.speed -= 6;

    int16_t prev_x = g.player_x;

    /* Smooth steering (-STEER_MAX .. +STEER_MAX) */
    int16_t steer_req = 0;
    if (BTN_LEFT(btn))  steer_req -= STEER_MAX;
    if (BTN_RIGHT(btn)) steer_req += STEER_MAX;

    if (steer_req < 0) {
        g.steer -= 3;
        if (g.steer < -STEER_MAX) g.steer = -STEER_MAX;
    } else if (steer_req > 0) {
        g.steer += 3;
        if (g.steer > STEER_MAX) g.steer = STEER_MAX;
    } else {
        if (g.steer > 2) g.steer -= 2;
        else if (g.steer < -2) g.steer += 2;
        else g.steer = 0;
    }

    /* Lateral movement: proportional to speed at low speed, full response above 128 */
    int32_t spd_scale = (g.speed >= 128) ? 128 : g.speed;
    int32_t turn_rate = (((int32_t)g.steer * (int32_t)(spec->grip + 10) * spd_scale) >> 12);
    if (on_grass) turn_rate >>= 1;

    /* Smooth centrifugal force pushes car outward on curves */
    int32_t centrif = (((int32_t)cur_curve_fp * (int32_t)(g.speed >> 4)) >> 7);

    int32_t target = turn_rate - centrif;
    g.lat_vel += (int16_t)(((target << 2) - g.lat_vel) >> 1);
    g.player_x += (int16_t)(g.lat_vel >> 2);
    if (g.player_x < -185) { g.player_x = -185; g.lat_vel = 0; }
    if (g.player_x >  185) { g.player_x =  185; g.lat_vel = 0; }

    int32_t grip_lim = spec->grip >> 1;
    g.sliding = (g.speed > 300 && (centrif > grip_lim || centrif < -grip_lim)) ? 1 : 0;
    if (g.sliding && (g.tick & 7u) == 0) riscplay_audio_sfx_noise(1, 40, 6);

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
            if ((g.tick & 7u) == 0) riscplay_audio_sfx_noise(2, 40, 8);
        }
    }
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

    /* Roadside props (trees & signs at x = +-158, every 64 units) */
    if (g.hit_cooldown == 0 && (((g.player_z >> 4) & 63) < 10)) {
        bool hit_left  = (g.player_x <= -140);
        bool hit_right = (g.player_x >= 140) &&
                         !(lap_u >= PIT_START_U - 256 && lap_u <= PIT_END_U);
        if (hit_left || hit_right) {
            g.speed >>= 1;
            if (g.speed < 60) g.speed = 60;
            g.player_x = hit_right ? 128 : -128;
            g.lat_vel = 0;
            g.hit_cooldown = 28;
            trigger_bubble(2, 85);
            riscplay_audio_sfx_noise(2, 160, 12);
        }
    }

    /* Rivals: smooth lane changes, fair rubber-banding, slipstream and collisions */
    bool drafting = false;
    for (int i = 0; i < g.num_rivals; i++) {
        Rival *rv = &g.rivals[i];

        int16_t base_spd = (int16_t)(RIVAL_PACE[i] + ((int16_t)g.sel_track * 8));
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
            rv->speed = approach(rv->speed, base_spd, 2);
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
                    /* We rear-ended the rival: we lose speed, it gets nudged ahead */
                    g.speed = (int16_t)((g.speed * 3) >> 2);
                    if (g.speed < 80) g.speed = 80;
                    rv->z += 160;
                } else {
                    /* Rival hit us from behind: it brakes */
                    rv->speed -= 60;
                    rv->z -= 160;
                }
                g.player_x += (dx >= 0) ? 24 : -24;
                g.lat_vel = 0;
                if (g.player_x < -175) g.player_x = -175;
                if (g.player_x >  175) g.player_x =  175;
                g.hit_cooldown = 28;
                trigger_bubble(2, 85);
                riscplay_audio_sfx_noise(2, 160, 12);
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
    g.draft = 0;
    g.shift_boost = 0;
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
